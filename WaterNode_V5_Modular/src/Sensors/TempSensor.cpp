#include "TempSensor.h"
#include <cmath>

TempSensor::TempSensor() {
    oneWire = new OneWire(TEMP_SENSOR_PIN);
    sensors = new DallasTemperature(oneWire);
    offset = TEMP_OFFSET_DEFAULT;
    lastReading = 25.0;
    isCalibrating = false;
    calibrationBufferIndex = 0;
    
    for(int i = 0; i < 20; i++) {
        calibrationBuffer[i] = 0.0f;
    }
}

TempSensor::~TempSensor() {
    delete sensors;
    delete oneWire;
}

bool TempSensor::begin() {
    sensors->begin();
    int count = sensors->getDeviceCount();
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[TempSensor] Found %d DS18B20 sensors\n", count);
    }
    
    return count > 0;
}

float TempSensor::read() {
    sensors->requestTemperatures();
    float temp = sensors->getTempCByIndex(0);
    
    if (temp == DEVICE_DISCONNECTED_C) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[TempSensor] ERROR: Sensor disconnected");
        }
        return lastReading;
    }
    
    temp += offset;
    lastReading = temp;
    
    return temp;
}

// NEW: Get raw temperature without offset
float TempSensor::getCurrentRaw() {
    sensors->requestTemperatures();
    float temp = sensors->getTempCByIndex(0);
    
    if (temp == DEVICE_DISCONNECTED_C) {
        return lastReading - offset;  // Return last raw reading
    }
    
    return temp;
}

void TempSensor::setOffset(float offsetValue) {
    offset = offsetValue;
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[TempSensor] Offset set to %.2f°C\n", offset);
    }
}

float TempSensor::getOffset() {
    return offset;
}

// NEW: Calibration session management
void TempSensor::startCalibrationSession() {
    isCalibrating = true;
    calibrationBufferIndex = 0;
    for(int i = 0; i < 20; i++) {
        calibrationBuffer[i] = 0.0f;
    }
    if(WN_DEBUG_SENSORS) {
        Serial.println("[TempSensor] Calibration session started");
    }
}

void TempSensor::addCalibrationReading() {
    if(!isCalibrating) return;
    
    float temp = getCurrentRaw();
    calibrationBuffer[calibrationBufferIndex] = temp;
    calibrationBufferIndex = (calibrationBufferIndex + 1) % 20;
}

// NEW: Calculate standard deviation
float TempSensor::calculateStdDev() {
    if(calibrationBufferIndex < 5) return 999.0f;
    
    // Calculate mean
    float mean = 0.0f;
    int count = min(calibrationBufferIndex, 20);
    for(int i = 0; i < count; i++) {
        mean += calibrationBuffer[i];
    }
    mean /= count;
    
    // Calculate variance
    float variance = 0.0f;
    for(int i = 0; i < count; i++) {
        float diff = calibrationBuffer[i] - mean;
        variance += diff * diff;
    }
    variance /= count;
    
    return sqrt(variance);
}

// NEW: Get stability percentage
float TempSensor::getStability() {
    if(!isCalibrating || calibrationBufferIndex < 5) return 0.0f;
    
    float stdDev = calculateStdDev();
    
    // Convert stdDev to stability percentage
    // stdDev < 0.05°C = 100% stable
    // stdDev > 0.5°C = 0% stable
    float stability = 100.0f - (stdDev / 0.5f * 100.0f);
    if(stability < 0.0f) stability = 0.0f;
    if(stability > 100.0f) stability = 100.0f;
    
    return stability;
}

// NEW: Check if stable
bool TempSensor::isStable(float threshold) {
    float stdDev = calculateStdDev();
    return (stdDev < threshold);
}

// NEW: Get calibration status
TempSensor::CalibrationStatus TempSensor::getCalibrationStatus() {
    CalibrationStatus status;
    status.hasOffset = (offset != 0.0f);
    status.currentOffset = offset;
    status.rawTemperature = getCurrentRaw();
    status.calibratedTemperature = status.rawTemperature + offset;
    status.lastCalibration = 0;  // TODO: Store actual timestamp
    return status;
}

bool TempSensor::selfTest() {
    float temp = read();
    return (temp > TEMP_MIN && temp < TEMP_MAX);
}
