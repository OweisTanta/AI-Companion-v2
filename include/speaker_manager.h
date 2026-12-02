#ifndef SPEAKER_MANAGER_H
#define SPEAKER_MANAGER_H

#include <Arduino.h>

bool startSpeaker();
void stopSpeaker();

void playTestTone(uint32_t durationMs);
bool playWavBuffer(const uint8_t *wavData, size_t wavSize);

#endif