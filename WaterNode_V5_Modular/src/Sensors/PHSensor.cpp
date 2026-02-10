#include "PHSensor.h"
#include <cmath>
#include <esp_task_wdt.h>  // ✅ For watchdog reset
#include "Storage/StorageManager.h"

// ============================================================================
// CONSTRUCTOR & INITIALIZATION
// ============================================================================

PHSensor::PHSensor(Adafruit_ADS1X15* adsInstance) 
    : ads(adsInstance)
    , readIndex(0)
    , total(0.0f)
    , isCalibrating(false)
    , calibrationBufferIndex(0)
    , cal_4_voltage(0.0f)
    , cal_7_voltage(0.0f)
    , calibrationDirty(false)
    , storage(nullptr)  // ✅ Initialize storage pointer for reset
{
    // Initialize moving average filter
    for(int i = 0; i < FILTER_SIZE; i++) {
        readings[i] = 0.0f;
    }
    
    // Initialize calibration buffer
    for(int i = 0; i < CAL_BUFFER_SIZE; i++) {
        calibrationBuffer[i] = 0.0f;
    }
}

void PHSensor::begin() {
    // ✅ NOTE: Gain will be set before each read in readRaw()
    // This is important when sharing ADS1115 with multiple sensors
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ═══════════════════════════════════════");
        Serial.println("[PHSensor] ✅ Custom pH Sensor initialized");
        Serial.println("[PHSensor] ✅ ADS1115 uses 0-2.048V range (GAIN_TWO)");
        Serial.println("[PHSensor] ✅ Formula: DFRobot-compatible");
        Serial.println("[PHSensor] ✅ Storage: NVS only (no EEPROM)");
        Serial.println("[PHSensor] ⚡ Smoothing: 5 samples (FAST response: ~25s)");
        Serial.println("[PHSensor] Status: UNCALIBRATED (awaiting 2-point calibration)");
        Serial.println("[PHSensor] Required: pH 7.00 + pH 4.01 buffer solutions");
        Serial.println("[PHSensor] ═══════════════════════════════════════");
    }
}

// ============================================================================
// VOLTAGE READING (ADS1115) + OVERSAMPLING
// ============================================================================

float PHSensor::readRaw() {
    // ✅ Reset watchdog to prevent crashes during sensor read
    esp_task_wdt_reset();
    
    // Optimaler Gain für pH (ca. 1,4–1,8 V)
    ads->setGain(GAIN_TWO);  // ±2.048V range
    
    // Settling time
    delayMicroseconds(1000);
    
    // Dummy read zur Entkopplung
    ads->readADC_SingleEnded(ADS_CHANNEL);
    delayMicroseconds(500);
    
    // ✅ OVERSAMPLING
    const int SAMPLES = 16;  // ✅ V5.0.18 FIX: Increased oversampling 8 → 16
    long sum = 0;
    
    for (int i = 0; i < SAMPLES; i++) {
        int16_t adc = ads->readADC_SingleEnded(ADS_CHANNEL);
        sum += adc;
        delayMicroseconds(500);
    }
    
    float avgAdc = sum / (float)SAMPLES;
    float voltage = ads->computeVolts((int16_t)avgAdc);
    
    return voltage;
}

float PHSensor::getRawVoltage() {
    // ✅ V5.0.18 FIX: Return voltage in Volts (not mV) for better precision
    // ADS1115 resolution: 62.5µV - no need to lose precision with mV conversion
    return readRaw();  // Returns Volts directly
}

float PHSensor::getVoltage() {
    // Compatible: return voltage in Volts
    return getRawVoltage();
}

// ============================================================================
// pH READING (CUSTOM IMPLEMENTATION WITH DFROBOT FORMULA)
// ============================================================================

