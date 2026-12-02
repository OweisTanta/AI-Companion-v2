
#ifndef FACE_MANAGER_H
#define FACE_MANAGER_H

#include <Arduino.h>

enum FaceState
{
    FACE_IDLE,
    FACE_LISTENING,
    FACE_THINKING,
    FACE_SPEAKING,
    FACE_HAPPY,
    FACE_SURPRISED,
    FACE_CONFUSED,
    FACE_SLEEPY,
    FACE_UNDERSTANDING
};

void startFace();
void updateFace();

void setFaceState(FaceState state);
void setFaceAudioLevel(float level);

// Convenient expression functions
void setFaceIdle();
void setFaceListening();
void setFaceThinking();
void setFaceSpeaking(float audioLevel);
void setFaceHappy();
void setFaceSurprised();
void setFaceConfused();
void setFaceSleepy();
void setFaceUnderstanding();

#endif
