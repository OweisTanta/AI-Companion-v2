#include "audio_manager.h"

#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>
#include "driver/i2s.h"

void playAudioFromLaptop()
{
    const char *url =
        "http://192.168.137.1:8000/2_robot.pcm";

    HTTPClient http;

    Serial.println("\nConnecting to audio server...");

    http.begin(url);
    http.setTimeout(30000);

    int httpCode = http.GET();

    if (httpCode != HTTP_CODE_OK)
    {
        Serial.printf("HTTP request failed: %d\n", httpCode);
        http.end();
        return;
    }

    int fileSize = http.getSize();

    if (fileSize <= 0)
    {
        Serial.println("Invalid audio file size!");
        http.end();
        return;
    }

    Serial.printf("Audio file size: %d bytes\n", fileSize);

    uint8_t *audioBuffer = (uint8_t *)heap_caps_malloc(
        fileSize,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (audioBuffer == nullptr)
    {
        Serial.println("PSRAM allocation failed!");
        http.end();
        return;
    }

    Serial.println("Downloading audio...");

    WiFiClient *stream = http.getStreamPtr();

    size_t totalReceived = 0;
    uint32_t lastDataTime = millis();

    while (totalReceived < (size_t)fileSize)
    {
        size_t available = stream->available();

        if (available > 0)
        {
            size_t remaining = fileSize - totalReceived;
            size_t toRead = min(available, remaining);

            size_t bytesRead = stream->readBytes(
                audioBuffer + totalReceived,
                toRead);

            if (bytesRead > 0)
            {
                totalReceived += bytesRead;
                lastDataTime = millis();
            }
        }
        else
        {
            if (!stream->connected() &&
                totalReceived < (size_t)fileSize)
            {
                Serial.println("Connection interrupted!");
                break;
            }

            if (millis() - lastDataTime > 30000)
            {
                Serial.println("Download timeout!");
                break;
            }

            delay(1);
        }
    }

    http.end();

    if (totalReceived != (size_t)fileSize)
    {
        Serial.printf(
            "Incomplete download: %u / %d bytes\n",
            (unsigned int)totalReceived,
            fileSize);

        heap_caps_free(audioBuffer);
        return;
    }

    Serial.println("Download complete!");
    Serial.println("Starting playback...");

    const size_t samplesPerBuffer = 512;

    int16_t outputBuffer[samplesPerBuffer * 2];

    size_t position = 0;

    while (position < (size_t)fileSize)
    {
        size_t samplesThisTime = min(
            samplesPerBuffer,
            (size_t)fileSize - position);

        for (size_t i = 0; i < samplesThisTime; i++)
        {
            int16_t sample =
                ((int16_t)audioBuffer[position + i] - 128) << 8;

            outputBuffer[i * 2] = sample;
            outputBuffer[i * 2 + 1] = sample;
        }

        size_t bytesWritten = 0;

        esp_err_t result = i2s_write(
            I2S_NUM_0,
            outputBuffer,
            samplesThisTime * 2 * sizeof(int16_t),
            &bytesWritten,
            portMAX_DELAY);

        if (result != ESP_OK || bytesWritten == 0)
        {
            Serial.println("I2S playback error!");
            break;
        }

        position += bytesWritten / (2 * sizeof(int16_t));
    }

    heap_caps_free(audioBuffer);

    Serial.println("Playback finished!");
}