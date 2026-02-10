/**
 * AutoFillController.cpp
 * Implementation of automatic water refill system
 */

#include "AutoFillController.h"
#include "../Config/Config.h"
#include "../Config/Pins.h"
#include "../Sensors/FloatSensors.h"  // ✅ CRITICAL: Include for FloatState

void AutoFillController::begin() {
    state = AUTOFILL_IDLE;
    lastFloatState = FLOAT_EMPTY;
    waterAddedThisFill = 0.0f;
    totalRefills = 0;
    totalWaterAdded = 0.0f;
    lastError[0] = '\0';

#ifdef WN_DEBUG_AUTOFILL
    Serial.println("[AutoFill] Initialized");
    Serial.printf("  Mode: %s\n", autoFillMode == AUTOFILL_AUTO ? "AUTO" : "DISABLED");
    Serial.printf("  Target: Float %d (100%%)\n", targetLevel);
    Serial.printf("  Min runtime: %lu seconds\n", minimumRuntime / 1000);
    Serial.printf("  Max runtime: %lu seconds\n", maximumRuntime / 1000);
#endif
}

void AutoFillController::attachFloatSensors(FloatSensors* floatPtr) {
    floatSensors = floatPtr;
}

void AutoFillController::attachPumpController(PumpController* pumpPtr) {
    pumps = pumpPtr;
}

void AutoFillController::attachReservoir(ReservoirManager* reservoirPtr) {
    reservoir = reservoirPtr;
}

bool AutoFillController::update() {
    // Safety checks
    if (floatSensors == nullptr || pumps == nullptr) {
        if (state != AUTOFILL_ERROR) {
            setError("Components not attached");
            transitionToState(AUTOFILL_ERROR);
        }
        return false;
    }

    // Get current float state
    FloatState currentFloat = floatSensors->getLevel();

    // State machine
    switch (state) {
        case AUTOFILL_IDLE:
            // Check if we need to start refilling
            if (autoFillMode == AUTOFILL_AUTO && shouldStartRefill()) {
                startRefill();
            }
            break;

        case AUTOFILL_RUNNING:
            // Check minimum runtime reached
            if (getCurrentRuntime() >= minimumRuntime) {
                transitionToState(AUTOFILL_MIN_TIME);
#ifdef WN_DEBUG_AUTOFILL
                Serial.println("[AutoFill] Minimum runtime reached");
#endif
            }
            
            // Safety: Check maximum runtime
            if (getCurrentRuntime() >= maximumRuntime) {
                setError("Maximum runtime exceeded");
                stopRefill();
                transitionToState(AUTOFILL_ERROR);
            }
            break;

        case AUTOFILL_MIN_TIME:
            // Minimum time is done, now check conditions
            
            // If target dosing time set, check if reached
            if (targetDosingTime > 0) {
                uint32_t totalTargetTime = minimumRuntime + targetDosingTime;
                if (getCurrentRuntime() >= totalTargetTime) {
#ifdef WN_DEBUG_AUTOFILL
                    Serial.println("[AutoFill] Target dosing time reached");
#endif
                    stopRefill();
                    break;
                }
            }
            
            // Check if target level reached
            if (shouldStopRefill()) {
#ifdef WN_DEBUG_AUTOFILL
                Serial.println("[AutoFill] Target level reached");
#endif
                stopRefill();
            }
            
            // Safety: Check maximum runtime
            if (getCurrentRuntime() >= maximumRuntime) {
                setError("Maximum runtime exceeded");
                stopRefill();
                transitionToState(AUTOFILL_ERROR);
            }
            break;

        case AUTOFILL_COMPLETED:
            // Clear completed state after a short delay
            if (millis() - fillStopTime > 5000) {  // 5 seconds
                transitionToState(AUTOFILL_IDLE);
            }
            break;

        case AUTOFILL_ERROR:
            // Stay in error until manually reset
            break;
    }

    // Update water tracking
    if (isRefilling()) {
        updateWaterAdded();
    }

    // Store last float state
    lastFloatState = currentFloat;

    return isRefilling();
}

// ===== MANUAL CONTROL =====

