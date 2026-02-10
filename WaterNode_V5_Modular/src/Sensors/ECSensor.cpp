#include "ECSensor.h"
#include <cmath>
#include <esp_task_wdt.h>  // ✅ For watchdog reset
#include "Storage/StorageManager.h"

// ============================================================================
// CONSTRUCTOR & INITIALIZATION
// ============================================================================

ECSensor::ECSensor(Adafruit_ADS1X15* adsInstance) 
    : ads(adsInstance)
    , readIndex(0)
    , total(0.0f)
    , isCalibrating(false)
    , calibrationBufferIndex(0)
    , cal_1413_voltage(0.0f)
    , kValue(1.0f)  // Default K-factor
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

void ECSensor::begin() {
    // ✅ NOTE: Gain will be set before each read in readRaw()
    // This is important when sharing ADS1115 with multiple sensors
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ═══════════════════════════════════════");
        Serial.println("[ECSensor] ✅ Custom EC Sensor initialized");
        Serial.println("[ECSensor] ✅ ADS1115 uses 0-3.3V range (GAIN_ONE)");
        Serial.println("[ECSensor] ✅ Formula: Custom implementation");
        Serial.println("[ECSensor] ✅ Storage: NVS only");
        Serial.println("[ECSensor] ⚡ Smoothing: 5 samples (FAST response: ~25s)");
        Serial.println("[ECSensor] Status: UNCALIBRATED (awaiting 1-point calibration)");
        Serial.println("[ECSensor] Required: 1413 µS/cm calibration solution");
        Serial.println("[ECSensor] ═══════════════════════════════════════");
    }
}

// ============================================================================
// VOLTAGE READING (ADS1115) + OVERSAMPLING
// ============================================================================

float ECSensor::readRaw() {
    // ✅ Reset watchdog to prevent crashes during sensor read
    esp_task_wdt_reset();
    
    // ✅ CRITICAL: Set gain BEFORE each read for 3.3V sensors
    ads->setGain(GAIN_ONE);  // ±4.096V range = 0.125mV/bit (optimal for 3.3V)
    
    // Settling time after gain change
    delayMicroseconds(1000);
    
    // Dummy read to clear any residual charge
    ads->readADC_SingleEnded(ADS_CHANNEL);
    delayMicroseconds(500);
    
    // ✅ OVERSAMPLING: mehrere Messungen mitteln für weniger Rauschen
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

float ECSensor::getRawVoltage() {
    // ✅ V5.0.18 FIX: Return voltage in Volts (not mV) for better precision
    // ADS1115 resolution: 125µV @ GAIN_ONE - no need to lose precision with mV conversion
    return readRaw();  // Returns Volts directly
}

float ECSensor::getVoltage() {
    // Compatible: return voltage in Volts
    return getRawVoltage();
}

// ============================================================================
// EC READING (CUSTOM IMPLEMENTATION)
// ============================================================================

float ECSensor::read(float temperature) {
    // ✅ Reset watchdog at start of read
    esp_task_wdt_reset();
    
    // Read raw voltage from ADS1115 (in Volts)
    float voltage_V = readRaw();
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[EC] RAW: V=%.4fV, Temp=%.1f°C\n", 
                     voltage_V, temperature);
    }
    
    // ✅ V5.0.18: CUSTOM EC CALCULATION using Volts directly
    // Formula: EC = (1000 * V) / (820 * 0.2)  where V is in Volts
    // This is more precise than converting to mV first
    float rawEC = 1000.0f * voltage_V / 820.0f / 0.2f;  // µS/cm
    
    // Temperature compensation (2% per °C from 25°C)
    float compensationCoef = 1.0f + 0.02f * (temperature - 25.0f);
    
    // K-factor calibration
    float ec = getIsCalibrated() ? 
               (rawEC * kValue / compensationCoef) : 
               (rawEC / compensationCoef);  // Uncalibrated: estimate only
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[EC] Calc: rawEC=%.1f, comp=%.3f, K=%.3f → EC=%.0f µS/cm ", 
                     rawEC, compensationCoef, kValue, ec);
        
        if(getIsCalibrated()) {
            Serial.println("✅ CALIBRATED");
        } else {
            Serial.println("⚠️  UNCALIBRATED");
        }
    }
    
    // Moving average filter
    total -= readings[readIndex];
    readings[readIndex] = ec;
    total += readings[readIndex];
    readIndex = (readIndex + 1) % FILTER_SIZE;
    
    float filtered = total / FILTER_SIZE;
    
    // Clamp
    if(filtered < 0.0f) filtered = 0.0f;
    if(filtered > 20000.0f) filtered = 20000.0f;  // Max 20 mS/cm
    
    // ✅ Reset watchdog at end of read
    esp_task_wdt_reset();
    
    return filtered;
}

float ECSensor::getTDS(float ec) {
    // Convert EC (µS/cm) to TDS (PPM), 500 scale
    return ec * 0.5f;
}

