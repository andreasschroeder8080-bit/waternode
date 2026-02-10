#ifndef STORAGE_MANAGER_H
#define STORAGE_MANAGER_H

#include <Arduino.h>
#include <Preferences.h>
#include "../Config/Types.h"
#include "../Config/Config.h"

class StorageManager {
public:
    StorageManager();
    
    // Initialization
    bool begin();
    void reset();
    bool isFirstBoot();  // Check if this is first boot (no settings saved)
    
    // Device settings
    void setDeviceName(const char* name);
    String getDeviceName();
    
    // Sensor calibration
    void setPHCalibration(float lowPoint, float lowValue, float highPoint, float highValue);
    void getPHCalibration(float* lowPoint, float* lowValue, float* highPoint, float* highValue);
    void resetPHCalibration();
    
    void setECCalibration(float lowPoint, float lowValue, float highPoint, float highValue);
    void getECCalibration(float* lowPoint, float* lowValue, float* highPoint, float* highValue);
    void resetECCalibration();
    
    void setTempOffset(float offset);
    float getTempOffset();
    
    // Pump calibration
    void setPumpFlowRate(uint8_t pumpIndex, float mlPerMin);
    float getPumpFlowRate(uint8_t pumpIndex);
    
    // Recipe settings
    void setRecipeBrand(RecipeBrand brand);
    RecipeBrand getRecipeBrand();
    
    void setRecipePhase(RecipePhase phase);
    RecipePhase getRecipePhase();
    
    void setRecipeStrength(RecipeStrength strength);
    RecipeStrength getRecipeStrength();
    
    // Target values
    void setPHTarget(float target);
    float getPHTarget();
    
    void setECTarget(float target);
    float getECTarget();
    
    // Reservoir
    void setReservoirVolume(float volume);
    float getReservoirVolume();
    
    // System statistics
    void setSystemStat(const char* key, uint32_t value);
    uint32_t getSystemStat(const char* key);
    
    void incrementTotalDoses();
    uint32_t getTotalDoses();
    
    void addVolumeDosed(float ml);
    float getTotalVolumeDosed();
    
    // PID settings
    void setPIDSettings(float kp, float ki, float kd);
    void getPIDSettings(float* kp, float* ki, float* kd);
    
    // Day of grow
    void setDayOfGrow(uint16_t day);
    uint16_t getDayOfGrow();
    
    // V5.0.23: Grow start timestamp (NTP-based day counting)
    void setGrowStartTimestamp(uint32_t timestamp);
    uint32_t getGrowStartTimestamp();
    bool updateDayFromNTP();  // ✅ V5.0.22: Auto-update day based on NTP time
    
    // Grow Preset Settings (NEW for V5.0.20)
    void setGrowPreset(const char* preset);
    String getGrowPreset();
    
    void setSeedlingDays(uint8_t days);
    uint8_t getSeedlingDays();
    
    void setVegiDays(uint8_t days);
    uint8_t getVegiDays();
    
    void setBloomDays(uint8_t days);
    uint8_t getBloomDays();
    
    // Usage stats (for compatibility)
    struct UsageStats {
        uint32_t totalDoses;
        float totalVolume;
        uint32_t uptime;
    };
    UsageStats getUsageStats();
    
private:
    Preferences preferences;
    bool initialized;
};

#endif // STORAGE_MANAGER_H