bool AutoFillController::startRefill() {
    if (state == AUTOFILL_RUNNING || state == AUTOFILL_MIN_TIME) {
#ifdef WN_DEBUG_AUTOFILL
        Serial.println("[AutoFill] Already refilling");
#endif
        return false;
    }

    if (pumps == nullptr) {
        setError("Pump controller not attached");
        return false;
    }

    // Start pump
    startPump();

    // Record start state
    fillStartTime = millis();
    waterAddedThisFill = 0.0f;
    if (reservoir != nullptr) {
        volumeAtStart = reservoir->getCurrentVolume();
    }

    transitionToState(AUTOFILL_RUNNING);

#ifdef WN_DEBUG_AUTOFILL
    Serial.println("[AutoFill] Refill started");
    Serial.printf("  Start volume: %.1fL\n", volumeAtStart);
    Serial.printf("  Min runtime: %lu seconds\n", minimumRuntime / 1000);
#endif

    return true;
}

bool AutoFillController::stopRefill() {
    if (!isRefilling()) {
        return false;
    }

    // Stop pump
    stopPump();

    // Record stop state
    fillStopTime = millis();
    uint32_t runtime = fillStopTime - fillStartTime;

    // Update statistics
    totalRefills++;
    totalWaterAdded += waterAddedThisFill;

    // Notify reservoir of water addition
    if (reservoir != nullptr && waterAddedThisFill > 0.0f) {
        // We'll need to read sensors AFTER stopping for accurate values
        // This is just a placeholder - actual implementation should pass real values
        reservoir->onWaterAdded(waterAddedThisFill, 0.0f, 0.0f);
    }

    transitionToState(AUTOFILL_COMPLETED);

#ifdef WN_DEBUG_AUTOFILL
    Serial.println("[AutoFill] Refill completed");
    Serial.printf("  Runtime: %lu seconds\n", runtime / 1000);
    Serial.printf("  Water added: %.2f L\n", waterAddedThisFill);
    Serial.printf("  Total refills: %lu\n", totalRefills);
#endif

    return true;
}

void AutoFillController::emergencyStop() {
    if (pumps != nullptr) {
        // Stop refill pump immediately
        pumps->stopPump(PUMP_REFILL);
    }
    
    transitionToState(AUTOFILL_IDLE);
    
#ifdef WN_DEBUG_AUTOFILL
    Serial.println("[AutoFill] EMERGENCY STOP");
#endif
}

// ===== PRIVATE METHODS =====

bool AutoFillController::shouldStartRefill() {
    if (floatSensors == nullptr) return false;

    FloatState currentFloat = floatSensors->getLevel();

    // Start refilling if below target level
    // Target is FLOAT_HIGH (100%), so start if not HIGH
    if (targetLevel == FLOAT_HIGH) {
        return (currentFloat < FLOAT_HIGH);
    }
    
    // For other target levels
    return (currentFloat < targetLevel);
}

bool AutoFillController::shouldStopRefill() {
    if (floatSensors == nullptr) return false;

    FloatState currentFloat = floatSensors->getLevel();

    // Stop when target level reached
    // For FLOAT_HIGH (100%), stop when HIGH is active
    return (currentFloat >= targetLevel);
}

void AutoFillController::startPump() {
    if (pumps == nullptr) return;

    // Start refill pump (Pump 7)
    pumps->startPump(PUMP_REFILL);

#ifdef WN_DEBUG_AUTOFILL
    Serial.println("[AutoFill] Refill pump ON");
#endif
}

void AutoFillController::stopPump() {
    if (pumps == nullptr) return;

    // Stop refill pump
    pumps->stopPump(PUMP_REFILL);

#ifdef WN_DEBUG_AUTOFILL
    Serial.println("[AutoFill] Refill pump OFF");
#endif
}

void AutoFillController::updateWaterAdded() {
    if (reservoir == nullptr) {
        // Estimate based on time and typical flow rate
        // Assume ~1 L/min for refill pump
        uint32_t runtime = getCurrentRuntime();
        waterAddedThisFill = (runtime / 1000.0f) / 60.0f; // Liters = seconds / 60
        return;
    }

    // Calculate from reservoir volume change
    float currentVolume = reservoir->getCurrentVolume();
    waterAddedThisFill = currentVolume - volumeAtStart;
    
    // Sanity check
    if (waterAddedThisFill < 0.0f) {
        waterAddedThisFill = 0.0f;
    }
}

