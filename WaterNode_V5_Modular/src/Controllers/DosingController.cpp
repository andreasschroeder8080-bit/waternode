#include "DosingController.h"

DosingController::DosingController(PumpController* controller) {
    pumpCtrl = controller;
    currentPhase.phTarget = 6.0;
    currentPhase.ecTarget = 1200.0;
    currentPhase.microRatio = 1.0;
    currentPhase.growRatio = 1.0;
    currentPhase.bloomRatio = 1.0;
    currentPhase.calMagRatio = 1.0;
}

void DosingController::setPhase(GrowthPhase phase, float phTarget, float ecTarget,
                                float micro, float grow, float bloom, float calMag) {
    currentPhase.phase = phase;
    currentPhase.phTarget = phTarget;
    currentPhase.ecTarget = ecTarget;
    currentPhase.microRatio = micro;
    currentPhase.growRatio = grow;
    currentPhase.bloomRatio = bloom;
    currentPhase.calMagRatio = calMag;
}

bool DosingController::doseNutrients(float currentEC, float targetEC) {
    if (currentEC >= targetEC) return false;
    
    float mlMicro = calculateMl(currentPhase.microRatio, targetEC);
    float mlGrow = calculateMl(currentPhase.growRatio, targetEC);
    float mlBloom = calculateMl(currentPhase.bloomRatio, targetEC);
    float mlCalMag = calculateMl(currentPhase.calMagRatio, targetEC);
    
    if (mlMicro > 0) pumpCtrl->startDosing(PUMP_MICRO, mlMicro);
    
    if (mlGrow > 0) pumpCtrl->startDosing(PUMP_GROW, mlGrow);
    
    if (mlBloom > 0) pumpCtrl->startDosing(PUMP_BLOOM, mlBloom);
    
    if (mlCalMag > 0) pumpCtrl->startDosing(PUMP_CALMAG, mlCalMag);
    
    return true;
}

bool DosingController::adjustPH(float currentPH, float targetPH) {
    float diff = currentPH - targetPH;
    
    if (abs(diff) < 0.1) return false;
    
    float ml = abs(diff) * 5.0;
    if (ml > MAX_DOSE_PER_OPERATION) ml = MAX_DOSE_PER_OPERATION;
    
    if (diff > 0) {
        // pH too high, add pH down
        return pumpCtrl->startDosing(PUMP_PH_DOWN, ml);
    } else {
        // pH too low, add pH up
        return pumpCtrl->startDosing(PUMP_PH_UP, ml);
    }
}

bool DosingController::topOff(float ml) {
    if (ml <= 0 || ml > MAX_DOSE_PER_OPERATION) {
        return false;
    }
    
    if (WN_DEBUG_PUMPS) {
        Serial.printf("[DosingController] Top-off: %.1f ml\n", ml);
    }
    
    return pumpCtrl->startDosing(PUMP_REFILL, ml);
}

float DosingController::calculateMl(float ratio, float targetEC) {
    if (ratio <= 0) return 0;
    
    // Simple calculation: 1ml per 100 EC per ratio unit
    float ml = (targetEC / 100.0) * ratio / 10.0;
    
    if (ml > MAX_DOSE_PER_OPERATION) ml = MAX_DOSE_PER_OPERATION;
    
    return ml;
}
