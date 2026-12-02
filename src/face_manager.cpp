#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "face_manager.h"
#include "microphone_manager.h"

static U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(
    U8G2_R0,
    U8X8_PIN_NONE);

static FaceState currentState = FACE_IDLE;
static FaceState previousState = FACE_IDLE;

static float audioLevel = 0.0f;

static unsigned long stateStart = 0;
static unsigned long lastFrame = 0;
static unsigned long nextBlink = 0;
static unsigned long blinkStart = 0;

static bool blinking = false;

static int clampInt(int value, int low, int high)
{
    return value < low ? low : (value > high ? high : value);
}

static void scheduleBlink()
{
    nextBlink = millis() + random(2500, 5500);
}

void startFace()
{
    Wire.begin(39, 19);

    oled.begin();
    oled.setContrast(180);

    randomSeed(micros());

    stateStart = millis();
    scheduleBlink();

    oled.clearBuffer();
    oled.sendBuffer();
}

void setFaceState(FaceState state)
{
    if (state == currentState)
        return;

    previousState = currentState;
    currentState = state;

    stateStart = millis();
    audioLevel = 0.0f;

    // Cancel any blink when changing expressions
    blinking = false;
    scheduleBlink();
}

void setFaceAudioLevel(float level)
{
    audioLevel = constrain(level, 0.0f, 1.0f);
}

void setFaceIdle() { setFaceState(FACE_IDLE); }
void setFaceListening() { setFaceState(FACE_LISTENING); }
void setFaceThinking() { setFaceState(FACE_THINKING); }

void setFaceSpeaking(float level)
{
    setFaceState(FACE_SPEAKING);
    setFaceAudioLevel(level);
}

void setFaceHappy() { setFaceState(FACE_HAPPY); }
void setFaceSurprised() { setFaceState(FACE_SURPRISED); }
void setFaceConfused() { setFaceState(FACE_CONFUSED); }
void setFaceSleepy() { setFaceState(FACE_SLEEPY); }
void setFaceUnderstanding() { setFaceState(FACE_UNDERSTANDING); }

// --------------------------------------------------
// NORMAL EYES
// --------------------------------------------------

static void drawNormalEyes(int pupilX, int pupilY, int eyeHeight)
{
    const int leftX = 22;
    const int rightX = 78;
    const int eyeY = 15;
    const int eyeWidth = 28;
    const int fullHeight = 30;

    oled.setDrawColor(1);

    // Draw both eyes at their normal, fixed dimensions
    oled.drawRBox(leftX, eyeY, eyeWidth, fullHeight, 8);
    oled.drawRBox(rightX, eyeY, eyeWidth, fullHeight, 8);

    // Draw pupils only when the eyes are sufficiently open
    if (eyeHeight > 8)
    {
        int pupilYPos = eyeY + fullHeight / 2 + pupilY;

        oled.setDrawColor(0);
        oled.drawDisc(leftX + 14 + pupilX, pupilYPos, 5);
        oled.drawDisc(rightX + 14 + pupilX, pupilYPos, 5);
    }

    // Draw eyelids over the eyes to simulate blinking
    int closedHeight = fullHeight - eyeHeight;

    if (closedHeight > 0)
    {
        oled.setDrawColor(0);

        oled.drawBox(leftX, eyeY, eyeWidth, closedHeight);
        oled.drawBox(rightX, eyeY, eyeWidth, closedHeight);
    }

    oled.setDrawColor(1);
}

// --------------------------------------------------
// SLEEPY EYES
// --------------------------------------------------

