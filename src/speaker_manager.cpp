
#include "speaker_manager.h"
#include "face_manager.h"
#include "driver/i2s.h"
#include <math.h>
#include <string.h>

#define I2S_PORT I2S_NUM_0

#define I2S_BCLK 1
#define I2S_LRC 2
#define I2S_DIN 21

#define SAMPLE_RATE 16000

static bool speakerReady = false;

static uint16_t readLE16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t readLE32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int16_t applyVolume(int16_t sample, float volume)
{
    int32_t amplified = (int32_t)(sample * volume);

    if (amplified > 32767)
        amplified = 32767;

    if (amplified < -32768)
        amplified = -32768;

    return (int16_t)amplified;
}

bool startSpeaker()
{
    i2s_config_t config = {};

    config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    config.sample_rate = SAMPLE_RATE;
    config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    config.communication_format = I2S_COMM_FORMAT_I2S;
    config.intr_alloc_flags = 0;
    config.dma_buf_count = 8;
    config.dma_buf_len = 256;
    config.use_apll = false;
    config.tx_desc_auto_clear = true;
    config.fixed_mclk = 0;

    esp_err_t result = i2s_driver_install(
        I2S_PORT, &config, 0, nullptr);

    if (result != ESP_OK)
    {
        Serial.printf("Speaker I2S install error: %d\n", result);
        return false;
    }

    i2s_pin_config_t pins = {};

    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = I2S_BCLK;
    pins.ws_io_num = I2S_LRC;
    pins.data_out_num = I2S_DIN;
    pins.data_in_num = I2S_PIN_NO_CHANGE;

    result = i2s_set_pin(I2S_PORT, &pins);

    if (result != ESP_OK)
    {
        Serial.printf("Speaker pin error: %d\n", result);
        i2s_driver_uninstall(I2S_PORT);
        return false;
    }

    i2s_zero_dma_buffer(I2S_PORT);

    speakerReady = true;

    Serial.println("Speaker I2S initialized at 16 kHz!");

    return true;
}

void stopSpeaker()
{
    if (!speakerReady)
        return;

    i2s_zero_dma_buffer(I2S_PORT);
    i2s_driver_uninstall(I2S_PORT);

    speakerReady = false;

    Serial.println("Speaker I2S stopped.");
}

void playTestTone(uint32_t durationMs)
{
    if (!speakerReady)
        return;

    const int framesPerBuffer = 256;
    const float frequency = 440.0f;
    const float phaseIncrement =
        6.2831853f * frequency / SAMPLE_RATE;

    int16_t buffer[framesPerBuffer * 2];

    uint32_t totalFrames =
        (uint64_t)durationMs * SAMPLE_RATE / 1000;

    uint32_t framesWritten = 0;
    float phase = 0.0f;

    setFaceState(FACE_SPEAKING);

    while (framesWritten < totalFrames)
    {
        uint32_t framesThisTime =
            totalFrames - framesWritten;

        if (framesThisTime > framesPerBuffer)
            framesThisTime = framesPerBuffer;

        // Slowly vary the tone volume to test mouth movement.
        float progress =
            (float)framesWritten / totalFrames;

        float envelope =
            0.15f + 0.75f *
                        (0.5f + 0.5f * sinf(progress * 12.566f));

        float amplitude = 12000.0f * envelope;

        for (uint32_t i = 0; i < framesThisTime; i++)
        {
            int16_t sample =
                (int16_t)(sinf(phase) * amplitude);

            buffer[i * 2] = sample;
            buffer[i * 2 + 1] = sample;

            phase += phaseIncrement;

            if (phase >= 6.2831853f)
                phase -= 6.2831853f;
        }

        // Calculate the actual buffer RMS level.
        double sumSquares = 0;

        for (uint32_t i = 0; i < framesThisTime; i++)
        {
            int32_t sample = buffer[i * 2];
            sumSquares += (double)sample * sample;
        }

        float rms = sqrtf(sumSquares / framesThisTime);

        float level = constrain(
            (rms - 300.0f) / 4000.0f,
            0.0f, 1.0f);

        setFaceAudioLevel(level);

        size_t bytesWritten = 0;

        esp_err_t result = i2s_write(
            I2S_PORT,
            buffer,
            framesThisTime * 2 * sizeof(int16_t),
            &bytesWritten,
            portMAX_DELAY);

        if (result != ESP_OK || bytesWritten == 0)
        {
            Serial.println("Test tone playback failed!");
            break;
        }

        framesWritten += bytesWritten /
                         (2 * sizeof(int16_t));

        // updateFace();
    }

    delay(100); // Allow the final audio samples to finish playing
    i2s_zero_dma_buffer(I2S_PORT);

    setFaceAudioLevel(0);
    setFaceIdle();

    Serial.println("Speaking animation test finished!");

    setFaceAudioLevel(0.0f);
    setFaceIdle();
    updateFace();

    Serial.println("Speaking animation test finished!");
}

