#include "ReservoirManager.h"
#include "../Sensors/FloatSensors.h"

ReservoirManager::ReservoirManager() {
    data.currentVolume = 40.0f;
    data.maxVolume = 60.0f;
    data.consumptionRate = 0.0f;
    data.lastRefillVolume = 0.0f;
    data.lastRefillTime = 0;
    data.currentLevel = FloatState::FLOAT_MEDIUM;
    
    lastFloatState = FloatState::FLOAT_EMPTY;
    lastVolume = 40.0f;
    lastConsumptionCheck = 0;
    dailyConsumption = 0.0f;
    lastDilutionVolume = 0.0f;
    lastDilutionTime = 0;
    totalWaterAdded = 0.0f;
    totalWaterRemoved = 0.0f;
    refillCount = 0;
    floatSensors = nullptr;  // Initialize float sensors pointer
}

bool ReservoirManager::begin() {
    lastConsumptionCheck = millis();
    
    if (WN_DEBUG_RESERVOIR) {
        Serial.println("[RES] Reservoir Manager initialized");
        Serial.printf("[RES] Max volume: %.1fL, Current: %.1fL\n", 
                     data.maxVolume, data.currentVolume);
    }
    
    return true;
}

void ReservoirManager::update(FloatState currentFloatState) {
    // Update level from float sensors
    if (currentFloatState != lastFloatState) {
        data.currentLevel = currentFloatState;
        updateVolumeFromFloats(currentFloatState);
        lastFloatState = currentFloatState;
        
        if (WN_DEBUG_RESERVOIR) {
            const char* levelStr = 
                currentFloatState == FloatState::FLOAT_HIGH ? "HIGH" :
                currentFloatState == FloatState::FLOAT_MEDIUM ? "MED" :
                currentFloatState == FloatState::FLOAT_LOW ? "LOW" : "EMPTY";
                
            Serial.printf("[RES] Level changed to %s (%.1fL)\n", 
                         levelStr, data.currentVolume);
        }
    }
    
    // Update consumption rate every hour
    uint32_t now = millis();
    if (now - lastConsumptionCheck > 3600000) {  // 1 hour
        updateConsumptionRate();
        lastConsumptionCheck = now;
    }
}

// ============= Volume Management =============

void ReservoirManager::setMaxVolume(float liters) {
    data.maxVolume = liters;
    if (data.currentVolume > data.maxVolume) {
        data.currentVolume = data.maxVolume;
    }
}

float ReservoirManager::getMaxVolume() const {
    return data.maxVolume;
}

float ReservoirManager::getCurrentVolume() const {
    return data.currentVolume;
}

void ReservoirManager::setCurrentVolume(float liters) {
    data.currentVolume = constrain(liters, 0.0f, data.maxVolume);
}

// ============= Volume Updates =============

void ReservoirManager::addWater(float liters) {
    if (liters <= 0) return;
    
    data.currentVolume += liters;
    if (data.currentVolume > data.maxVolume) {
        data.currentVolume = data.maxVolume;
    }
    
    totalWaterAdded += liters;
    data.lastRefillVolume = liters;
    data.lastRefillTime = millis();
    refillCount++;
    
    if (WN_DEBUG_RESERVOIR) {
        Serial.printf("[RES] Added %.2fL, new volume: %.1fL\n", 
                     liters, data.currentVolume);
    }
}

void ReservoirManager::removeWater(float liters) {
    if (liters <= 0) return;
    
    data.currentVolume -= liters;
    if (data.currentVolume < 0) {
        data.currentVolume = 0;
    }
    
    totalWaterRemoved += liters;
    
    if (WN_DEBUG_RESERVOIR) {
        Serial.printf("[RES] Removed %.2fL, new volume: %.1fL\n", 
                     liters, data.currentVolume);
    }
}

void ReservoirManager::notifyDilution(float liters, float phChange, float ecChange) {
    // Update reservoir volume after dilution/dosing
    addWater(liters);
    
    lastDilutionVolume = liters;
    lastDilutionTime = millis();
    
    if (WN_DEBUG_RESERVOIR) {
        Serial.printf("[RES] Dilution: +%.2fL, pH change:%.2f, EC change:%.0f\n", 
                     liters, phChange, ecChange);
    }
}

// ============= Float Sensor Integration =============

void ReservoirManager::updateVolumeFromFloats(FloatState floatState) {
    float estimatedVolume = interpolateVolume(floatState);
    
    // Use float-based estimate, but don't override if we have better tracking
    if (abs(estimatedVolume - data.currentVolume) > 5.0f) {
        data.currentVolume = estimatedVolume;
    }
}

float ReservoirManager::interpolateVolume(FloatState floatState) const {
    // Estimate volume based on float level
    // Assumes: EMPTY=0%, LOW=50%, MEDIUM=80%, HIGH=100%
    
    switch (floatState) {
        case FloatState::FLOAT_EMPTY:
            return 0.0f;
        
        case FloatState::FLOAT_LOW:
            return data.maxVolume * 0.5f;  // 50%
        
        case FloatState::FLOAT_MEDIUM:
            return data.maxVolume * 0.8f;  // 80%
        
        case FloatState::FLOAT_HIGH:
            return data.maxVolume * 1.0f;  // 100%
        
        default:
            return data.maxVolume * 0.5f;
    }
}