static void drawSleepyEyes()
{
    // Draw large eyes first
    oled.setDrawColor(1);

    oled.drawRBox(22, 15, 28, 29, 8);
    oled.drawRBox(78, 15, 28, 29, 8);

    // Pupils sit low, giving a tired appearance
    oled.setDrawColor(0);

    oled.drawDisc(36, 34, 5);
    oled.drawDisc(92, 34, 5);

    // Upper eyelids cover the upper half of the eyes
    oled.setDrawColor(0);

    oled.drawBox(22, 15, 28, 16);
    oled.drawBox(78, 15, 28, 16);

    // Curved-looking eyelid edges
    oled.setDrawColor(1);

    oled.drawLine(22, 31, 28, 29);
    oled.drawLine(28, 29, 36, 28);
    oled.drawLine(36, 28, 44, 29);
    oled.drawLine(44, 29, 50, 31);

    oled.drawLine(78, 31, 84, 29);
    oled.drawLine(84, 29, 92, 28);
    oled.drawLine(92, 28, 100, 29);
    oled.drawLine(100, 29, 106, 31);

    oled.setDrawColor(1);
}

// --------------------------------------------------
// SURPRISED EYES
// --------------------------------------------------

static void drawSurprisedEyes()
{
    oled.setDrawColor(1);

    oled.drawDisc(36, 29, 13);
    oled.drawDisc(92, 29, 13);

    oled.setDrawColor(0);

    oled.drawDisc(36, 30, 5);
    oled.drawDisc(92, 30, 5);

    oled.setDrawColor(1);

    oled.drawDisc(34, 27, 2);
    oled.drawDisc(90, 27, 2);
}

// --------------------------------------------------
// MOUTHS
// --------------------------------------------------

static void drawSmile()
{
    oled.drawLine(48, 51, 53, 55);
    oled.drawLine(53, 55, 59, 57);
    oled.drawLine(59, 57, 64, 58);
    oled.drawLine(64, 58, 69, 57);
    oled.drawLine(69, 57, 75, 55);
    oled.drawLine(75, 55, 80, 51);
}

static void drawSpeakingMouth()
{
    // Use the audio level to control the mouth opening.
    float level = constrain(audioLevel, 0.0f, 1.0f);

    int width;
    int height;

    if (level < 0.12f)
    {
        // Lips almost closed
        oled.drawLine(54, 55, 60, 54);
        oled.drawLine(60, 54, 66, 54);
        oled.drawLine(66, 54, 73, 55);
        return;
    }
    else if (level < 0.40f)
    {
        // Small horizontal mouth opening
        width = 17 + (int)(level * 12);
        height = 4 + (int)(level * 7);
    }
    else if (level < 0.70f)
    {
        // Wider mouth, like pronouncing an open vowel
        width = 24;
        height = 8 + (int)(level * 5);
    }
    else
    {
        // Wide open mouth
        width = 29;
        height = 14;
    }

    int x = 64 - width / 2;
    int y = 55 - height / 2;

    // Outer lips
    oled.setDrawColor(1);
    oled.drawRBox(x, y, width, height, 4);

    // Dark inner mouth
    oled.setDrawColor(0);
    oled.drawRBox(
        x + 3,
        y + 3,
        width - 6,
        height - 5,
        2);

    // A small upper-teeth line on wider mouth shapes
    if (level >= 0.40f)
    {
        oled.setDrawColor(1);
        oled.drawLine(
            x + 7,
            y + 3,
            x + width - 7,
            y + 3);
    }

    oled.setDrawColor(1);
}

static void drawMouth()
{
    switch (currentState)
    {
    case FACE_HAPPY:
    case FACE_UNDERSTANDING:
        drawSmile();
        break;

    case FACE_SURPRISED:
        oled.drawRFrame(57, 45, 14, 15, 6);
        break;

    case FACE_CONFUSED:
        oled.drawLine(54, 54, 64, 51);
        oled.drawLine(64, 51, 74, 53);
        break;

    case FACE_SLEEPY:
        oled.drawLine(55, 55, 73, 55);
        break;

    case FACE_SPEAKING:
        drawSpeakingMouth();
        break;

    default:
        oled.drawLine(55, 53, 60, 55);
        oled.drawLine(60, 55, 64, 56);
        oled.drawLine(64, 56, 68, 55);
        oled.drawLine(68, 55, 73, 53);
        break;
    }
}

// --------------------------------------------------
// MAIN ANIMATION
// --------------------------------------------------

