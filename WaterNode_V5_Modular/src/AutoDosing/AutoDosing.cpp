#include "AutoDosing.h"
#include "../Sensors/PHSensor.h"
#include "../Sensors/ECSensor.h"
#include "../Sensors/TempSensor.h"
#include "../Pumps/PumpController.h"
#include "../RatioDosing/RatioBasedDosing.h"
#include "../Storage/DosingHistory.h"  // V5.0.24-EXPORT
#include <time.h>

// V5.0.24: External DosingHistory reference (defined in main.cpp)
extern DosingHistory dosingHistory;

// NVS namespace for settings persistence
const char* AutoDosing::NVS_NAMESPACE = "autodosing";

AutoDosing::AutoDosing() 
    : _phSensor(nullptr)
    , _ecSensor(nullptr)
    , _tempSensor(nullptr)
    , _pumps(nullptr)
    , _dosing(nullptr)
    , _running(false)
    , _enabled(false)
    , _lastCheckTime(0)
    , _lastPHDoseTime(0)
    , _lastECDoseTime(0)
    , _checkIntervalMinutes(5)
    , _maxDosePerCycle(2.0f)
    , _phCooldownMinutes(15)
    , _ecCooldownMinutes(30)
    , _phTolerance(0.2f)
    , _ecTolerance(100.0f)
    , _phEnabled(true)
    , _ecEnabled(true)
    , _nightModeEnabled(true)
    , _nightStartHour(22)
    , _nightEndHour(6)
    , _targetPH(6.0f)
    , _targetEC(1200.0f)
    , _lastPH(0.0f)
    , _lastEC(0.0f)
    , _lastTemp(25.0f)
    , _checksToday(0)
    , _phCorrectionsToday(0)
    , _ecDosingsToday(0)
    , _totalPHDosedToday(0.0f)
    , _totalECDosedToday(0.0f)
    , _lastResetDay(0)
    , _logCallback(nullptr)
{
    memset(_lastAction, 0, sizeof(_lastAction));
    strcpy(_lastAction, "Initialized");
}

AutoDosing::~AutoDosing() {
    stop();
}

void AutoDosing::begin(PHSensor* phSensor, ECSensor* ecSensor, TempSensor* tempSensor,
                       PumpController* pumps, RatioBasedDosing* dosing) {
    _phSensor = phSensor;
    _ecSensor = ecSensor;
    _tempSensor = tempSensor;
    _pumps = pumps;
    _dosing = dosing;
    
    // Load saved settings from NVS
    loadSettings();
    
    log("INFO", "AutoDosing initialized");
    Serial.println("[AutoDosing] Initialized");
    Serial.printf("[AutoDosing] Check interval: %d min, pH cooldown: %d min, EC cooldown: %d min\n",
                  _checkIntervalMinutes, _phCooldownMinutes, _ecCooldownMinutes);
}

void AutoDosing::start() {
    if (!_phSensor || !_ecSensor || !_tempSensor || !_pumps) {
        log("ERROR", "Cannot start - missing components");
        return;
    }
    
    _running = true;
    _enabled = true;
    _lastCheckTime = millis();
    
    log("SUCCESS", "AutoDosing STARTED");
    strcpy(_lastAction, "Started");
    Serial.println("[AutoDosing] ✅ STARTED");
}

void AutoDosing::stop() {
    _running = false;
    
    log("WARNING", "AutoDosing STOPPED");
    strcpy(_lastAction, "Stopped");
    Serial.println("[AutoDosing] ⏹️ STOPPED");
}

void AutoDosing::update() {
    if (!_running || !_enabled) return;
    
    // Check for daily stats reset (new day)
    checkDailyReset();
    
    // Check if we're in night mode
    if (_nightModeEnabled && isInNightMode()) {
        return;  // Skip checks during night
    }
    
    // Check interval elapsed?
    unsigned long intervalMs = (unsigned long)_checkIntervalMinutes * 60UL * 1000UL;
    if (millis() - _lastCheckTime >= intervalMs) {
        runCheck();
        _lastCheckTime = millis();
    }
}

