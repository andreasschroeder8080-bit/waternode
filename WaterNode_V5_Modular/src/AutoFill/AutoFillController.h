/**
 * AutoFillController.h
 * Automatic Water Refill System for RDWC
 * 
 * Features:
 * - Float-based water level detection (50%, 80%, 100%)
 * - Automatic refill when below 100%
 * - Minimum runtime enforcement (default 1 minute)
 * - Configurable dosing time
 * - Safety timeout protection
 * - Integration with ReservoirManager
 */

#ifndef AUTOFILLCONTROLLER_H
#define AUTOFILLCONTROLLER_H

#include <Arduino.h>
#include "../Config/Types.h"
#include "../Sensors/FloatSensors.h"
#include "../Pumps/PumpController.h"
#include "../Reservoir/ReservoirManager.h"

// Auto-fill states
enum AutoFillState {
    AUTOFILL_IDLE,           // Not refilling
    AUTOFILL_RUNNING,        // Currently refilling
    AUTOFILL_MIN_TIME,       // In minimum runtime period
    AUTOFILL_COMPLETED,      // Just finished
    AUTOFILL_ERROR           // Error state (timeout, etc.)
};

// Auto-fill mode
enum AutoFillMode {
    AUTOFILL_DISABLED,       // Manual mode only
    AUTOFILL_AUTO,           // Automatic refill enabled
    AUTOFILL_SCHEDULED       // Scheduled refill only
};

class AutoFillController {
public:
    /**
     * Initialize auto-fill controller
     */
    void begin();

    /**
     * Attach required components
     */
    void attachFloatSensors(FloatSensors* floatPtr);
    void attachPumpController(PumpController* pumpPtr);
    void attachReservoir(ReservoirManager* reservoirPtr);

    /**
     * Update auto-fill system (call in loop)
     * @return true if currently refilling
     */
    bool update();

    // ===== CONFIGURATION =====

    /**
     * Set auto-fill mode
     * @param mode DISABLED, AUTO, or SCHEDULED
     */
    void setMode(AutoFillMode mode) {
        autoFillMode = mode;
    }

    /**
     * Get current mode
     */
    AutoFillMode getMode() const { return autoFillMode; }

    /**
     * Set minimum runtime for refill pump
     * @param milliseconds Minimum time pump must run (default 60000 = 1 min)
     */
    void setMinimumRuntime(uint32_t milliseconds) {
        minimumRuntime = constrain(milliseconds, 10000, 600000); // 10s - 10min
    }

    /**
     * Get minimum runtime
     */
    uint32_t getMinimumRuntime() const { return minimumRuntime; }

    /**
     * Set target dosing time (how long to run after minimum)
     * @param milliseconds Additional time after minimum (0 = stop at minimum)
     */
    void setTargetDosingTime(uint32_t milliseconds) {
        targetDosingTime = constrain(milliseconds, 0, 600000); // 0 - 10min
    }

    /**
     * Get target dosing time
     */
    uint32_t getTargetDosingTime() const { return targetDosingTime; }

    /**
     * Set maximum runtime (safety timeout)
     * @param milliseconds Maximum time pump can run (default 600000 = 10 min)
     */
    void setMaximumRuntime(uint32_t milliseconds) {
        maximumRuntime = constrain(milliseconds, 60000, 1800000); // 1min - 30min
    }

    /**
     * Get maximum runtime
     */
    uint32_t getMaximumRuntime() const { return maximumRuntime; }

    /**
     * Set float level that triggers refill (default: FLOAT_HIGH = 100%)
     * @param targetLevel Float level to maintain
     */
    void setTargetLevel(FloatState targetLevel) {
        this->targetLevel = targetLevel;
    }

    /**
     * Get target float level
     */
    FloatState getTargetLevel() const { return targetLevel; }

    // ===== STATUS & CONTROL =====

    /**
     * Get current auto-fill state
     */
    AutoFillState getState() const { return state; }

    /**
     * Get state as string
     */
    const char* getStateString() const {
        switch (state) {
            case AUTOFILL_IDLE: return "IDLE";
            case AUTOFILL_RUNNING: return "RUNNING";
            case AUTOFILL_MIN_TIME: return "MIN_TIME";
            case AUTOFILL_COMPLETED: return "COMPLETED";
            case AUTOFILL_ERROR: return "ERROR";
            default: return "UNKNOWN";
        }
    }

    /**
     * Check if currently refilling
     */
    bool isRefilling() const {
        return (state == AUTOFILL_RUNNING || state == AUTOFILL_MIN_TIME);
    }

    /**
     * Get current runtime in milliseconds
     */
    uint32_t getCurrentRuntime() const {
        if (!isRefilling()) return 0;
        return millis() - fillStartTime;
    }

    /**
     * Get remaining runtime to reach minimum
     */
    uint32_t getRemainingMinTime() const {
        if (state != AUTOFILL_MIN_TIME) return 0;
        uint32_t elapsed = millis() - fillStartTime;
        if (elapsed >= minimumRuntime) return 0;
        return minimumRuntime - elapsed;
    }

    /**
     * Get total water added in current refill
     */
    float getWaterAdded() const { return waterAddedThisFill; }

    /**
     * Get total refill count
     */
    uint32_t getRefillCount() const { return totalRefills; }

    /**
     * Get total water added (all refills)
     */
    float getTotalWaterAdded() const { return totalWaterAdded; }

    /**
     * Get last error message
     */
    const char* getLastError() const { return lastError; }

    // ===== MANUAL CONTROL =====

    /**
     * Manually start refill
     * @return true if started successfully
     */
    bool startRefill();

    /**
     * Manually stop refill
     * @return true if stopped successfully
     */
    bool stopRefill();

    /**
     * Emergency stop - immediate pump shutoff
     */
    void emergencyStop();

    /**
     * Reset error state
     */
    void resetError() {
        if (state == AUTOFILL_ERROR) {
            state = AUTOFILL_IDLE;
            lastError[0] = '\0';
        }
    }

    // ===== STATISTICS =====

    /**
     * Reset statistics (refill count, total water)
     */
    void resetStatistics() {
        totalRefills = 0;
        totalWaterAdded = 0.0f;
    }

    /**
     * Print status to Serial
     */
    void printStatus() const;

private:
    // Component pointers
    FloatSensors* floatSensors = nullptr;
    PumpController* pumps = nullptr;
    ReservoirManager* reservoir = nullptr;

    // Configuration
    AutoFillMode autoFillMode = AUTOFILL_AUTO;
    FloatState targetLevel = FLOAT_HIGH;     // Maintain 100% (Float 3)
    uint32_t minimumRuntime = 60000;         // 1 minute minimum
    uint32_t targetDosingTime = 0;           // Additional time (0 = stop at minimum)
    uint32_t maximumRuntime = 600000;        // 10 minute safety timeout

    // State tracking
    AutoFillState state = AUTOFILL_IDLE;
    FloatState lastFloatState = FLOAT_EMPTY;
    uint32_t fillStartTime = 0;
    uint32_t fillStopTime = 0;
    float waterAddedThisFill = 0.0f;
    float volumeAtStart = 0.0f;

    // Statistics
    uint32_t totalRefills = 0;
    float totalWaterAdded = 0.0f;

    // Error handling
    char lastError[64] = {0};

    // Private methods
    bool shouldStartRefill();
    bool shouldStopRefill();
    void startPump();
    void stopPump();
    void updateWaterAdded();
    void setError(const char* error);
    void transitionToState(AutoFillState newState);
};

#endif // AUTOFILLCONTROLLER_H