float PHSensor::read(float temperature) {
    // ✅ Reset watchdog at start of read
    esp_task_wdt_reset();
    
    // Read raw voltage from ADS1115 (in Volts)
    float voltage_V = readRaw();
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[pH] RAW: V=%.4fV, Temp=%.1f°C\n", 
                     voltage_V, temperature);
    }
    
    // ✅ Calculate pH using Volts directly (not mV)
    float pH = calculatePH(voltage_V, temperature);
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[pH] Calc: V=%.4fV, T=%.1f°C → pH=%.2f ", 
                     voltage_V, temperature, pH);
        
        if(getIsCalibrated()) {
            Serial.printf("(slope=%.2f%%)\n", calculateSlope());
        } else {
            Serial.println("(UNCALIBRATED - showing raw estimate)");
        }
    }
    
    // Moving average filter
    total -= readings[readIndex];
    readings[readIndex] = pH;
    total += readings[readIndex];
    readIndex = (readIndex + 1) % FILTER_SIZE;
    
    float filtered = total / FILTER_SIZE;
    
    // Clamp
    if(filtered < 0.0f) filtered = 0.0f;
    if(filtered > 14.0f) filtered = 14.0f;
    
    // ✅ Reset watchdog at end of read
    esp_task_wdt_reset();
    
    return filtered;
}

float PHSensor::calculatePH(float voltage, float temperature) {
    // ✅ V5.0.18 FIX: DFRobot pH formula using VOLTS (not mV)
    // This gives better precision: 0.0001V = 0.1mV
    
    if(!getIsCalibrated()) {
        // Uncalibrated: default linear approximation with Nernst
        float slope = -0.05916f;  // V per pH unit (59.16 mV = 0.05916 V)
        
        // Temperature compensation (Nernst equation)
        float tempFactor = (temperature + 273.15f) / 298.15f;
        slope = slope * tempFactor;
        
        // 7.0 pH typically at 1.5V (1500 mV)
        float pH = 7.0f + ((voltage - 1.5f) / slope);
        return pH;
    }
    
    // Calibrated: 2-point calibration using Volts
    float slope = (cal_7_voltage - cal_4_voltage) / 3.0f;  // V per pH
    
    if(fabs(slope) < 0.00001f) {
        // Fallback
        float fbSlope = -0.05916f;
        float tempFactor = (temperature + 273.15f) / 298.15f;
        fbSlope = fbSlope * tempFactor;
        float pH = 7.0f + ((voltage - 1.5f) / fbSlope);
        return pH;
    }
    
    // Simple linear relationship (DFRobot-compatible)
    float pH = 7.0f + ((voltage - cal_7_voltage) / slope);
    
    return pH;
}

// ============================================================================
// CALIBRATION FUNCTIONS
// ============================================================================

void PHSensor::calibrate(float ph, float voltage) {
    // ✅ V5.0.18: voltage is now in Volts (not mV)
    if(fabs(ph - 7.0f) < 0.1f) {
        cal_7_voltage = voltage;
        calibrationDirty = true;
        
        if(WN_DEBUG_SENSORS) {
            Serial.printf("[PHSensor] Calibration point: pH %.2f = %.4f V\n", ph, voltage);
        }
    } else if(fabs(ph - 4.0f) < 0.1f) {
        cal_4_voltage = voltage;
        calibrationDirty = true;
        
        if(WN_DEBUG_SENSORS) {
            Serial.printf("[PHSensor] Calibration point: pH %.2f = %.4f V\n", ph, voltage);
        }
    }
}

void PHSensor::startCalibrationSession() {
    isCalibrating = true;
    calibrationBufferIndex = 0;
    
    // Clear calibration buffer
    for(int i = 0; i < CAL_BUFFER_SIZE; i++) {
        calibrationBuffer[i] = 0.0f;
    }
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ✅ Calibration session started (buffer cleared)");
    }
}

void PHSensor::addCalibrationReading() {
    if(!isCalibrating) return;
    
    // Get current voltage reading
    float voltage = getRawVoltage();
    
    // Add to calibration buffer
    if(calibrationBufferIndex < CAL_BUFFER_SIZE) {
        calibrationBuffer[calibrationBufferIndex] = voltage;
        calibrationBufferIndex++;
    } else {
        // Buffer full, shift left and add new reading
        for(int i = 0; i < CAL_BUFFER_SIZE - 1; i++) {
            calibrationBuffer[i] = calibrationBuffer[i + 1];
        }
        calibrationBuffer[CAL_BUFFER_SIZE - 1] = voltage;
    }
}

float PHSensor::getStability() {
    if(calibrationBufferIndex < 5) return 0.0f;
    
    float stdDev = calculateStdDev();
    
    // Typical good stdDev for pH voltage is < 5 mV
    float stability = 100.0f - (stdDev * 20.0f);  // 5mV = 0% stability
    
    if(stability < 0.0f) stability = 0.0f;
    if(stability > 100.0f) stability = 100.0f;
    
    return stability;
}

