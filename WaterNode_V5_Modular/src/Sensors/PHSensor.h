#ifndef PH_SENSOR_H
#define PH_SENSOR_H

#include <Arduino.h>
#include <Adafruit_ADS1X15.h>
// ✅ NO MORE DFRobot_PH.h - using custom implementation
#include "../Config/Config.h"

/**
 * PHSensor - Custom pH Meter Implementation
 * 
 * Features:
 * - DFRobot-compatible formulas (Nernst equation)
 * - 2-point calibration (pH 4.01 + pH 7.00)
 * - Temperature compensation
 * - NVS-only storage (no EEPROM)
 * - Moving average filter for stability
 * - Real-time calibration monitoring
 * - Electrode slope calculation
 * - Shows values even when uncalibrated
 * 
 * Hardware:
 * - DFRobot Gravity pH Meter V2.0 (SEN0161-V2) or compatible
 * - Connected via ADS1115 ADC (Channel 0)
 * - Voltage range: 0-5V (GAIN_TWOTHIRDS)
 * - pH range: 0-14
 * 
 * V5.0.18-FAST Changes:
 * - FILTER_SIZE: 30 → 5 (6x faster response: 25s statt 150s)
 * - Response time: ~25 seconds
 * - Still stable with 16x oversampling
 */
class PHSensor {
private:
    // Hardware
    Adafruit_ADS1X15* ads;
    // ✅ NO MORE DFRobot_PH object - custom implementation
    
    // ADS1115 Configuration
    static const uint8_t ADS_CHANNEL = 0;  // pH sensor on channel A0
    
    // ⚡ OPTIMIZED: Moving average filter (5 samples = fast response)
    // Was: 30 samples (150s response) → Now: 5 samples (25s response)
    static const int FILTER_SIZE = 5;  // ⚡ CHANGED FROM 30 TO 5!
    float readings[FILTER_SIZE];
    int readIndex;
    float total;
    
    // Calibration state
    bool isCalibrating;
    static const int CAL_BUFFER_SIZE = 20;
    float calibrationBuffer[CAL_BUFFER_SIZE];
    int calibrationBufferIndex;
    
    // Calibration data (stored in NVS)
    float cal_4_voltage;   // Voltage @ pH 4.01
    float cal_7_voltage;   // Voltage @ pH 7.00
    bool calibrationDirty; // Flag: unsaved calibration changes
    
    // ✅ Storage reference for resetCalibration() with NVS clearing
    class StorageManager* storage;
    
    // ✅ NEW: Private methods for custom implementation
    float readRaw();                                    // Read voltage from ADS1115
    float calculatePH(float voltage, float temperature); // Calculate pH from voltage
    float calculateStdDev();                           // Calculate standard deviation
    
public:
    /**
     * Constructor
     * @param adsInstance Pointer to initialized ADS1115 instance
     */
    PHSensor(Adafruit_ADS1X15* adsInstance);
    
    /**
     * Initialize sensor (call in setup())
     */
    void begin();
    
    /**
     * Read pH value with temperature compensation
     * Uses custom Nernst equation implementation
     * @param temperature Current water temperature in °C
     * @return pH value (0-14, shows estimate even if uncalibrated)
     */
    float read(float temperature);
    
    /**
     * Get raw voltage in mV (for calibration UI)
     * @return Voltage in millivolts (mV)
     */
    float getRawVoltage();
    
    /**
     * Get raw voltage in mV (compatible interface)
     * @return Voltage in millivolts (mV)
     */
    float getVoltage();
    
    /**
     * Manual 2-point calibration (legacy interface)
     * @param pH Target pH value (4.01 or 7.00)
     * @param voltage Measured voltage at this pH
     */
    void calibrate(float pH, float voltage);
    
    /**
     * Start calibration session (clears buffer)
     */
    void startCalibrationSession();
    
    /**
     * Add reading to calibration buffer (for stability monitoring)
     */
    void addCalibrationReading();
    
    /**
     * Get calibration stability (0-100%)
     * @return Stability percentage
     */
    float getStability();
    
    /**
     * Check if readings are stable
     * @param threshold Voltage stability threshold (default: 20mV)
     * @return true if stable
     */
    bool isStable(float threshold = 20.0f);
    
    /**
     * ✅ NEW: Custom 2-point calibration
     * Calibrate a single point (pH 4.01 or pH 7.00)
     * Uses custom formula (no DFRobot library)
     * @param voltage Measured voltage in mV
     * @param pH Target pH value (4.01 or 7.00)
     * @param temperature Current temperature in °C
     * @param storage StorageManager pointer for auto-save (optional)
     */
    void calibratePoint(float voltage, float pH, float temperature, StorageManager* storage = nullptr);
    
    /**
     * Calculate electrode slope (% of ideal)
     * @return Slope percentage (95-105% = good, <90% or >110% = replace electrode)
     */
    float calculateSlope();
    
    /**
     * Self-test: Check if sensor hardware is working
     * @return true if voltage is in valid range
     */
    bool selfTest();
    
    /**
     * Load calibration from NVS storage
     * Loads both pH 4.0 and pH 7.0 voltages
     * @param storage Pointer to StorageManager instance
     */
    void loadFromStorage(class StorageManager* storage);
    
    /**
     * Save calibration to NVS storage
     * Saves both pH 4.0 and pH 7.0 voltages
     * @param storage Pointer to StorageManager instance
     */
    void saveToStorage(class StorageManager* storage);
    
    // ========== GETTERS ==========
    
    /**
     * Get calibration point voltage (pH 4.01)
     */
    float getCal4V() const { return cal_4_voltage; }
    
    /**
     * Get calibration point voltage (pH 7.00)
     */
    float getCal7V() const { return cal_7_voltage; }
    
    /**
     * Check if sensor is calibrated
     * @return true if both calibration points are set
     */
    bool getIsCalibrated() const;
    
    /**
     * Check if calibration has unsaved changes
     */
    bool hasUnsavedCalibration() const { return calibrationDirty; }
    
    /**
     * Clear unsaved calibration flag (after save)
     */
    void clearDirtyFlag() { calibrationDirty = false; }
    
    /**
     * Reset/Clear calibration data (back to uncalibrated state)
     */
    void resetCalibration();
    
    // ========== CALIBRATION STATUS ==========
    
    /**
     * Calibration status structure
     */
    struct CalibrationStatus {
        bool isCalibrated;        // Both points calibrated?
        float cal7Voltage;        // Voltage @ pH 7.00 (mV)
        float cal4Voltage;        // Voltage @ pH 4.01 (mV)
        float slopePercent;       // ✅ RENAMED from 'slope' - Electrode slope (% of ideal)
        bool isDirty;             // Unsaved changes?
        unsigned long lastCalibration; // Timestamp
    };
    
    /**
     * Get comprehensive calibration status
     */
    CalibrationStatus getCalibrationStatus();
};

#endif // PH_SENSOR_H