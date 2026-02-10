#ifndef TEMP_SENSOR_H
#define TEMP_SENSOR_H

#include <OneWire.h>
#include <DallasTemperature.h>
#include "../Config/Config.h"
#include "../Config/Pins.h"

class TempSensor {
private:
    OneWire* oneWire;
    DallasTemperature* sensors;
    float offset;
    float lastReading;
    
    // Calibration state
    bool isCalibrating;
    float calibrationBuffer[20];
    int calibrationBufferIndex;
    
    // Calculate standard deviation for stability
    float calculateStdDev();
    
public:
    TempSensor();
    ~TempSensor();
    
    bool begin();
    float read();
    void setOffset(float offsetValue);
    float getOffset();
    bool selfTest();
    
    // NEW: Calibration helpers
    float getStability();
    bool isStable(float threshold = 0.1f);  // 0.1°C threshold
    void startCalibrationSession();
    void addCalibrationReading();
    float getCurrentRaw();  // Get current reading without offset
    
    // NEW: Get calibration status
    struct CalibrationStatus {
        bool hasOffset;
        float currentOffset;
        float rawTemperature;
        float calibratedTemperature;
        unsigned long lastCalibration;
    };
    CalibrationStatus getCalibrationStatus();
};

#endif
