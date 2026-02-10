#ifndef PUMP_CONTROLLER_H
#define PUMP_CONTROLLER_H

#include <Arduino.h>
#include "../Config/Types.h"
#include "../Config/Pins.h"

class PumpController {
public:
    PumpController();
    
    // Initialization
    bool begin();
    void update();
    
    // Basic pump control
    void startPump(uint8_t pumpIndex);
    void stopPump(uint8_t pumpIndex);
    void stopAllPumps();
    void stopAll() { stopAllPumps(); }  // Alias for compatibility
    bool isPumpRunning(uint8_t pumpIndex);
    bool isRunning(uint8_t pumpIndex) { return isPumpRunning(pumpIndex); }  // Alias
    
    // Dosing control
    bool startDosing(uint8_t pumpIndex, float ml);
    void stopDosing(uint8_t pumpIndex);
    bool isDosing(uint8_t pumpIndex);
    float getRemainingDoseML(uint8_t pumpIndex);
    
    // Configuration
    void setFlowRate(uint8_t pumpIndex, float mlPerMin);
    float getFlowRate(uint8_t pumpIndex);
    
    // Status
    PumpState getPumpState(uint8_t pumpIndex);
    float getTotalDosed(uint8_t pumpIndex);
    void resetTotalDosed(uint8_t pumpIndex);
    
    // Safety
    void setSafetyTimeout(uint32_t timeoutMs);
    bool checkSafety(uint8_t pumpIndex);
    
    // Statistics
    uint32_t getPumpRuntime(uint8_t pumpIndex);
    
private:
    PumpConfig pumpConfigs[NUM_PUMPS];
    uint8_t relayPins[NUM_PUMPS];
    
    // Dosing tracking
    struct DosingTracker {
        bool active;
        float targetML;
        float dosedML;
        uint32_t startTime;
        uint32_t duration;
    };
    DosingTracker dosing[NUM_PUMPS];
    
    uint32_t safetyTimeout;
    uint32_t pumpRuntimes[NUM_PUMPS];
    
    void updateDosing(uint8_t pumpIndex);
};

#endif // PUMP_CONTROLLER_H
