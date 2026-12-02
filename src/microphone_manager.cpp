#include "face_manager.h"
#include "microphone_manager.h"
#include "driver/i2s.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>

#define MIC_I2S_PORT I2S_NUM_0

#define MIC_BCLK 1
#define MIC_WS 2
#define MIC_SD 48

static bool microphoneReady = false;
static bool microphonePausedForDisplay = false;

bool startMicrophone()
{
    i2s_config_t config = {};

    config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
    config.sample_rate = 16000;
    config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
    config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
    config.communication_format = I2S_COMM_FORMAT_I2S;
    config.intr_alloc_flags = 0;
    config.dma_buf_count = 8;
    config.dma_buf_len = 256;
    config.use_apll = false;
    config.tx_desc_auto_clear = false;
    config.fixed_mclk = 0;

    esp_err_t result = i2s_driver_install(
        MIC_I2S_PORT, &config, 0, nullptr);

    if (result != ESP_OK)
    {
        Serial.printf("Microphone driver error: %d\n", result);
        return false;
    }

    i2s_pin_config_t pins = {};

    pins.mck_io_num = I2S_PIN_NO_CHANGE;
    pins.bck_io_num = MIC_BCLK;
    pins.ws_io_num = MIC_WS;
    pins.data_out_num = I2S_PIN_NO_CHANGE;
    pins.data_in_num = MIC_SD;

    result = i2s_set_pin(MIC_I2S_PORT, &pins);

    if (result != ESP_OK)
    {
        Serial.printf("Microphone pin error: %d\n", result);
        i2s_driver_uninstall(MIC_I2S_PORT);
        return false;
    }

    i2s_zero_dma_buffer(MIC_I2S_PORT);
    microphonePausedForDisplay = false;
    microphoneReady = true;

    Serial.println("INMP441 microphone initialized!");

    return true;
}
bool pauseMicrophoneForDisplay()
{
    if (!microphoneReady)
        return true;

    if (microphonePausedForDisplay)
        return true;

    esp_err_t result = i2s_stop(MIC_I2S_PORT);

    if (result == ESP_OK)
    {
        microphonePausedForDisplay = true;
        return true;
    }

    Serial.printf("Microphone pause failed: %d\n", result);
    return false;
}

void resumeMicrophoneAfterDisplay()
{
    if (!microphoneReady || !microphonePausedForDisplay)
        return;

    esp_err_t result = i2s_start(MIC_I2S_PORT);

    if (result == ESP_OK)
    {
        microphonePausedForDisplay = false;
    }
    else
    {
        Serial.printf("Microphone restart failed: %d\n", result);
    }
}
void stopMicrophone()
{
    if (!microphoneReady)
        return;

    i2s_driver_uninstall(MIC_I2S_PORT);
    microphonePausedForDisplay = false;

    microphoneReady = false;

    Serial.println("Microphone I2S stopped.");
}

void testMicrophone()
{
    if (!microphoneReady)
        return;

    int32_t samples[512];
    size_t bytesRead = 0;

    esp_err_t result = i2s_read(
        MIC_I2S_PORT,
        samples,
        sizeof(samples),
        &bytesRead,
        pdMS_TO_TICKS(100));

    if (result != ESP_OK || bytesRead == 0)
        return;

    int sampleCount = bytesRead / sizeof(int32_t);

    uint64_t total = 0;
    int32_t peak = 0;

    for (int i = 0; i < sampleCount; i++)
    {
        int32_t sample = samples[i] >> 8;
        int32_t magnitude = abs(sample);

        total += magnitude;

        if (magnitude > peak)
            peak = magnitude;
    }

    int32_t average = total / sampleCount;

    Serial.printf(
        "Mic level | Average: %ld | Peak: %ld\n",
        (long)average,
        (long)peak);
}

void recordWhileButtonHeld(uint8_t buttonPin)
{
    if (!microphoneReady)
    {
        Serial.println("Microphone not ready!");
        return;
    }

    const uint32_t sampleRate = 16000;
    const uint32_t maxDurationMs = 30000;

    const size_t maxSamples =
        (uint64_t)sampleRate * maxDurationMs / 1000;

    const size_t maxBytes = maxSamples * sizeof(int16_t);

    int16_t *recording = (int16_t *)heap_caps_malloc(
        maxBytes,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (recording == nullptr)
    {
        Serial.println("Recording allocation failed!");
        return;
    }
    // Clear old microphone samples before recording
    int32_t discardBuffer[512];
    size_t discardedBytes = 0;

    for (int i = 0; i < 4; i++)
    {
        i2s_read(
            MIC_I2S_PORT,
            discardBuffer,
            sizeof(discardBuffer),
            &discardedBytes,
            pdMS_TO_TICKS(20));
    }
    Serial.println("\nRecording started!");
    Serial.println("Release the button to finish.");

    int32_t rawSamples[512];
    size_t capturedSamples = 0;

    while (digitalRead(buttonPin) == LOW &&
           capturedSamples < maxSamples)
    {
        // updateFace();
        size_t bytesRead = 0;

        esp_err_t result = i2s_read(
            MIC_I2S_PORT,
            rawSamples,
            sizeof(rawSamples),
            &bytesRead,
            pdMS_TO_TICKS(20));

        if (result != ESP_OK || bytesRead == 0)
            continue;

        size_t count = bytesRead / sizeof(int32_t);

        for (size_t i = 0;
             i < count && capturedSamples < maxSamples;
             i++)
        {
            recording[capturedSamples++] =
                (int16_t)(rawSamples[i] >> 16);
        }
    }
    setFaceThinking();

    Serial.println("\nRecording finished!");
    Serial.println("Thinking...");

    // Animate the thinking face for 1.2 seconds
    unsigned long thinkingStart = millis();

    while (millis() - thinkingStart < 1200)
    {
        updateFace();
        delay(10);
    }

    if (capturedSamples == 0)
    {
        Serial.println("No audio captured.");
        heap_caps_free(recording);
        return;
    }

    size_t dataSize = capturedSamples * sizeof(int16_t);

    Serial.printf(
        "Recorded %.2f seconds\n",
        (float)capturedSamples / sampleRate);

    Serial.println("Sending audio to laptop...");

    HTTPClient http;

    http.begin("http://192.168.137.1:8001/upload");
    http.setTimeout(15000);
    http.addHeader("Content-Type", "application/octet-stream");

    int response = http.POST(
        (uint8_t *)recording,
        dataSize);

    if (response > 0)
    {
        Serial.printf("Server response: %d\n", response);
        Serial.println("Audio uploaded!");
    }
    else
    {
        Serial.printf(
            "Upload failed: %s\n",
            http.errorToString(response).c_str());
    }

    http.end();

    heap_caps_free(recording);

    Serial.println("Recording memory released!");
}