bool playWavBuffer(const uint8_t *wavData, size_t wavSize)
{
    if (!speakerReady || wavData == nullptr || wavSize < 44)
    {
        Serial.println("Invalid WAV buffer!");
        return false;
    }

    if (memcmp(wavData, "RIFF", 4) != 0 ||
        memcmp(wavData + 8, "WAVE", 4) != 0 ||
        memcmp(wavData + 36, "data", 4) != 0)
    {
        Serial.println("Unsupported WAV header!");
        return false;
    }

    uint16_t channels = readLE16(wavData + 22);
    uint32_t sampleRate = readLE32(wavData + 24);
    uint16_t bitsPerSample = readLE16(wavData + 34);
    uint32_t dataSize = readLE32(wavData + 40);

    if (channels != 1 ||
        sampleRate != SAMPLE_RATE ||
        bitsPerSample != 16)
    {
        Serial.println("Unexpected WAV audio format!");
        return false;
    }

    if (dataSize > wavSize - 44)
    {
        Serial.println("Incomplete WAV data!");
        return false;
    }

    Serial.printf(
        "Playing WAV: %lu Hz, %lu bytes\n",
        (unsigned long)sampleRate,
        (unsigned long)dataSize);

    const uint8_t *pcm = wavData + 44;

    const size_t framesPerBuffer = 256;

    int16_t stereoBuffer[framesPerBuffer * 2];

    size_t totalSamples = dataSize / 2;
    size_t position = 0;

    // Keep the existing playback volume.
    // Samples are now clipped safely to prevent overflow.
    const float volume = 2.0f;

    // Enter speaking state once, not once per audio buffer.
    setFaceState(FACE_SPEAKING);

    while (position < totalSamples)
    {
        size_t count = totalSamples - position;

        if (count > framesPerBuffer)
            count = framesPerBuffer;

        // Calculate actual playback RMS level.
        double sumSquares = 0.0;

        for (size_t i = 0; i < count; i++)
        {
            int16_t originalSample =
                (int16_t)readLE16(
                    pcm + (position + i) * 2);

            int16_t sample =
                applyVolume(originalSample, volume);

            stereoBuffer[i * 2] = sample;
            stereoBuffer[i * 2 + 1] = sample;

            sumSquares +=
                (double)sample * (double)sample;
        }

        float rms = sqrtf(
            (float)(sumSquares / count));

        // Convert RMS into a 0.0 - 1.0 animation level.
        float audioLevel =
            (rms - 300.0f) / 7000.0f;

        audioLevel = constrain(audioLevel, 0.0f, 1.0f);

        setFaceAudioLevel(audioLevel);

        size_t bytesToWrite =
            count * 2 * sizeof(int16_t);

        size_t sent = 0;

        while (sent < bytesToWrite)
        {
            size_t bytesWritten = 0;

            esp_err_t result = i2s_write(
                I2S_PORT,
                (uint8_t *)stereoBuffer + sent,
                bytesToWrite - sent,
                &bytesWritten,
                portMAX_DELAY);

            if (result != ESP_OK || bytesWritten == 0)
            {
                Serial.println("WAV playback failed!");
                setFaceAudioLevel(0.0f);
                return false;
            }

            sent += bytesWritten;
        }

        // updateFace() limits actual OLED refreshes to its
        // existing frame interval. It runs between audio writes.
        updateFace();

        position += count;
    }

    i2s_zero_dma_buffer(I2S_PORT);

    setFaceAudioLevel(0.0f);
    updateFace();

    Serial.println("WAV playback finished!");

    return true;
}