// ============================================================================
// CALIBRATION FUNCTIONS
// ============================================================================

void ECSensor::calibrate(float ec, float voltage) {
    // Legacy manual calibration
    if(ec > 1000.0f) {
        // 1413 µS/cm calibration point
        cal_1413_voltage = voltage;
        
        // Calculate new K-factor
        calculateKFactor(voltage, 25.0f);
        
        calibrationDirty = true;
        
        if(WN_DEBUG_SENSORS) {
            Serial.printf("[ECSensor] Manual calibration: %.0f µS/cm = %.1f mV, K=%.3f\n", 
                         ec, voltage, kValue);
        }
    }
}

void ECSensor::startCalibrationSession() {
    isCalibrating = true;
    calibrationBufferIndex = 0;
    
    // Clear calibration buffer
    for(int i = 0; i < CAL_BUFFER_SIZE; i++) {
        calibrationBuffer[i] = 0.0f;
    }
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ✅ Calibration session started (buffer cleared)");
    }
}

void ECSensor::addCalibrationReading() {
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

float ECSensor::getStability() {
    if(calibrationBufferIndex < 5) return 0.0f;
    
    float stdDev = calculateStdDev();
    
    // Typical good stdDev for EC voltage is < 10 mV
    float stability = 100.0f - (stdDev * 10.0f);  // 10mV = 0% stability
    
    if(stability < 0.0f) stability = 0.0f;
    if(stability > 100.0f) stability = 100.0f;
    
    return stability;
}

bool ECSensor::isStable(float threshold) {
    if(calibrationBufferIndex < 10) return false;
    
    float stdDev = calculateStdDev();
    
    // Rough estimate: 1 mV ≈ 2 µS/cm
    float ecVariation = stdDev * 2.0f;
    
    return ecVariation <= threshold;
}

float ECSensor::calculateStdDev() {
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

void ECSensor::calibrateSinglePoint(float voltage, float temperature, StorageManager* storage) {
    // 1-point calibration at 1413 µS/cm
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ═══════════════════════════════════════");
        Serial.printf("[ECSensor] 🔧 Calibrating (1413 µS/cm):\n");
        Serial.printf("[ECSensor]    Voltage: %.1f mV\n", voltage);
        Serial.printf("[ECSensor]    Temp:    %.1f°C\n", temperature);
    }
    
    // Calculate K-factor
    calculateKFactor(voltage, temperature);
    
    // Store calibration voltage
    cal_1413_voltage = voltage;
    calibrationDirty = true;
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[ECSensor] ✅ Calibration complete!\n");
        Serial.printf("[ECSensor]    K-factor: %.3f\n", kValue);
    }
    
    // ✅ AUTO-SAVE: Save immediately after calibration (use passed storage!)
    if(storage) {
        // Store reference for future use
        this->storage = storage;
        saveToStorage(storage);
        if(WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ✅ Calibration auto-saved to NVS!");
        }
    }
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ═══════════════════════════════════════");
    }
}

void ECSensor::calculateKFactor(float voltage, float temperature) {
    // Calculate K-factor for 1413 µS/cm calibration
    
    // Raw EC value at this voltage
    float rawEC = 1000.0f * voltage / 820.0f / 200.0f;
    
    // Temperature compensation
    float compensationCoef = 1.0f + 0.02f * (temperature - 25.0f);
    
    // K-factor = (target_EC * comp) / rawEC
    kValue = (1413.0f * compensationCoef) / rawEC;
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[ECSensor] K-factor calculation:\n");
        Serial.printf("[ECSensor]    rawEC = %.3f\n", rawEC);
        Serial.printf("[ECSensor]    comp  = %.3f\n", compensationCoef);
        Serial.printf("[ECSensor]    K     = %.3f\n", kValue);
    }
}

float ECSensor::calculateCalibrationFactor() {
    // Return current K-factor
    return kValue;
}

bool ECSensor::selfTest() {
    float voltage = getRawVoltage();
    
    // Check if voltage is in reasonable range for EC sensor
    if(voltage < 0.0f || voltage > 5000.0f) {
        if(WN_DEBUG_SENSORS) {
            Serial.printf("[ECSensor] Self-test FAILED: Voltage %.1f mV out of range\n", voltage);
        }
        return false;
    }
    
    // Check if ADS1115 is responding
    ads->setGain(GAIN_ONE);
    int16_t adc = ads->readADC_SingleEnded(ADS_CHANNEL);
    if(adc == -1 || adc == 0x7FFF) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] Self-test FAILED: ADS1115 not responding");
        }
        return false;
    }
    
    if(WN_DEBUG_SENSORS) {
        Serial.printf("[ECSensor] Self-test PASSED: Voltage %.1f mV in range\n", voltage);
    }
    return true;
}

// ============================================================================
// STORAGE FUNCTIONS - NVS ONLY
// ============================================================================