void AutoDosing::runCheck() {
    _checksToday++;
    
    // Get current temperature for sensor readings
    // TempSensor::read() returns temperature in °C
    float temperature = _tempSensor ? _tempSensor->read() : 25.0f;
    if (temperature < -50.0f || temperature > 100.0f) {
        temperature = 25.0f;  // Fallback if sensor error
    }
    _lastTemp = temperature;
    
    // Read current pH and EC values
    // PHSensor::read(temperature) returns pH value with temperature compensation
    // ECSensor::read(temperature) returns EC in µS/cm with temperature compensation
    float currentPH = _phSensor ? _phSensor->read(temperature) : 0.0f;
    float currentEC = _ecSensor ? _ecSensor->read(temperature) : 0.0f;
    
    _lastPH = currentPH;
    _lastEC = currentEC;
    
    // Get target values (from dosing controller or our settings)
    float targetPH = _targetPH;
    float targetEC = _targetEC;
    
    // If dosing controller is attached, use its target EC
    if (_dosing) {
        float dosingTargetEC = _dosing->getTargetEC();
        if (dosingTargetEC > 0) {
            targetEC = dosingTargetEC;
        }
    }
    
    char logMsg[128];
    snprintf(logMsg, sizeof(logMsg), "Check: pH=%.2f (target %.2f), EC=%.0f (target %.0f)",
             currentPH, targetPH, currentEC, targetEC);
    log("INFO", logMsg);
    
    // Check pH correction
    if (_phEnabled && isPHCooldownReady()) {
        float phDiff = currentPH - targetPH;
        
        if (fabs(phDiff) > _phTolerance) {
            performPHCorrection(currentPH, targetPH);
        }
    }
    
    // Check EC dosing
    if (_ecEnabled && isECCooldownReady()) {
        float ecDiff = targetEC - currentEC;
        
        if (ecDiff > _ecTolerance) {
            // EC too low - need to add nutrients
            performECDosing(currentEC, targetEC);
        }
    }
}

void AutoDosing::performPHCorrection(float currentPH, float targetPH) {
    if (!_pumps) return;
    
    float phDiff = currentPH - targetPH;
    
    // Calculate dose based on difference
    // Roughly: 1ml pH Down lowers ~0.1-0.2 pH per 100L
    // We use a conservative approach
    float doseML = fabs(phDiff) * 2.0f;  // 2ml per 0.1 pH difference
    
    // Cap at max dose
    if (doseML > _maxDosePerCycle) {
        doseML = _maxDosePerCycle;
    }
    
    // Minimum dose
    if (doseML < 0.5f) {
        doseML = 0.5f;
    }
    
    uint8_t pumpId;
    const char* pumpName;
    
    if (phDiff > 0) {
        // pH too high - use pH Down
        pumpId = PUMP_PH_DOWN;
        pumpName = "pH Down";
    } else {
        // pH too low - use pH Up
        pumpId = PUMP_PH_UP;
        pumpName = "pH Up";
    }
    
    // Start dosing using PumpController::startDosing(pumpId, ml)
    if (_pumps->startDosing(pumpId, doseML)) {
        _lastPHDoseTime = millis();
        _phCorrectionsToday++;
        _totalPHDosedToday += doseML;
        
        char logMsg[128];
        snprintf(logMsg, sizeof(logMsg), "pH correction: %.1fml %s (pH %.2f → %.2f)",
                 doseML, pumpName, currentPH, targetPH);
        log("SUCCESS", logMsg);
        snprintf(_lastAction, sizeof(_lastAction), "%.1fml %s", doseML, pumpName);
        
        Serial.printf("[AutoDosing] ✅ Dosed %.1fml %s\n", doseML, pumpName);
        
        // V5.0.24: Record to DosingHistory
        uint16_t estimatedDurationMs = (uint16_t)(doseML * 1000);  // ~1ml/sec estimate
        dosingHistory.addEntry(pumpId, doseML, estimatedDurationMs, DosingReason::AUTO_PH);
    } else {
        log("ERROR", "Failed to start pH pump");
    }
}

