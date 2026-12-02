#ifndef MICROPHONE_MANAGER_H
#define MICROPHONE_MANAGER_H

#include <Arduino.h>

bool startMicrophone();
void stopMicrophone();
void testMicrophone();
void recordWhileButtonHeld(uint8_t buttonPin);

bool pauseMicrophoneForDisplay();
void resumeMicrophoneAfterDisplay();

#endif