#include "StorageManager.h"

StorageManager::StorageManager() : initialized(false) {
}

bool StorageManager::begin() {
    // Try to open preferences namespace
    // On first boot, NVS might not exist yet - that's normal!
    if (!preferences.begin("waternode", false)) {
        Serial.println("[STORAGE] NVS namespace not found - creating...");
        
        // Wait a moment and try again
        delay(100);
        if (!preferences.begin("waternode", false)) {
            Serial.println("[STORAGE] WARNING: NVS init failed!");
            Serial.println("[STORAGE] Continuing anyway - will retry on next boot");
            initialized = false;
            return false;
        }
        Serial.println("[STORAGE] NVS namespace created successfully");
    }
    
    initialized = true;
    Serial.println("[STORAGE] Initialized successfully");
    return true;
}

void StorageManager::reset() {
    if (!initialized) return;
    
    preferences.clear();
    Serial.println("[STORAGE] All settings cleared!");
}

// ============= Device Settings =============

void StorageManager::setDeviceName(const char* name) {
    if (!initialized) return;
    preferences.putString("deviceName", name);
}

String StorageManager::getDeviceName() {
    if (!initialized) return "WaterNode";
    return preferences.getString("deviceName", "WaterNode");
}

// ============= Sensor Calibration =============

void StorageManager::setPHCalibration(float lowPoint, float lowValue, float highPoint, float highValue) {
    if (!initialized) return;
    
    preferences.putFloat("ph_lowPt", lowPoint);
    preferences.putFloat("ph_lowVal", lowValue);
    preferences.putFloat("ph_highPt", highPoint);
    preferences.putFloat("ph_highVal", highValue);
    preferences.putBool("ph_cal", true);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] pH calibration saved: L=%.2f@%.2fV, H=%.2f@%.2fV\n",
                     lowValue, lowPoint, highValue, highPoint);
    }
}

void StorageManager::getPHCalibration(float* lowPoint, float* lowValue, float* highPoint, float* highValue) {
    if (!initialized) {
        *lowPoint = 0.0f;
        *lowValue = 4.0f;
        *highPoint = 3.0f;
        *highValue = 7.0f;
        return;
    }
    
    *lowPoint = preferences.getFloat("ph_lowPt", 0.0f);
    *lowValue = preferences.getFloat("ph_lowVal", 4.0f);
    *highPoint = preferences.getFloat("ph_highPt", 3.0f);
    *highValue = preferences.getFloat("ph_highVal", 7.0f);
}

void StorageManager::resetPHCalibration() {
    if (!initialized) return;
    
    preferences.remove("ph_lowPt");
    preferences.remove("ph_lowVal");
    preferences.remove("ph_highPt");
    preferences.remove("ph_highVal");
    preferences.remove("ph_cal");
    
    Serial.println("[STORAGE] pH calibration reset to defaults");
}

void StorageManager::setECCalibration(float lowPoint, float lowValue, float highPoint, float highValue) {
    if (!initialized) return;
    
    preferences.putFloat("ec_lowPt", lowPoint);
    preferences.putFloat("ec_lowVal", lowValue);
    preferences.putFloat("ec_highPt", highPoint);
    preferences.putFloat("ec_highVal", highValue);
    preferences.putBool("ec_cal", true);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] EC calibration saved: L=%.0f@%.2fV, H=%.0f@%.2fV\n",
                     lowValue, lowPoint, highValue, highPoint);
    }
}

void StorageManager::getECCalibration(float* lowPoint, float* lowValue, float* highPoint, float* highValue) {
    if (!initialized) {
        *lowPoint = 0.0f;
        *lowValue = 0.0f;
        *highPoint = 2.5f;
        *highValue = 1500.0f;
        return;
    }
    
    *lowPoint = preferences.getFloat("ec_lowPt", 0.0f);
    *lowValue = preferences.getFloat("ec_lowVal", 0.0f);
    *highPoint = preferences.getFloat("ec_highPt", 2.5f);
    *highValue = preferences.getFloat("ec_highVal", 1500.0f);
}

void StorageManager::resetECCalibration() {
    if (!initialized) return;
    
    preferences.remove("ec_lowPt");
    preferences.remove("ec_lowVal");
    preferences.remove("ec_highPt");
    preferences.remove("ec_highVal");
    preferences.remove("ec_cal");
    
    Serial.println("[STORAGE] EC calibration reset to defaults");
}

void StorageManager::setTempOffset(float offset) {
    if (!initialized) return;
    preferences.putFloat("tempOffset", offset);
}

float StorageManager::getTempOffset() {
    if (!initialized) return 0.0f;
    return preferences.getFloat("tempOffset", 0.0f);
}

// ============= Pump Calibration =============