void AutoDosing::performECDosing(float currentEC, float targetEC) {
    if (!_pumps) return;
    
    float ecDeficit = targetEC - currentEC;
    
    // Calculate nutrient dose based on deficit
    // Roughly: 1ml nutrients raises ~20-50 µS/cm per 100L
    // We use a conservative approach
    float doseML = ecDeficit / 50.0f;  // 1ml per 50 µS/cm deficit
    
    // Cap at max dose
    if (doseML > _maxDosePerCycle) {
        doseML = _maxDosePerCycle;
    }
    
    // Minimum dose
    if (doseML < 0.5f) {
        doseML = 0.5f;
    }
    
    // Split between Base A and Base B (50/50)
    float baseA_ml = doseML / 2.0f;
    float baseB_ml = doseML / 2.0f;
    
    bool success = true;
    
    // Dose Base A using PumpController::startDosing(pumpId, ml)
    if (!_pumps->startDosing(PUMP_BASE_A, baseA_ml)) {
        log("ERROR", "Failed to start Base A pump");
        success = false;
    }
    
    // Small delay between doses (handled by pump controller queue)
    delay(100);
    
    // Dose Base B using PumpController::startDosing(pumpId, ml)
    if (!_pumps->startDosing(PUMP_BASE_B, baseB_ml)) {
        log("ERROR", "Failed to start Base B pump");
        success = false;
    }
    
    if (success) {
        _lastECDoseTime = millis();
        _ecDosingsToday++;
        _totalECDosedToday += doseML;
        
        char logMsg[128];
        snprintf(logMsg, sizeof(logMsg), "EC dosing: %.1fml Base A + %.1fml Base B (EC %.0f → %.0f)",
                 baseA_ml, baseB_ml, currentEC, targetEC);
        log("SUCCESS", logMsg);
        snprintf(_lastAction, sizeof(_lastAction), "%.1fml nutrients", doseML);
        
        Serial.printf("[AutoDosing] ✅ Dosed %.1fml Base A + %.1fml Base B\n", baseA_ml, baseB_ml);
        
        // V5.0.24: Record both doses to DosingHistory
        uint16_t durationA = (uint16_t)(baseA_ml * 1000);  // ~1ml/sec estimate
        uint16_t durationB = (uint16_t)(baseB_ml * 1000);
        dosingHistory.addEntry(PUMP_BASE_A, baseA_ml, durationA, DosingReason::AUTO_EC);
        dosingHistory.addEntry(PUMP_BASE_B, baseB_ml, durationB, DosingReason::AUTO_EC);
    }
}

bool AutoDosing::isPHCooldownReady() const {
    if (_lastPHDoseTime == 0) return true;
    
    unsigned long cooldownMs = (unsigned long)_phCooldownMinutes * 60UL * 1000UL;
    return (millis() - _lastPHDoseTime) >= cooldownMs;
}

bool AutoDosing::isECCooldownReady() const {
    if (_lastECDoseTime == 0) return true;
    
    unsigned long cooldownMs = (unsigned long)_ecCooldownMinutes * 60UL * 1000UL;
    return (millis() - _lastECDoseTime) >= cooldownMs;
}

bool AutoDosing::isInNightMode() const {
    if (!_nightModeEnabled) return false;
    
    // Get current hour from system time
    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);
    
    if (timeinfo == nullptr) {
        return false;  // No time available, don't pause
    }
    
    uint8_t currentHour = timeinfo->tm_hour;
    
    // Handle overnight range (e.g., 22:00 - 06:00)
    if (_nightStartHour > _nightEndHour) {
        // Night spans midnight
        return (currentHour >= _nightStartHour || currentHour < _nightEndHour);
    } else {
        // Night is within same day (unusual but supported)
        return (currentHour >= _nightStartHour && currentHour < _nightEndHour);
    }
}

uint32_t AutoDosing::getSecondsUntilNextCheck() const {
    if (!_running) return 0;
    
    unsigned long intervalMs = (unsigned long)_checkIntervalMinutes * 60UL * 1000UL;
    unsigned long elapsed = millis() - _lastCheckTime;
    
    if (elapsed >= intervalMs) return 0;
    
    return (intervalMs - elapsed) / 1000;
}

uint32_t AutoDosing::getPHCooldownRemaining() const {
    if (_lastPHDoseTime == 0) return 0;
    
    unsigned long cooldownMs = (unsigned long)_phCooldownMinutes * 60UL * 1000UL;
    unsigned long elapsed = millis() - _lastPHDoseTime;
    
    if (elapsed >= cooldownMs) return 0;
    
    return (cooldownMs - elapsed) / 1000;
}

uint32_t AutoDosing::getECCooldownRemaining() const {
    if (_lastECDoseTime == 0) return 0;
    
    unsigned long cooldownMs = (unsigned long)_ecCooldownMinutes * 60UL * 1000UL;
    unsigned long elapsed = millis() - _lastECDoseTime;
    
    if (elapsed >= cooldownMs) return 0;
    
    return (cooldownMs - elapsed) / 1000;
}

void AutoDosing::checkDailyReset() {
    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);
    
    if (timeinfo == nullptr) return;
    
    uint8_t currentDay = timeinfo->tm_mday;
    
    if (_lastResetDay != currentDay) {
        resetDailyStats();
        _lastResetDay = currentDay;
        log("INFO", "Daily statistics reset");
    }
}

void AutoDosing::resetDailyStats() {
    _checksToday = 0;
    _phCorrectionsToday = 0;
    _ecDosingsToday = 0;
    _totalPHDosedToday = 0.0f;
    _totalECDosedToday = 0.0f;
}

// ===== SETTERS =====

