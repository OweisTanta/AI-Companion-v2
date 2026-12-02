
#include <Arduino.h>

#include "speaker_manager.h"
#include "robot_wifi.h"
#include "microphone_manager.h"
#include "face_manager.h"

#define RECORD_BUTTON 47

void setup()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println("\n=== AI COMPANION ROBOT ===");

    // Button
    pinMode(RECORD_BUTTON, INPUT_PULLUP);

    // Initialize OLED before I2S
    startFace();
    setFaceIdle();

    Serial.println("Robot face initialized.");

    // Connect to laptop hotspot
    if (!connectWiFi())
    {
        Serial.println("WiFi connection failed!");
    }
    else
    {
        Serial.println("WiFi connected!");
    }

    // ----------------------------------
    // SPEAKER AND FACE ANIMATION TEST
    // ----------------------------------

    Serial.println("\nTesting speaker and speaking animation...");

    if (startSpeaker())
    {
        playTestTone(3000);
        stopSpeaker();

        Serial.println("Speaker test completed.");
    }
    else
    {
        Serial.println("Speaker initialization failed!");
    }

    // ----------------------------------
    // START MICROPHONE
    // ----------------------------------

    if (!startMicrophone())
    {
        Serial.println("Microphone initialization failed!");
        return;
    }

    setFaceIdle();

    Serial.println("\nRobot ready!");
    Serial.println("Hold GPIO47 to record.");
}

void loop()
{
    // Keep facial animation running
    updateFace();

    // Button pressed
    if (digitalRead(RECORD_BUTTON) == LOW)
    {
        delay(30);

        if (digitalRead(RECORD_BUTTON) == LOW)
        {
            Serial.println("\nListening...");

            setFaceListening();

            // Record until button release and upload to laptop
            recordWhileButtonHeld(RECORD_BUTTON);

            setFaceIdle();

            Serial.println("Ready for next recording.");
        }
    }

    delay(5);
}
