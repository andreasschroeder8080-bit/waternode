#ifndef HELPERS_H
#define HELPERS_H

#include <Arduino.h>

// Utility functions
inline float mapFloat(float x, float in_min, float in_max, float out_min, float out_max) {
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

inline float clamp(float value, float minVal, float maxVal) {
    if (value < minVal) return minVal;
    if (value > maxVal) return maxVal;
    return value;
}

inline bool inRange(float value, float target, float tolerance) {
    return abs(value - target) <= tolerance;
}

#endif
