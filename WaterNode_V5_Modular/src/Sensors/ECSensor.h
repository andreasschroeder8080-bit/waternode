#ifndef EC_SENSOR_H
#define EC_SENSOR_H

#include <Arduino.h>
#include <Adafruit_ADS1X15.h>
// ✅ NO MORE DFRobot_EC.h - using custom implementation
#include "../Config/Config.h"

/**
 * ECSensor - Custom EC Meter Implementation
 * 
 * Features:
 * - DFRobot-compatible formulas (no DFRobot library dependency)
 * - 1-point calibration (1413 µS/cm standard solution)
 * - Temperature compensation (2% per °C from 25°C)
 * - NVS-only storage (no EEPROM)
 * - Moving average filter for stability
 * - Real-time calibration monitoring
 * - TDS calculation (500 PPM scale)
 * - Shows values even when uncalibrated
 * 
 * Hardware:
 * - DFRobot Gravity EC Meter (SEN0244) or compatible
 * - Connected via ADS1115 ADC (Channel 1)
 * - Voltage range: 0-5V (GAIN_TWOTHIRDS)
 * - EC range: 0-20 mS/cm (0-20000 µS/cm)
 * 
 * V5.0.18-FAST Changes:
 * - FILTER_SIZE: 30 → 5 (6x faster response: 25s statt 150s)
 * - Response time: ~25 seconds
 * - Still stable with 16x oversampling
 */
class ECSensor {
private:
    // Hardware
    Adafruit_ADS1X15* ads;
    // ✅ NO MORE DFRobot_EC object - custom implementation
    
    // ADS1115 Configuration
    static const uint8_t ADS_CHANNEL = 1;  // EC sensor on channel A1
    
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
    float cal_1413_voltage;  // Voltage @ 1413 µS/cm
    float kValue;            // ✅ NEW: K-factor for calibration
    bool calibrationDirty;   // Flag: unsaved calibration changes
    
    // ✅ Storage reference for resetCalibration() with NVS clearing
    class StorageManager* storage;
    
    // ✅ NEW: Private methods for custom implementation
    float readRaw();                                    // Read voltage from ADS1115
    void calculateKFactor(float voltage, float temperature);  // Calculate K-factor
    float calculateStdDev();                           // Calculate standard deviation
    
public:
    /**
     * Constructor
     * @param adsInstance Pointer to initialized ADS1115 instance
     */
    ECSensor(Adafruit_ADS1X15* adsInstance);
    
    /**
     * Initialize sensor (call in setup())
     */
    void begin();
    
    /**
     * Read EC value with temperature compensation
     * Uses custom DFRobot-compatible formula
     * @param temperature Current water temperature in °C
     * @return EC value in µS/cm (shows estimate even if uncalibrated)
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
     * Calculate TDS from EC value
     * @param ec EC value in µS/cm
     * @return TDS in PPM (500 scale)
     */
    float getTDS(float ec);
    
    /**
     * Manual calibration (legacy interface)
     * @param ec Target EC value (1413 or 12880 µS/cm)
     * @param voltage Measured voltage
     */
    void calibrate(float ec, float voltage);
    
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
     * @param threshold EC stability threshold (default: 5 µS/cm)
     * @return true if stable
     */
    bool isStable(float threshold = 5.0f);
    
    /**
     * Custom 1-point calibration (1413 µS/cm standard)
     * Uses custom formula (no DFRobot library)
     * @param voltage Measured voltage in mV
     * @param temperature Current temperature in °C
     * @param storage StorageManager pointer for auto-save (optional)
     */
    void calibrateSinglePoint(float voltage, float temperature, StorageManager* storage = nullptr);
    
    /**
     * Calculate calibration factor (K value)
     * @return K-factor (typically 0.9-1.3)
     */
    float calculateCalibrationFactor();
    
    /**
     * Self-test: Check if sensor hardware is working
     * @return true if voltage is in valid range
     */
    bool selfTest();
    
    /**
     * Load calibration from NVS storage
     * Loads both voltage and K-factor
     * @param storage Pointer to StorageManager instance
     */
    void loadFromStorage(class StorageManager* storage);
    
    /**
     * Save calibration to NVS storage
     * Saves both voltage and K-factor
     * @param storage Pointer to StorageManager instance
     */
    void saveToStorage(class StorageManager* storage);
    
    // ========== GETTERS ==========
    
    /**
     * Get calibration point voltage (1413 µS/cm)
     */
    float getCal1413V() const { return cal_1413_voltage; }
    
    /**
     * Legacy getter for 2-point compatibility
     */
    float getCal12880V() const { return cal_1413_voltage; }
    
    /**
     * Get K-value (calibration factor)
     */
    float getKValue() const { return kValue; }
    
    /**
     * Check if sensor is calibrated
     * @return true if calibration point is set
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
        bool isCalibrated;            // Calibrated?
        float cal1413Voltage;         // Voltage @ 1413 µS/cm (mV)
        float calibrationFactor;      // K-factor
        float temperatureComp;        // Temp compensation (% per °C)
        bool isDirty;                 // Unsaved changes?
        unsigned long lastCalibration; // Timestamp
    };
    
    /**
     * Get comprehensive calibration status
     */
    CalibrationStatus getCalibrationStatus();
};

#endif // EC_SENSOR_H