void updateFace()
{
    unsigned long now = millis();

    if (now - lastFrame < 100)
        return;
    lastFrame = now;

    // Understanding is temporary
    if (currentState == FACE_UNDERSTANDING &&
        now - stateStart >= 1000)
    {
        currentState = previousState;
        stateStart = now;
        scheduleBlink();
    }

    // Automatic blinking
    bool allowBlink =
        currentState == FACE_IDLE ||
        currentState == FACE_LISTENING ||
        currentState == FACE_THINKING ||
        currentState == FACE_SPEAKING;

    if (allowBlink && !blinking && now >= nextBlink)
    {
        blinking = true;
        blinkStart = now;
    }

    if (blinking && now - blinkStart >= 150)
    {
        blinking = false;
        scheduleBlink();
    }

    int pupilX = 0;
    int pupilY = 0;
    int eyeHeight = 30;

    switch (currentState)
    {
    case FACE_IDLE:
        // Relaxed eyes with occasional subtle glances
        pupilX = ((now / 1800) % 2 == 0) ? 0 : 1;
        break;

    case FACE_LISTENING:
        // Look directly at the user
        pupilX = 0;
        pupilY = 0;
        break;

    case FACE_THINKING:
    {
        unsigned long phase = ((now - stateStart) / 650) % 3;

        pupilY = -4;

        if (phase == 0)
            pupilX = -3;
        if (phase == 1)
            pupilX = 3;
        if (phase == 2)
            pupilX = 0;
        break;
    }

    case FACE_SPEAKING:
        pupilX = ((now / 900) % 2 == 0) ? -1 : 1;
        break;

    case FACE_HAPPY:
        eyeHeight = 19;
        break;

    case FACE_UNDERSTANDING:
        eyeHeight = 30;
        break;

    case FACE_CONFUSED:
        pupilX = 6;
        break;

    default:
        break;
    }

    // Blink animation
    // Blink animation: shrink vertically, then reopen
    if (blinking && allowBlink)
    {
        unsigned long elapsed = now - blinkStart;

        if (elapsed < 80)
        {
            eyeHeight = 30 - (int)(elapsed * 27 / 80);
        }
        else if (elapsed < 160)
        {
            eyeHeight = 3 + (int)((elapsed - 80) * 27 / 80);
        }
        else
        {
            eyeHeight = 30;
            blinking = false;
            scheduleBlink();
        }
    }

    oled.clearBuffer();

    // Draw the eyes for the current expression
    switch (currentState)
    {
    case FACE_SLEEPY:
        drawSleepyEyes();
        break;

    case FACE_SURPRISED:
        drawSurprisedEyes();
        break;

    default:
        drawNormalEyes(pupilX, pupilY, eyeHeight);
        break;
    }

    // Expression-specific eyebrows
    if (currentState == FACE_LISTENING)
    {
        // Attentive, raised eyebrows
        oled.drawLine(23, 10, 46, 10);
        oled.drawLine(79, 10, 102, 10);
    }

    if (currentState == FACE_HAPPY)
    {
        // Curved-looking upper eyelids
        oled.drawLine(22, 14, 28, 10);
        oled.drawLine(28, 10, 36, 9);
        oled.drawLine(36, 9, 44, 13);

        oled.drawLine(78, 13, 86, 9);
        oled.drawLine(86, 9, 94, 10);
        oled.drawLine(94, 10, 106, 14);
    }

    if (currentState == FACE_CONFUSED)
    {
        oled.drawLine(22, 9, 47, 13);
        oled.drawLine(79, 12, 105, 6);
    }

    if (currentState == FACE_THINKING)
    {
        oled.drawLine(25, 9, 45, 9);
        oled.drawLine(80, 9, 100, 9);
    }

    if (currentState == FACE_UNDERSTANDING)
    {
        // Raised eyebrows to show recognition
        oled.drawLine(23, 8, 46, 5);
        oled.drawLine(79, 5, 102, 8);
    }

    drawMouth();

    // Pause microphone during OLED transfer
    if (!pauseMicrophoneForDisplay())
        return;

    oled.sendBuffer();

    // Resume microphone immediately
    resumeMicrophoneAfterDisplay();
}
