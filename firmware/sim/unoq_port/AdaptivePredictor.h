#pragma once

#include <Arduino.h>

class AdaptivePredictor {
public:
    struct PredictionResult {
        float value;
        float confidence;
        float trend;
    };

    PredictionResult predict(float sample) {
        if (!initialized_) {
            initialized_ = true;
            filtered_ = sample;
            previous_ = sample;
            return {sample, 0.25f, 0.0f};
        }

        const float delta = sample - previous_;
        trend_ = 0.75f * trend_ + 0.25f * delta;
        filtered_ = 0.70f * filtered_ + 0.30f * sample;
        previous_ = sample;
        samples_++;
        const float confidence = min(95, 35 + samples_ * 5) / 100.0f;
        return {filtered_ + trend_, confidence, trend_};
    }

    void reset() {
        initialized_ = false;
        filtered_ = 0.0f;
        previous_ = 0.0f;
        trend_ = 0.0f;
        samples_ = 0;
    }

    int min(int a, int b) const;

private:
    bool initialized_ = false;
    float filtered_ = 0.0f;
    float previous_ = 0.0f;
    float trend_ = 0.0f;
    int samples_ = 0;
};