void StorageManager::setPumpFlowRate(uint8_t pumpIndex, float mlPerMin) {
    if (!initialized || pumpIndex >= 8) return;
    
    char key[16];
    snprintf(key, sizeof(key), "pump%d_flow", pumpIndex);
    preferences.putFloat(key, mlPerMin);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Pump %d flow rate: %.2f ml/min\n", pumpIndex, mlPerMin);
    }
}

float StorageManager::getPumpFlowRate(uint8_t pumpIndex) {
    if (!initialized || pumpIndex >= 8) return 100.0f;
    
    char key[16];
    snprintf(key, sizeof(key), "pump%d_flow", pumpIndex);
    return preferences.getFloat(key, 100.0f);
}

// ============= Recipe Settings =============

void StorageManager::setRecipeBrand(RecipeBrand brand) {
    if (!initialized) return;
    preferences.putUChar("recipeBrand", static_cast<uint8_t>(brand));
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Recipe brand set: %d\n", static_cast<int>(brand));
    }
}

RecipeBrand StorageManager::getRecipeBrand() {
    if (!initialized) return RecipeBrand::BIOBIZZ;
    return static_cast<RecipeBrand>(preferences.getUChar("recipeBrand", 0));
}

void StorageManager::setRecipePhase(RecipePhase phase) {
    if (!initialized) return;
    preferences.putUChar("recipePhase", static_cast<uint8_t>(phase));
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Recipe phase set: %d\n", static_cast<int>(phase));
    }
}

RecipePhase StorageManager::getRecipePhase() {
    if (!initialized) return RecipePhase::SEEDLING;
    return static_cast<RecipePhase>(preferences.getUChar("recipePhase", 0));
}

void StorageManager::setRecipeStrength(RecipeStrength strength) {
    if (!initialized) return;
    preferences.putUChar("recipeStr", static_cast<uint8_t>(strength));
}

RecipeStrength StorageManager::getRecipeStrength() {
    if (!initialized) return RecipeStrength::NORMAL;
    return static_cast<RecipeStrength>(preferences.getUChar("recipeStr", 1));
}

// ============= Target Values =============

void StorageManager::setPHTarget(float target) {
    if (!initialized) return;
    preferences.putFloat("phTarget", target);
}

float StorageManager::getPHTarget() {
    if (!initialized) return 6.0f;
    return preferences.getFloat("phTarget", 6.0f);
}

void StorageManager::setECTarget(float target) {
    if (!initialized) return;
    preferences.putFloat("ecTarget", target);
}

float StorageManager::getECTarget() {
    if (!initialized) return 1200.0f;
    return preferences.getFloat("ecTarget", 1200.0f);
}

// ============= Reservoir =============

void StorageManager::setReservoirVolume(float volume) {
    if (!initialized) return;
    preferences.putFloat("resVolume", volume);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Reservoir volume: %.1fL\n", volume);
    }
}

float StorageManager::getReservoirVolume() {
    if (!initialized) return 40.0f;
    return preferences.getFloat("resVolume", 40.0f);
}

// ============= System Statistics =============

void StorageManager::setSystemStat(const char* key, uint32_t value) {
    if (!initialized || !key) return;
    preferences.putUInt(key, value);
}

uint32_t StorageManager::getSystemStat(const char* key) {
    if (!initialized || !key) return 0;
    return preferences.getUInt(key, 0);
}

void StorageManager::incrementTotalDoses() {
    if (!initialized) return;
    uint32_t doses = preferences.getUInt("totalDoses", 0);
    preferences.putUInt("totalDoses", doses + 1);
}

uint32_t StorageManager::getTotalDoses() {
    if (!initialized) return 0;
    return preferences.getUInt("totalDoses", 0);
}

void StorageManager::addVolumeDosed(float ml) {
    if (!initialized) return;
    float total = preferences.getFloat("totalVolume", 0.0f);
    preferences.putFloat("totalVolume", total + ml);
}

float StorageManager::getTotalVolumeDosed() {
    if (!initialized) return 0.0f;
    return preferences.getFloat("totalVolume", 0.0f);
}

// ============= PID Settings =============

void StorageManager::setPIDSettings(float kp, float ki, float kd) {
    if (!initialized) return;
    preferences.putFloat("pid_kp", kp);
    preferences.putFloat("pid_ki", ki);
    preferences.putFloat("pid_kd", kd);
}

void StorageManager::getPIDSettings(float* kp, float* ki, float* kd) {
    if (!initialized) {
        *kp = 1.0f;
        *ki = 0.1f;
        *kd = 0.05f;
        return;
    }
    
    *kp = preferences.getFloat("pid_kp", 1.0f);
    *ki = preferences.getFloat("pid_ki", 0.1f);
    *kd = preferences.getFloat("pid_kd", 0.05f);
}

