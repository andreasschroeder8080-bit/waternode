#include "PumpController.h"

PumpController::PumpController() : safetyTimeout(300000) {
    // Initialize relay pins array
    relayPins[0] = RELAY_PH_DOWN_PIN;
    relayPins[1] = RELAY_PH_UP_PIN;
    relayPins[2] = RELAY_MICRO_PIN;
    relayPins[3] = RELAY_GROW_PIN;
    relayPins[4] = RELAY_BLOOM_PIN;
    relayPins[5] = RELAY_CALMAG_PIN;
    relayPins[6] = RELAY_ADDITIVE_PIN;
    relayPins[7] = RELAY_REFILL_PIN;
    
    // Initialize pump configs
    for (uint8_t i = 0; i < NUM_PUMPS; i++) {
        pumpConfigs[i].pin = relayPins[i];
        pumpConfigs[i].flowRate = 100.0f;  // Default 100 ml/min
        pumpConfigs[i].totalDosed = 0.0f;
        pumpConfigs[i].inverted = true;    // Active LOW relays
        pumpConfigs[i].isCalibrated = false;
        pumpConfigs[i].state = PumpState::IDLE;
        
        dosing[i].active = false;
        dosing[i].targetML = 0.0f;
        dosing[i].dosedML = 0.0f;
        dosing[i].startTime = 0;
        dosing[i].duration = 0;
        
        pumpRuntimes[i] = 0;
    }
}

bool PumpController::begin() {
    // Configure all relay pins as outputs
    for (uint8_t i = 0; i < NUM_PUMPS; i++) {
        pinMode(pumpConfigs[i].pin, OUTPUT);
        digitalWrite(pumpConfigs[i].pin, RELAY_OFF);  // Start with all pumps OFF
    }
    
    if (WN_DEBUG_PUMPS) {
        Serial.println("[PUMP] Controller initialized");
        Serial.printf("[PUMP] %d pumps configured\n", NUM_PUMPS);
    }
    
    return true;
}

void PumpController::update() {
    uint32_t now = millis();
    
    for (uint8_t i = 0; i < NUM_PUMPS; i++) {
        if (dosing[i].active) {
            updateDosing(i);
        }
        
        // Safety timeout check
        if (pumpConfigs[i].state == PumpState::RUNNING || 
            pumpConfigs[i].state == PumpState::DOSING) {
            
            uint32_t runtime = now - dosing[i].startTime;
            if (runtime > safetyTimeout) {
                if (WN_DEBUG_PUMPS) {
                    Serial.printf("[PUMP] Safety timeout on pump %d\n", i);
                }
                stopPump(i);
                pumpConfigs[i].state = PumpState::ERROR;
            }
        }
    }
}

void PumpController::updateDosing(uint8_t pumpIndex) {
    if (!dosing[pumpIndex].active) return;
    
    uint32_t now = millis();
    uint32_t elapsed = now - dosing[pumpIndex].startTime;
    
    // Calculate how much has been dosed
    float mlDosed = (elapsed / 60000.0f) * pumpConfigs[pumpIndex].flowRate;
    dosing[pumpIndex].dosedML = mlDosed;
    
    // Check if target reached
    if (mlDosed >= dosing[pumpIndex].targetML) {
        stopDosing(pumpIndex);
        
        if (WN_DEBUG_PUMPS) {
            Serial.printf("[PUMP] Dosing complete on pump %d: %.2f ml\n", 
                         pumpIndex, mlDosed);
        }
    }
}

// ============= Basic Pump Control =============

void PumpController::startPump(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return;
    
    digitalWrite(pumpConfigs[pumpIndex].pin, RELAY_ON);
    pumpConfigs[pumpIndex].state = PumpState::RUNNING;
    
    if (WN_DEBUG_PUMPS) {
        Serial.printf("[PUMP] Started pump %d\n", pumpIndex);
    }
}

void PumpController::stopPump(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return;
    
    digitalWrite(pumpConfigs[pumpIndex].pin, RELAY_OFF);
    pumpConfigs[pumpIndex].state = PumpState::IDLE;
    
    if (dosing[pumpIndex].active) {
        dosing[pumpIndex].active = false;
    }
    
    if (WN_DEBUG_PUMPS) {
        Serial.printf("[PUMP] Stopped pump %d\n", pumpIndex);
    }
}

