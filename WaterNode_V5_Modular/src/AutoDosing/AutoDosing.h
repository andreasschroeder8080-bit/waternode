#ifndef AUTODOSING_H
#define AUTODOSING_H

/**
 * @file AutoDosing.h
 * @brief Automatic pH and EC dosing controller for WaterNode V5.0.21
 * @version 5.0.24-EXPORT
 * 
 * Features:
 * - Continuous monitoring with configurable check intervals
 * - Independent pH and EC cooldowns
 * - Night mode (pause during dark hours)
 * - Daily statistics tracking
 * - NVS persistence for settings
 * - WebSocket log callback for dashboard integration
 */

#include <Arduino.h>
#include <Preferences.h>
#include <functional>  // For std::function (Lambda support!)

// Forward declarations
class PHSensor;
class ECSensor;
class TempSensor;
class PumpController;
class RatioBasedDosing;

// Pump indices (must match your Pins.h)
#ifndef PUMP_PH_DOWN
#define PUMP_PH_DOWN 0
#endif

#ifndef PUMP_PH_UP
#define PUMP_PH_UP 1
#endif

#ifndef PUMP_BASE_A
#define PUMP_BASE_A 2
#endif

#ifndef PUMP_BASE_B
#define PUMP_BASE_B 3
#endif

class AutoDosing {
public:
    // Log callback type - uses std::function for Lambda capture support!
    using LogCallback = std::function<void(const char* level, const char* message)>;
    
    AutoDosing();
    ~AutoDosing();
    
    /**
     * Initialize the AutoDosing controller
     * @param phSensor Pointer to pH sensor
     * @param ecSensor Pointer to EC sensor
     * @param tempSensor Pointer to temperature sensor
     * @param pumps Pointer to pump controller
     * @param dosing Pointer to ratio-based dosing (for target EC)
     */
    void begin(PHSensor* phSensor, ECSensor* ecSensor, TempSensor* tempSensor,
               PumpController* pumps, RatioBasedDosing* dosing);
    
    /**
     * Call this in main loop - handles timing and checks
     */
    void update();
    
    // ===== CONTROL =====
    void start();                    // Start auto-dosing
    void stop();                     // Stop auto-dosing
    bool isRunning() const { return _running; }
    
    // ===== SETTINGS - SETTERS =====
    void setEnabled(bool enabled);
    void setCheckInterval(uint16_t minutes);      // 1-60 minutes
    void setMaxDosePerCycle(float ml);            // Max ml per correction
    void setPHCooldown(uint16_t minutes);         // Cooldown after pH dose
    void setECCooldown(uint16_t minutes);         // Cooldown after EC dose
    void setPHTolerance(float tolerance);         // ±pH before correction
    void setECTolerance(float tolerance);         // ±µS/cm before correction
    void setPHEnabled(bool enabled);              // Enable pH corrections
    void setECEnabled(bool enabled);              // Enable EC corrections
    void setNightMode(bool enabled, uint8_t startHour = 22, uint8_t endHour = 6);
    void setTargetPH(float target);               // Override target pH
    void setTargetEC(float target);               // Override target EC
    
    // ===== SETTINGS - GETTERS =====
    bool isEnabled() const { return _enabled; }
    uint16_t getCheckInterval() const { return _checkIntervalMinutes; }
    float getMaxDosePerCycle() const { return _maxDosePerCycle; }
    uint16_t getPHCooldown() const { return _phCooldownMinutes; }
    uint16_t getECCooldown() const { return _ecCooldownMinutes; }
    float getPHTolerance() const { return _phTolerance; }
    float getECTolerance() const { return _ecTolerance; }
    bool isPHEnabled() const { return _phEnabled; }
    bool isECEnabled() const { return _ecEnabled; }
    bool isNightModeEnabled() const { return _nightModeEnabled; }
    uint8_t getNightStartHour() const { return _nightStartHour; }
    uint8_t getNightEndHour() const { return _nightEndHour; }
    float getTargetPH() const { return _targetPH; }
    float getTargetEC() const { return _targetEC; }
    
    // ===== STATUS - GETTERS =====
    bool isInNightMode() const;
    uint32_t getSecondsUntilNextCheck() const;
    uint32_t getPHCooldownRemaining() const;
    uint32_t getECCooldownRemaining() const;
    float getLastPHValue() const { return _lastPH; }
    float getLastECValue() const { return _lastEC; }
    const char* getLastAction() const { return _lastAction; }
    
    // ===== STATISTICS =====
    uint16_t getChecksToday() const { return _checksToday; }
    uint16_t getPHCorrectionsToday() const { return _phCorrectionsToday; }
    uint16_t getECDosingsToday() const { return _ecDosingsToday; }
    float getTotalPHDosedToday() const { return _totalPHDosedToday; }
    float getTotalECDosedToday() const { return _totalECDosedToday; }
    void resetDailyStats();
    
    // ===== PERSISTENCE =====
    void saveSettings();
    void loadSettings();
    
    // ===== CALLBACKS =====
    void setLogCallback(LogCallback cb) { _logCallback = cb; }
    
private:
    // Component pointers
    PHSensor* _phSensor;
    ECSensor* _ecSensor;
    TempSensor* _tempSensor;
    PumpController* _pumps;
    RatioBasedDosing* _dosing;
    
    // State
    bool _running;
    bool _enabled;
    unsigned long _lastCheckTime;
    unsigned long _lastPHDoseTime;
    unsigned long _lastECDoseTime;
    
    // Settings
    uint16_t _checkIntervalMinutes;
    float _maxDosePerCycle;
    uint16_t _phCooldownMinutes;
    uint16_t _ecCooldownMinutes;
    float _phTolerance;
    float _ecTolerance;
    bool _phEnabled;
    bool _ecEnabled;
    bool _nightModeEnabled;
    uint8_t _nightStartHour;
    uint8_t _nightEndHour;
    float _targetPH;
    float _targetEC;
    
    // Last readings
    float _lastPH;
    float _lastEC;
    float _lastTemp;
    char _lastAction[64];
    
    // Daily statistics
    uint16_t _checksToday;
    uint16_t _phCorrectionsToday;
    uint16_t _ecDosingsToday;
    float _totalPHDosedToday;
    float _totalECDosedToday;
    uint8_t _lastResetDay;
    
    // Callback - std::function allows Lambda with capture!
    LogCallback _logCallback;
    
    // Internal methods
    void runCheck();
    void performPHCorrection(float currentPH, float targetPH);
    void performECDosing(float currentEC, float targetEC);
    bool isPHCooldownReady() const;
    bool isECCooldownReady() const;
    void log(const char* level, const char* message);
    void checkDailyReset();
    
    // NVS namespace
    static const char* NVS_NAMESPACE;
};

#endif // AUTODOSING_H