// ============= Day of Grow =============

void StorageManager::setDayOfGrow(uint16_t day) {
    if (!initialized) return;
    preferences.putUShort("dayOfGrow", day);
}

uint16_t StorageManager::getDayOfGrow() {
    if (!initialized) return 1;
    return preferences.getUShort("dayOfGrow", 1);
}

// V5.0.23: Grow start timestamp for NTP-based day counting
void StorageManager::setGrowStartTimestamp(uint32_t timestamp) {
    if (!initialized) return;
    preferences.putULong("growStart", timestamp);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Grow start timestamp set: %u\n", timestamp);
    }
}

uint32_t StorageManager::getGrowStartTimestamp() {
    if (!initialized) return 0;
    return preferences.getULong("growStart", 0);
}

// ✅ V5.0.22: Auto-update day based on NTP time
bool StorageManager::updateDayFromNTP() {
    if (!initialized) return false;
    
    // Get current time
    time_t now = time(nullptr);
    
    // Check if NTP is synced (valid timestamp after 2023)
    if (now < 1700000000) {
        return false;  // NTP not synced yet
    }
    
    // Get grow start timestamp
    uint32_t startTs = getGrowStartTimestamp();
    if (startTs == 0) {
        return false;  // No grow started
    }
    
    // Calculate days since start
    uint32_t secondsSinceStart = now - startTs;
    uint16_t calculatedDay = (secondsSinceStart / 86400) + 1;  // Day 1 = first day
    
    // Get stored day
    uint16_t storedDay = getDayOfGrow();
    
    // Only update if different and valid
    if (calculatedDay != storedDay && calculatedDay > 0 && calculatedDay < 365) {
        setDayOfGrow(calculatedDay);
        
        if (WN_DEBUG_STORAGE) {
            Serial.printf("[STORAGE] 📅 Auto day update: %d → %d (from NTP)\n", storedDay, calculatedDay);
        }
        return true;
    }
    
    return false;
}

// ============= Grow Preset Settings (NEW for V5.0.20) =============

void StorageManager::setGrowPreset(const char* preset) {
    if (!initialized || !preset) return;
    preferences.putString("growPreset", preset);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Grow preset set: %s\n", preset);
    }
}

String StorageManager::getGrowPreset() {
    if (!initialized) return "auto_standard";
    return preferences.getString("growPreset", "auto_standard");
}

void StorageManager::setSeedlingDays(uint8_t days) {
    if (!initialized) return;
    preferences.putUChar("seedlingDays", days);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Seedling days set: %d\n", days);
    }
}

uint8_t StorageManager::getSeedlingDays() {
    if (!initialized) return 14;
    return preferences.getUChar("seedlingDays", 14);
}

void StorageManager::setVegiDays(uint8_t days) {
    if (!initialized) return;
    preferences.putUChar("vegiDays", days);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Vegi days set: %d\n", days);
    }
}

uint8_t StorageManager::getVegiDays() {
    if (!initialized) return 21;
    return preferences.getUChar("vegiDays", 21);
}

void StorageManager::setBloomDays(uint8_t days) {
    if (!initialized) return;
    preferences.putUChar("bloomDays", days);
    
    if (WN_DEBUG_STORAGE) {
        Serial.printf("[STORAGE] Bloom days set: %d\n", days);
    }
}

uint8_t StorageManager::getBloomDays() {
    if (!initialized) return 56;
    return preferences.getUChar("bloomDays", 56);
}

// ============= Usage Stats =============

StorageManager::UsageStats StorageManager::getUsageStats() {
    UsageStats stats;
    stats.totalDoses = getTotalDoses();
    stats.totalVolume = getTotalVolumeDosed();
    stats.uptime = millis() / 1000;
    return stats;
}

// ============= First Boot Detection =============

bool StorageManager::isFirstBoot() {
    // If not initialized, assume first boot and continue
    if (!initialized) {
        if (WN_DEBUG_STORAGE) {
            Serial.println("[STORAGE] Not initialized - assuming first boot");
        }
        return true;  // Return early - don't access preferences!
    }
    
    // Check if device name has been set (indicates first boot if not present)
    String deviceName = preferences.getString("deviceName", "");
    
    if (deviceName.length() == 0) {
        if (WN_DEBUG_STORAGE) {
            Serial.println("[STORAGE] First boot detected - no device name");
        }
        return true;  // First boot - no device name saved
    }
    
    // Additional check: see if pH target exists
    if (!preferences.isKey("phTarget")) {
        if (WN_DEBUG_STORAGE) {
            Serial.println("[STORAGE] First boot detected - no pH target");
        }
        return true;  // First boot - no pH target saved
    }
    
    return false;  // Not first boot - settings exist
}