bool PHSensor::isStable(float threshold) {
    if(calibrationBufferIndex < 10) return false;
    
    float stdDev = calculateStdDev();
    
    // Rough estimate: 59.16 mV = 1 pH
    float phVariation = stdDev / 59.16f;
    
    return phVariation <= threshold;
}

float PHSensor::calculateStdDev() {
    if(calibrationBufferIndex < 2) return 0.0f;
    
    // Calculate mean
    float sum = 0.0f;
    for(int i = 0; i < calibrationBufferIndex; i++) {
        sum += calibrationBuffer[i];
    }
    float mean = sum / calibrationBufferIndex;
    
    // Calculate variance
    float variance = 0.0f;
    for(int i = 0; i < calibrationBufferIndex; i++) {
        float diff = calibrationBuffer[i] - mean;
        variance += diff * diff;
    }
    variance /= calibrationBufferIndex;
    
    // Return standard deviation
    return sqrt(variance);
}

void PHSensor::calibratePoint(float voltage, float pH, float temperature, StorageManager* storage) {
    // ✅ V5.0.18: voltage is now in Volts (not mV)
    if(WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ═══════════════════════════════════════");
        Serial.printf("[PHSensor] 🔧 Calibrating pH %.2f:\n", pH);
        Serial.printf("[PHSensor]    Voltage: %.4f V\n", voltage);
        Serial.printf("[PHSensor]    Temp:    %.1f°C\n", temperature);
    }
    
    if(fabs(pH - 7.0f) < 0.1f) {
        cal_7_voltage = voltage;
        calibrationDirty = true;
        
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ✅ Neutral point (pH 7.0) calibrated");
        }
        
        if(storage) {
            this->storage = storage;
            saveToStorage(storage);
        }
    } else if(fabs(pH - 4.0f) < 0.1f) {
        cal_4_voltage = voltage;
        calibrationDirty = true;
        
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ✅ Acid point (pH 4.0) calibrated");
        }
        
        if(storage) {
            this->storage = storage;
            saveToStorage(storage);
        }
    }
    
    if(getIsCalibrated()) {
        if(WN_DEBUG_SENSORS) {
            Serial.printf("[PHSensor] ✅ 2-point calibration complete!\n");
            Serial.printf("[PHSensor]    Slope: %.5f V/pH (%.1f%%)\n", 
                         (cal_7_voltage - cal_4_voltage) / 3.0f, 
                         calculateSlope());
            Serial.println("[PHSensor] ✅ Calibration auto-saved to NVS!");
        }
    } else {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ⚠️  Partial calibration - need both points");
        }
    }
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ═══════════════════════════════════════");
    }
}

float PHSensor::calculateSlope() {
    if(!getIsCalibrated()) return 100.0f;
    
    // ✅ V5.0.18: Ideal slope at 25°C: 59.16 mV/pH = 0.05916 V/pH
    float slope = (cal_7_voltage - cal_4_voltage) / 3.0f;  // V/pH
    float idealSlope = 0.05916f;  // V/pH
    
    return (slope / idealSlope) * 100.0f;
}

bool PHSensor::selfTest() {
    float voltage = getRawVoltage();  // Now in Volts
    
    if(voltage < 0.0f || voltage > 5.0f) {
        if(WN_DEBUG_SENSORS) {
            Serial.printf("[PHSensor] Self-test FAILED: Voltage %.4f V out of range\n", voltage);
        }
        return false;
    }
    
    // Check if ADS1115 is responding
    ads->setGain(GAIN_ONE);
    int16_t adc = ads->readADC_SingleEnded(ADS_CHANNEL);
    if(adc == -1 || adc == 0x7FFF) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] Self-test FAILED: ADS1115 not responding");
        }
        return false;
    }
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[PHSensor] Self-test PASSED: Voltage %.4f V in range\n", voltage);
    }
    return true;
}

// ============================================================================
// STORAGE FUNCTIONS - NVS ONLY!
// ============================================================================

