#pragma once

#include <Arduino.h>

class SimpellerLEDEngine {
public:
    void applySystemState(
        bool emergency,
        bool sequenceActive,
        bool cleaning,
        bool warningTurbidity,
        bool warningConductivity,
        bool risingTrend,
        uint8_t mode,
        uint8_t sequenceStep,
        bool calibrating
    ) {
        (void)mode;
        (void)sequenceStep;

        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;

        if (emergency) {
            red = 255;
        } else if (warningTurbidity || warningConductivity || risingTrend) {
            red = 255;
            green = 96;
        } else if (calibrating || cleaning) {
            blue = 255;
        } else if (sequenceActive) {
            green = 120;
            blue = 255;
        } else {
            green = 255;
        }

#if defined(LED3_R_PIN) && defined(LED3_G_PIN) && defined(LED3_B_PIN)
        analogWrite(LED3_R_PIN, red);
        analogWrite(LED3_G_PIN, green);
        analogWrite(LED3_B_PIN, blue);
#endif
#if defined(LED4_R_PIN) && defined(LED4_G_PIN) && defined(LED4_B_PIN)
        analogWrite(LED4_R_PIN, red);
        analogWrite(LED4_G_PIN, green);
        analogWrite(LED4_B_PIN, blue);
#endif
    }
};

inline SimpellerLEDEngine LEDEngine;