void AutoFillController::setError(const char* error) {
    strncpy(lastError, error, sizeof(lastError) - 1);
    lastError[sizeof(lastError) - 1] = '\0';

#ifdef WN_DEBUG_AUTOFILL
    Serial.printf("[AutoFill] ERROR: %s\n", error);
#endif
}

void AutoFillController::transitionToState(AutoFillState newState) {
    if (state == newState) return;

#ifdef WN_DEBUG_AUTOFILL
    Serial.printf("[AutoFill] State: %s → %s\n", 
                  getStateString(), 
                  newState == AUTOFILL_IDLE ? "IDLE" :
                  newState == AUTOFILL_RUNNING ? "RUNNING" :
                  newState == AUTOFILL_MIN_TIME ? "MIN_TIME" :
                  newState == AUTOFILL_COMPLETED ? "COMPLETED" : "ERROR");
#endif

    state = newState;
}

void AutoFillController::printStatus() const {
    Serial.println("\n╔══════════════════════════════════════╗");
    Serial.println("║      AUTO-FILL STATUS               ║");
    Serial.println("╠══════════════════════════════════════╣");
    
    // Mode and state
    Serial.printf("║ Mode:       %-20s\n", 
                  autoFillMode == AUTOFILL_DISABLED ? "DISABLED" :
                  autoFillMode == AUTOFILL_AUTO ? "AUTO" : "SCHEDULED");
    Serial.printf("║ State:      %-20s\n", getStateString());
    
    // Target
    Serial.println("╠──────────────────────────────────────╣");
    Serial.printf("║ Target:     Float %d (100%%)           \n", targetLevel);
    
    if (floatSensors != nullptr) {
        FloatState current = floatSensors->getLevel();
        Serial.printf("║ Current:    Float %d", current);
        if (current >= targetLevel) {
            Serial.println(" ✓");
        } else {
            Serial.println(" (below target)");
        }
    }
    
    // Timing configuration
    Serial.println("╠──────────────────────────────────────╣");
    Serial.printf("║ Min time:   %lu seconds\n", minimumRuntime / 1000);
    if (targetDosingTime > 0) {
        Serial.printf("║ Target time: %lu seconds\n", targetDosingTime / 1000);
    }
    Serial.printf("║ Max time:   %lu seconds (safety)\n", maximumRuntime / 1000);
    
    // Current refill status
    if (isRefilling()) {
        Serial.println("╠──────────────────────────────────────╣");
        Serial.println("║ Currently Refilling:");
        Serial.printf("║   Runtime:  %lu seconds\n", getCurrentRuntime() / 1000);
        Serial.printf("║   Added:    %.2f L\n", waterAddedThisFill);
        
        if (state == AUTOFILL_RUNNING) {
            Serial.printf("║   Remaining: %lu s (to minimum)\n", 
                         getRemainingMinTime() / 1000);
        } else if (state == AUTOFILL_MIN_TIME) {
            Serial.println("║   Status:   Waiting for target/timeout");
        }
    }
    
    // Statistics
    Serial.println("╠──────────────────────────────────────╣");
    Serial.println("║ Statistics:");
    Serial.printf("║   Refills:  %lu times\n", totalRefills);
    Serial.printf("║   Total:    %.1f L added\n", totalWaterAdded);
    
    if (totalRefills > 0) {
        float avgPerRefill = totalWaterAdded / totalRefills;
        Serial.printf("║   Average:  %.1f L per refill\n", avgPerRefill);
    }
    
    // Error status
    if (state == AUTOFILL_ERROR) {
        Serial.println("╠──────────────────────────────────────╣");
        Serial.printf("║ ⚠️  ERROR: %s\n", lastError);
    }
    
    Serial.println("╚══════════════════════════════════════╝\n");
}

// Add this to Config.h if not present:
// #ifndef WN_DEBUG_AUTOFILL
// #define WN_DEBUG_AUTOFILL true
// #endif