void PHSensor::loadFromStorage(StorageManager* storage) {
    if(!storage) return;
    
    // ✅ Store reference for resetCalibration()
    this->storage = storage;
    
    float lowPoint, lowValue, highPoint, highValue;
    storage->getPHCalibration(&lowPoint, &lowValue, &highPoint, &highValue);
    
    // pH 4 / pH 7 Voltages (stored in Volts)
    cal_4_voltage = lowPoint;
    cal_7_voltage = highPoint;
    
    calibrationDirty = false;
    
    if(getIsCalibrated()) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ═══════════════════════════════════════");
            Serial.printf("[PHSensor] ✅ Calibration loaded from NVS\n");
            Serial.printf("[PHSensor]    pH 4.0 = %.4f V\n", cal_4_voltage);
            Serial.printf("[PHSensor]    pH 7.0 = %.4f V\n", cal_7_voltage);
            Serial.printf("[PHSensor]    Slope  = %.5f V/pH (%.1f%%)\n", 
                         (cal_7_voltage - cal_4_voltage) / 3.0f,
                         calculateSlope());
            Serial.println("[PHSensor] ℹ️  Using custom formula (no EEPROM)");
            Serial.println("[PHSensor] ═══════════════════════════════════════");
        }
    } else {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ⚠️  No calibration found in NVS");
            Serial.println("[PHSensor]    Please calibrate using pH 7.0 + pH 4.0 buffers");
            Serial.println("[PHSensor]    pH values will be uncalibrated estimates");
        }
    }
}

void PHSensor::saveToStorage(StorageManager* storage) {
    if(!storage) return;
    
    // Only save if calibration exists
    if(!getIsCalibrated()) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ⚠️  Cannot save - sensor not calibrated");
        }
        return;
    }
    
    // ✅ Store reference for resetCalibration()
    this->storage = storage;
    
    // Store pH 4 / pH 7 Voltages (in Volts)
    storage->setPHCalibration(
        cal_4_voltage,  // lowPoint  = pH 4 Voltage
        cal_4_voltage,  // lowValue  = pH 4 Voltage
        cal_7_voltage,  // highPoint = pH 7 Voltage
        cal_7_voltage   // highValue = pH 7 Voltage
    );
    calibrationDirty = false;
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ═══════════════════════════════════════");
        Serial.printf("[PHSensor] ✅ Calibration saved to NVS\n");
        Serial.printf("[PHSensor]    pH 4.0 = %.4f V\n", cal_4_voltage);
        Serial.printf("[PHSensor]    pH 7.0 = %.4f V\n", cal_7_voltage);
        Serial.printf("[PHSensor]    Slope  = %.5f V/pH (%.1f%%)\n", 
                     (cal_7_voltage - cal_4_voltage) / 3.0f,
                     calculateSlope());
        Serial.println("[PHSensor] ℹ️  No EEPROM used - pure NVS storage");
        Serial.println("[PHSensor] ═══════════════════════════════════════");
    }
}

// ============================================================================
// GETTERS & STATUS
// ============================================================================

bool PHSensor::getIsCalibrated() const {
    return (cal_4_voltage > 0.0f && cal_7_voltage > 0.0f);
}

void PHSensor::resetCalibration() {
    if (WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ═══════════════════════════════════════");
        Serial.println("[PHSensor] ⚠️  CALIBRATION RESET INITIATED");
    }
    
    // Clear RAM calibration data
    cal_4_voltage = 0.0f;
    cal_7_voltage = 0.0f;
    calibrationDirty = false;
    
    // Clear NVS storage if available
    if (storage) {
        storage->setPHCalibration(0.0f, 0.0f, 0.0f, 0.0f);
        
        if (WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ✅ NVS storage cleared");
        }
    } else {
        if (WN_DEBUG_SENSORS) {
            Serial.println("[PHSensor] ⚠️  No storage reference - RAM only cleared");
        }
    }
    
    if (WN_DEBUG_SENSORS) {
        Serial.println("[PHSensor] ✅ All calibration data cleared");
        Serial.println("[PHSensor] ✅ Sensor is now UNCALIBRATED");
        Serial.println("[PHSensor] ℹ️  Please recalibrate using pH 4.0 + pH 7.0 buffers");
        Serial.println("[PHSensor] ═══════════════════════════════════════");
    }
}

PHSensor::CalibrationStatus PHSensor::getCalibrationStatus() {
    CalibrationStatus status;
    status.isCalibrated = getIsCalibrated();
    status.cal4Voltage = cal_4_voltage;
    status.cal7Voltage = cal_7_voltage;
    status.slopePercent = calculateSlope();
    status.isDirty = calibrationDirty;
    status.lastCalibration = 0;  // Could add timestamp tracking
    return status;
}