void AutoDosing::setEnabled(bool enabled) {
    _enabled = enabled;
    if (enabled && !_running) {
        start();
    } else if (!enabled && _running) {
        stop();
    }
}

void AutoDosing::setCheckInterval(uint16_t minutes) {
    if (minutes >= 1 && minutes <= 60) {
        _checkIntervalMinutes = minutes;
    }
}

void AutoDosing::setMaxDosePerCycle(float ml) {
    if (ml >= 0.1f && ml <= 50.0f) {
        _maxDosePerCycle = ml;
    }
}

void AutoDosing::setPHCooldown(uint16_t minutes) {
    if (minutes >= 1 && minutes <= 120) {
        _phCooldownMinutes = minutes;
    }
}

void AutoDosing::setECCooldown(uint16_t minutes) {
    if (minutes >= 1 && minutes <= 120) {
        _ecCooldownMinutes = minutes;
    }
}

void AutoDosing::setPHTolerance(float tolerance) {
    if (tolerance >= 0.05f && tolerance <= 1.0f) {
        _phTolerance = tolerance;
    }
}

void AutoDosing::setECTolerance(float tolerance) {
    if (tolerance >= 10.0f && tolerance <= 500.0f) {
        _ecTolerance = tolerance;
    }
}

void AutoDosing::setPHEnabled(bool enabled) {
    _phEnabled = enabled;
}

void AutoDosing::setECEnabled(bool enabled) {
    _ecEnabled = enabled;
}

void AutoDosing::setNightMode(bool enabled, uint8_t startHour, uint8_t endHour) {
    _nightModeEnabled = enabled;
    if (startHour < 24) _nightStartHour = startHour;
    if (endHour < 24) _nightEndHour = endHour;
}

void AutoDosing::setTargetPH(float target) {
    if (target >= 4.0f && target <= 8.0f) {
        _targetPH = target;
    }
}

void AutoDosing::setTargetEC(float target) {
    if (target >= 100.0f && target <= 5000.0f) {
        _targetEC = target;
    }
}

// ===== PERSISTENCE =====

void AutoDosing::saveSettings() {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false)) {
        prefs.putBool("enabled", _enabled);
        prefs.putUShort("checkInt", _checkIntervalMinutes);
        prefs.putFloat("maxDose", _maxDosePerCycle);
        prefs.putUShort("phCool", _phCooldownMinutes);
        prefs.putUShort("ecCool", _ecCooldownMinutes);
        prefs.putFloat("phTol", _phTolerance);
        prefs.putFloat("ecTol", _ecTolerance);
        prefs.putBool("phEn", _phEnabled);
        prefs.putBool("ecEn", _ecEnabled);
        prefs.putBool("nightEn", _nightModeEnabled);
        prefs.putUChar("nightStart", _nightStartHour);
        prefs.putUChar("nightEnd", _nightEndHour);
        prefs.putFloat("targetPH", _targetPH);
        prefs.putFloat("targetEC", _targetEC);
        prefs.end();
        
        log("SUCCESS", "Settings saved to NVS");
        Serial.println("[AutoDosing] ✅ Settings saved");
    } else {
        log("ERROR", "Failed to save settings");
    }
}

void AutoDosing::loadSettings() {
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, true)) {
        _enabled = prefs.getBool("enabled", false);
        _checkIntervalMinutes = prefs.getUShort("checkInt", 5);
        _maxDosePerCycle = prefs.getFloat("maxDose", 2.0f);
        _phCooldownMinutes = prefs.getUShort("phCool", 15);
        _ecCooldownMinutes = prefs.getUShort("ecCool", 30);
        _phTolerance = prefs.getFloat("phTol", 0.2f);
        _ecTolerance = prefs.getFloat("ecTol", 100.0f);
        _phEnabled = prefs.getBool("phEn", true);
        _ecEnabled = prefs.getBool("ecEn", true);
        _nightModeEnabled = prefs.getBool("nightEn", true);
        _nightStartHour = prefs.getUChar("nightStart", 22);
        _nightEndHour = prefs.getUChar("nightEnd", 6);
        _targetPH = prefs.getFloat("targetPH", 6.0f);
        _targetEC = prefs.getFloat("targetEC", 1200.0f);
        prefs.end();
        
        Serial.println("[AutoDosing] Settings loaded from NVS");
    } else {
        Serial.println("[AutoDosing] No saved settings, using defaults");
    }
}

// ===== LOGGING =====

void AutoDosing::log(const char* level, const char* message) {
    if (_logCallback) {
        _logCallback(level, message);
    }
    
    // Also log to Serial
    Serial.printf("[AutoDosing][%s] %s\n", level, message);
}