void ECSensor::loadFromStorage(StorageManager* storage) {
    if(!storage) return;
    
    // ✅ Store reference for resetCalibration()
    this->storage = storage;
    
    float lowPoint, lowValue, highPoint, highValue;
    storage->getECCalibration(&lowPoint, &lowValue, &highPoint, &highValue);
    
    // Voltage at 1413 µS/cm
    cal_1413_voltage = lowPoint;
    
    // lowValue wird als K-Faktor verwendet
    if(lowValue < 10.0f || lowValue > 1000.0f) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ═══════════════════════════════════════");
            Serial.println("[ECSensor] ⚠️  INVALID K-FACTOR DETECTED!");
            Serial.printf("[ECSensor]    Found: %.2f\n", lowValue);
            Serial.println("[ECSensor]    Expected: 10-1000 (typical 100-300)");
            Serial.println("[ECSensor]    Action: Please re-calibrate sensor");
            Serial.println("[ECSensor] ═══════════════════════════════════════");
        }
        
        // Reset to uncalibrated state
        cal_1413_voltage = 0.0f;
        kValue = 1.0f;
        calibrationDirty = false;
        return;
    }
    
    // Valid calibration
    kValue = lowValue;
    calibrationDirty = false;
    
    if(cal_1413_voltage > 0.0f && kValue > 0.0f) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ═══════════════════════════════════════");
            Serial.printf("[ECSensor] ✅ Calibration loaded from NVS\n");
            Serial.printf("[ECSensor]    1413 µS/cm = %.1f mV\n", cal_1413_voltage);
            Serial.printf("[ECSensor]    K-factor    = %.3f\n", kValue);
            Serial.println("[ECSensor] ═══════════════════════════════════════");
        }
    } else {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ⚠️  No calibration found in NVS");
            Serial.println("[ECSensor]    Please calibrate using 1413 µS/cm solution");
        }
    }
}

void ECSensor::saveToStorage(StorageManager* storage) {
    if(!storage) return;
    
    // Only save if we actually have calibration data
    if(!getIsCalibrated()) {
        if(WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ⚠️  Cannot save - sensor not calibrated");
        }
        return;
    }
    
    // ✅ Store reference for resetCalibration()
    this->storage = storage;
    
    // SAVE: voltage + K-Faktor
    storage->setECCalibration(
        cal_1413_voltage,  // lowPoint  = voltage
        kValue,            // lowValue  = K-factor
        cal_1413_voltage,  // highPoint = voltage (duplicate)
        kValue             // highValue = K-factor (duplicate)
    );
    
    calibrationDirty = false;
    
    if(WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ═══════════════════════════════════════");
        Serial.printf("[ECSensor] ✅ Calibration saved to NVS\n");
        Serial.printf("[ECSensor]    Voltage:  %.1f mV\n", cal_1413_voltage);
        Serial.printf("[ECSensor]    K-factor: %.3f\n", kValue);
        Serial.println("[ECSensor] ═══════════════════════════════════════");
    }
}

// ============================================================================
// GETTERS & STATUS
// ============================================================================

bool ECSensor::getIsCalibrated() const {
    // Align mit Validierungsbereich: 10–1000
    return (cal_1413_voltage > 0.0f && kValue > 10.0f && kValue < 1000.0f);
}

void ECSensor::resetCalibration() {
    if (WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ═══════════════════════════════════════");
        Serial.println("[ECSensor] ⚠️  CALIBRATION RESET INITIATED");
    }
    
    // Clear RAM calibration data
    cal_1413_voltage = 0.0f;
    kValue = 1.0f;  // Reset to default
    calibrationDirty = false;
    
    // Clear NVS storage if available
    if (storage) {
        storage->setECCalibration(0.0f, 1.0f, 0.0f, 1.0f);
        
        if (WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ✅ NVS storage cleared");
        }
    } else {
        if (WN_DEBUG_SENSORS) {
            Serial.println("[ECSensor] ⚠️  No storage reference - RAM only cleared");
        }
    }
    
    if (WN_DEBUG_SENSORS) {
        Serial.println("[ECSensor] ✅ All calibration data cleared");
        Serial.println("[ECSensor] ✅ Sensor is now UNCALIBRATED");
        Serial.println("[ECSensor] ℹ️  Please recalibrate using 1413 µS/cm solution");
        Serial.println("[ECSensor] ═══════════════════════════════════════");
    }
}

ECSensor::CalibrationStatus ECSensor::getCalibrationStatus() {
    CalibrationStatus status;
    status.isCalibrated = getIsCalibrated();
    status.cal1413Voltage = cal_1413_voltage;
    status.calibrationFactor = kValue;
    status.temperatureComp = 2.0f;  // 2% per °C from 25°C
    status.isDirty = calibrationDirty;
    status.lastCalibration = 0;  // Could add timestamp tracking
    return status;
}