#ifndef RESERVOIR_MANAGER_H
#define RESERVOIR_MANAGER_H

#include <Arduino.h>
#include "../Config/Types.h"
#include "../Config/Config.h"
#include "../Sensors/FloatSensors.h"  // ✅ CRITICAL: Include for FloatState

class ReservoirManager {
public:
    ReservoirManager();
    
    // Initialization
    bool begin();
    void update(FloatState currentFloatState);
    
    // Float sensor integration
    void attachFloatSensors(FloatSensors* sensors);  // Attach float sensor reference
    
    // Volume management
    void setMaxVolume(float liters);
    float getMaxVolume() const;
    float getCurrentVolume() const;
    void setCurrentVolume(float liters);
    
    // Volume updates
    void addWater(float liters);
    void removeWater(float liters);
    void notifyDilution(float liters, float phChange, float ecChange);
    void onWaterAdded(float liters, float phChange, float ecChange) {  // Alias
        notifyDilution(liters, phChange, ecChange);
    }
    
    // Float sensor integration
    void updateVolumeFromFloats(FloatState floatState);
    FloatState getCurrentLevel() const;
    
    // Refill tracking
    float getLastRefillVolume() const;
    uint32_t getLastRefillTime() const;
    uint32_t getTimeSinceRefill() const;
    
    // Consumption tracking
    float getConsumptionRate() const;  // L/day
    float getLastDilution() const;
    void calculateConsumption();
    
    // Statistics
    float getTotalWaterAdded() const;
    float getTotalWaterRemoved() const;
    uint32_t getRefillCount() const;
    
    // Alarms
    bool isLow() const;
    bool isEmpty() const;
    bool isFull() const;
    
    // Status
    void printStatus() const;
    ReservoirData getData() const;
    
private:
    ReservoirData data;
    FloatState lastFloatState;
    FloatSensors* floatSensors;  // Pointer to float sensors (optional)
    
    // Consumption tracking
    float lastVolume;
    uint32_t lastConsumptionCheck;
    float dailyConsumption;
    
    // Dilution tracking
    float lastDilutionVolume;
    uint32_t lastDilutionTime;
    
    // Statistics
    float totalWaterAdded;
    float totalWaterRemoved;
    uint32_t refillCount;
    
    // Volume estimation from float levels
    float interpolateVolume(FloatState floatState) const;
    void updateConsumptionRate();
};

#endif // RESERVOIR_MANAGER_H