void PumpController::stopAllPumps() {
    for (uint8_t i = 0; i < NUM_PUMPS; i++) {
        stopPump(i);
    }
    
    if (WN_DEBUG_PUMPS) {
        Serial.println("[PUMP] All pumps stopped");
    }
}

bool PumpController::isPumpRunning(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return false;
    return pumpConfigs[pumpIndex].state != PumpState::IDLE;
}

// ============= Dosing Control =============

bool PumpController::startDosing(uint8_t pumpIndex, float ml) {
    if (pumpIndex >= NUM_PUMPS) return false;
    if (ml <= 0) return false;
    
    float flowRate = pumpConfigs[pumpIndex].flowRate;
    if (flowRate <= 0) {
        if (WN_DEBUG_PUMPS) {
            Serial.printf("[PUMP] Error: Pump %d not calibrated (flowRate=0)\n", pumpIndex);
        }
        return false;
    }
    
    // Calculate duration
    uint32_t durationMs = (uint32_t)((ml / flowRate) * 60000.0f);
    
    // Setup dosing tracker
    dosing[pumpIndex].active = true;
    dosing[pumpIndex].targetML = ml;
    dosing[pumpIndex].dosedML = 0.0f;
    dosing[pumpIndex].startTime = millis();
    dosing[pumpIndex].duration = durationMs;
    
    // Start the pump
    pumpConfigs[pumpIndex].state = PumpState::DOSING;
    digitalWrite(pumpConfigs[pumpIndex].pin, RELAY_ON);
    
    if (WN_DEBUG_PUMPS) {
        Serial.printf("[PUMP] Started dosing on pump %d: %.2f ml (%.1fs @ %.1f ml/min)\n",
                     pumpIndex, ml, durationMs/1000.0f, flowRate);
    }
    
    return true;
}

void PumpController::stopDosing(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return;
    
    // Update total dosed
    if (dosing[pumpIndex].active) {
        pumpConfigs[pumpIndex].totalDosed += dosing[pumpIndex].dosedML;
    }
    
    // Stop pump
    stopPump(pumpIndex);
}

bool PumpController::isDosing(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return false;
    return dosing[pumpIndex].active;
}

float PumpController::getRemainingDoseML(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return 0.0f;
    if (!dosing[pumpIndex].active) return 0.0f;
    
    float remaining = dosing[pumpIndex].targetML - dosing[pumpIndex].dosedML;
    return remaining > 0 ? remaining : 0.0f;
}

// ============= Configuration =============

void PumpController::setFlowRate(uint8_t pumpIndex, float mlPerMin) {
    if (pumpIndex >= NUM_PUMPS) return;
    
    pumpConfigs[pumpIndex].flowRate = mlPerMin;
    pumpConfigs[pumpIndex].isCalibrated = true;
    
    if (WN_DEBUG_PUMPS) {
        Serial.printf("[PUMP] Pump %d flow rate set: %.2f ml/min\n", pumpIndex, mlPerMin);
    }
}

float PumpController::getFlowRate(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return 0.0f;
    return pumpConfigs[pumpIndex].flowRate;
}

// ============= Status =============

PumpState PumpController::getPumpState(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return PumpState::ERROR;
    return pumpConfigs[pumpIndex].state;
}

float PumpController::getTotalDosed(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return 0.0f;
    return pumpConfigs[pumpIndex].totalDosed;
}

void PumpController::resetTotalDosed(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return;
    pumpConfigs[pumpIndex].totalDosed = 0.0f;
}

// ============= Safety =============

void PumpController::setSafetyTimeout(uint32_t timeoutMs) {
    safetyTimeout = timeoutMs;
}

bool PumpController::checkSafety(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return false;
    
    // Check if pump has been running too long
    if (pumpConfigs[pumpIndex].state != PumpState::IDLE) {
        uint32_t runtime = millis() - dosing[pumpIndex].startTime;
        if (runtime > safetyTimeout) {
            return false;
        }
    }
    
    return true;
}

// ============= Statistics =============

uint32_t PumpController::getPumpRuntime(uint8_t pumpIndex) {
    if (pumpIndex >= NUM_PUMPS) return 0;
    return pumpRuntimes[pumpIndex];
}