FloatState ReservoirManager::getCurrentLevel() const {
    return data.currentLevel;
}

// ============= Refill Tracking =============

float ReservoirManager::getLastRefillVolume() const {
    return data.lastRefillVolume;
}

uint32_t ReservoirManager::getLastRefillTime() const {
    return data.lastRefillTime;
}

uint32_t ReservoirManager::getTimeSinceRefill() const {
    if (data.lastRefillTime == 0) return 0;
    return (millis() - data.lastRefillTime) / 1000;  // seconds
}

// ============= Consumption Tracking =============

float ReservoirManager::getConsumptionRate() const {
    return data.consumptionRate;
}

float ReservoirManager::getLastDilution() const {
    return lastDilutionVolume;
}

void ReservoirManager::calculateConsumption() {
    updateConsumptionRate();
}

void ReservoirManager::updateConsumptionRate() {
    uint32_t now = millis();
    uint32_t elapsed = now - lastConsumptionCheck;
    
    if (elapsed == 0) return;
    
    float volumeChange = lastVolume - data.currentVolume;
    if (volumeChange > 0) {
        // Convert to L/day
        float hoursElapsed = elapsed / 3600000.0f;
        float litersPerHour = volumeChange / hoursElapsed;
        data.consumptionRate = litersPerHour * 24.0f;  // L/day
        
        if (WN_DEBUG_RESERVOIR) {
            Serial.printf("[RES] Consumption rate: %.2f L/day\n", data.consumptionRate);
        }
    }
    
    lastVolume = data.currentVolume;
}

// ============= Statistics =============

float ReservoirManager::getTotalWaterAdded() const {
    return totalWaterAdded;
}

float ReservoirManager::getTotalWaterRemoved() const {
    return totalWaterRemoved;
}

uint32_t ReservoirManager::getRefillCount() const {
    return refillCount;
}

// ============= Alarms =============

bool ReservoirManager::isLow() const {
    return data.currentLevel <= FloatState::FLOAT_LOW;
}

bool ReservoirManager::isEmpty() const {
    return data.currentLevel == FloatState::FLOAT_EMPTY;
}

bool ReservoirManager::isFull() const {
    return data.currentLevel == FloatState::FLOAT_HIGH;
}

// ============= Status =============

void ReservoirManager::printStatus() const {
    Serial.println("\n=== RESERVOIR STATUS ===");
    Serial.printf("Current Volume: %.1f / %.1f L (%.0f%%)\n", 
                 data.currentVolume, data.maxVolume, 
                 (data.currentVolume / data.maxVolume) * 100.0f);
    
    const char* levelStr = 
        data.currentLevel == FloatState::FLOAT_HIGH ? "HIGH (100%)" :
        data.currentLevel == FloatState::FLOAT_MEDIUM ? "MEDIUM (80%)" :
        data.currentLevel == FloatState::FLOAT_LOW ? "LOW (50%)" : "EMPTY (0%)";
    Serial.printf("Float Level: %s\n", levelStr);
    
    Serial.printf("Consumption Rate: %.2f L/day\n", data.consumptionRate);
    
    if (data.lastRefillTime > 0) {
        Serial.printf("Last Refill: %.1fL (%lus ago)\n", 
                     data.lastRefillVolume, getTimeSinceRefill());
    }
    
    Serial.printf("Total Added: %.1fL, Removed: %.1fL\n", 
                 totalWaterAdded, totalWaterRemoved);
    Serial.printf("Refill Count: %lu\n", refillCount);
    
    // Warnings
    if (isEmpty()) {
        Serial.println("⚠️ WARNING: Reservoir is EMPTY!");
    } else if (isLow()) {
        Serial.println("⚠️ WARNING: Reservoir is LOW!");
    }
    
    Serial.println("========================\n");
}

ReservoirData ReservoirManager::getData() const {
    return data;
}

// ============= Float Sensor Attachment =============

void ReservoirManager::attachFloatSensors(FloatSensors* sensors) {
    floatSensors = sensors;
    
    if (WN_DEBUG_RESERVOIR) {
        Serial.println("[RES] Float sensors attached");
    }
    
    // Initialize with current float state if sensors are available
    if (floatSensors != nullptr) {
        FloatState currentState = floatSensors->getLevel();
        data.currentLevel = currentState;
        updateVolumeFromFloats(currentState);
        lastFloatState = currentState;
        
        if (WN_DEBUG_RESERVOIR) {
            const char* levelStr = 
                currentState == FloatState::FLOAT_HIGH ? "HIGH" :
                currentState == FloatState::FLOAT_MEDIUM ? "MED" :
                currentState == FloatState::FLOAT_LOW ? "LOW" : "EMPTY";
            Serial.printf("[RES] Initial level: %s (%.1fL)\n", levelStr, data.currentVolume);
        }
    }
}