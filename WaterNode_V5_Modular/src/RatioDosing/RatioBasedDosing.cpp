#include "RatioBasedDosing.h"

// Constructor
RatioBasedDosing::RatioBasedDosing() 
    : reservoir(nullptr)
    , pumps(nullptr)
    , storage(nullptr)
    , currentBrand(RecipeBrand::BIOBIZZ)
    , currentPhase(RecipePhase::SEEDLING)
    , dosingStrength(NutrientRatios::DosingStrength::NORMAL)
    , dayOfGrow(1)
    , mixingDelay(60000)  // 60 seconds default
    , manualVolume(60.0)   // 60L default tank size
    , dosingState(DosingState::IDLE)
    , stateStartTime(0)
    , dosingStartTime(0)
    , totalDosesApplied(0)
    , lastDosingTime(0)
    , lastPhaseCheck(0) {
    
    // Initialize calculated doses
    calculatedDoses = {0, 0, 0, 0, 0, 0};
}

// Initialize with system components
void RatioBasedDosing::begin(ReservoirManager* res, 
                             PumpController* pmp,
                             StorageManager* stor) {
    reservoir = res;
    pumps = pmp;
    storage = stor;
    
    // Check if ReservoirManager is provided
    if (!reservoir) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] WARNING: No ReservoirManager provided!"));
        Serial.println(F("[RatioDosing] Using fallback manual volume mode."));
        Serial.print(F("[RatioDosing] Manual volume: "));
        Serial.print(manualVolume);
        Serial.println(F(" L (call setManualVolume() to change)"));
        #endif
    } else {
        #ifdef WN_DEBUG_DOSING
        Serial.print(F("[RatioDosing] ReservoirManager connected. Current volume: "));
        Serial.print(reservoir->getCurrentVolume(), 1);
        Serial.println(F(" L"));
        #endif
    }
    
    // Load settings from storage if available
    if (storage) {
        loadSettings();
    }
    
    // Validate pump configuration
    if (!validatePumps()) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] WARNING: Some pumps not calibrated!"));
        #endif
    }
    
    // Update initial phase based on day of grow
    updatePhase();
    
    #ifdef WN_DEBUG_DOSING
    Serial.println(F("[RatioDosing] Initialized successfully"));
    printStatus();
    #endif
}

// Main update function
void RatioBasedDosing::update() {
    // Check for automatic phase advancement (once per hour)
    if (millis() - lastPhaseCheck > 3600000) {  // 1 hour
        updatePhase();
        lastPhaseCheck = millis();
    }
    
    // Update dosing state machine
    if (dosingState != DosingState::IDLE) {
        updateStateMachine();
    }
}

// Set the nutrient brand
void RatioBasedDosing::setBrand(RecipeBrand brand) {
    currentBrand = brand;
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Brand set to: "));
    switch(brand) {
        case RecipeBrand::BIOBIZZ:
            Serial.println(F("BioBizz"));
            break;
        case RecipeBrand::ADVANCED_NUTRIENTS:
            Serial.println(F("Advanced Nutrients"));
            break;
        case RecipeBrand::CANNA:
            Serial.println(F("CANNA"));
            break;
        default:
            Serial.println(F("Unknown"));
    }
    #endif
    
    // Save to storage
    if (storage) {
        storage->setRecipeBrand(brand);
    }
}

// Set dosing strength
void RatioBasedDosing::setDosingStrength(NutrientRatios::DosingStrength strength) {
    dosingStrength = strength;
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Strength set to: "));
    switch(strength) {
        case NutrientRatios::DosingStrength::LIGHT:
            Serial.println(F("Light (75%)"));
            break;
        case NutrientRatios::DosingStrength::AGGRESSIVE:
            Serial.println(F("Aggressive (125%)"));
            break;
        default:
            Serial.println(F("Normal (100%)"));
    }
    #endif
}

// Set day of grow
void RatioBasedDosing::setDayOfGrow(uint16_t day) {
    dayOfGrow = day;
    updatePhase();
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Day of grow: "));
    Serial.println(day);
    #endif
}

// Manual phase override
void RatioBasedDosing::setPhase(RecipePhase phase) {
    currentPhase = phase;
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Phase manually set to: "));
    Serial.println(static_cast<int>(phase));
    #endif
    
    // Save to storage
    if (storage) {
        storage->setRecipePhase(phase);
    }
}

// Set mixing delay
void RatioBasedDosing::setMixingDelay(uint32_t delayMs) {
    mixingDelay = delayMs;
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Mixing delay set to: "));
    Serial.print(delayMs / 1000);
    Serial.println(F(" seconds"));
    #endif
}

// Set manual reservoir volume (when ReservoirManager not available)
void RatioBasedDosing::setManualVolume(float volumeLiters) {
    if (volumeLiters < 1.0 || volumeLiters > 1000.0) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Invalid volume! Range: 1-1000L"));
        #endif
        return;
    }
    
    manualVolume = volumeLiters;
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Manual volume set to: "));
    Serial.print(volumeLiters, 1);
    Serial.println(F(" L"));
    #endif
    
    // Save to storage if available
    if (storage) {
        storage->setReservoirVolume(volumeLiters);
    }
}

// Calculate doses needed
void RatioBasedDosing::calculateDoses(float currentEC, float currentPH) {
    // Get target EC for current phase/day
    float targetEC = getTargetEC();
    
    // Calculate EC deficit
    float ecDeficit = targetEC - currentEC;
    
    #ifdef WN_DEBUG_DOSING
    Serial.println(F("\n[RatioDosing] Calculating doses:"));
    Serial.print(F("  Current EC: ")); Serial.println(currentEC, 2);
    Serial.print(F("  Target EC: ")); Serial.println(targetEC, 2);
    Serial.print(F("  EC Deficit: ")); Serial.println(ecDeficit, 2);
    #endif
    
    // Only dose if we need to increase EC
    if (ecDeficit > 0.05) {  // 0.05 EC tolerance
        calculateNutrientDoses(currentEC, targetEC);
        
        #ifdef WN_DEBUG_DOSING
        printDoses();
        #endif
    } else {
        // Clear doses if EC is at target
        calculatedDoses = {0, 0, 0, 0, 0, 0};
        
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("  EC at target - no dosing needed"));
        #endif
    }
}

// Execute calculated doses
bool RatioBasedDosing::executeDosing() {
    // Check if doses are calculated
    if (calculatedDoses.totalML <= 0) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] No doses to execute"));
        #endif
        return false;
    }
    
    // Check if already dosing
    if (dosingState != DosingState::IDLE) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Already dosing - please wait"));
        #endif
        return false;
    }
    
    // Start dosing sequence
    dosingState = DosingState::DOSING_MICRO;
    dosingStartTime = millis();
    stateStartTime = millis();
    
    #ifdef WN_DEBUG_DOSING
    Serial.println(F("[RatioDosing] Starting dosing sequence"));
    Serial.print(F("  Total volume to dose: "));
    Serial.print(calculatedDoses.totalML);
    Serial.println(F(" ml"));
    #endif
    
    // Notify reservoir of impending dilution
    if (reservoir) {
        reservoir->notifyDilution(calculatedDoses.totalML / 1000.0f,
                                 calculatedDoses.estimatedECIncrease,
                                 0);  // pH change handled separately
    }
    
    return true;
}

// Cancel ongoing dosing
void RatioBasedDosing::cancelDosing() {
    if (dosingState != DosingState::IDLE) {
        // Stop any active pump
        pumps->stopAllPumps();
        
        dosingState = DosingState::IDLE;
        
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Dosing cancelled"));
        #endif
    }
}

// Get target EC for current phase/day
float RatioBasedDosing::getTargetEC() const {
    float baseTarget = NutrientRatios::getECTarget(currentPhase, dayOfGrow);
    return NutrientRatios::applyStrengthModifier(baseTarget, dosingStrength);
}

// Print current status
void RatioBasedDosing::printStatus() {
    Serial.println(F("\n========== Ratio Dosing Status =========="));
    
    Serial.print(F("Brand: "));
    switch(currentBrand) {
        case RecipeBrand::BIOBIZZ:
            Serial.println(F("BioBizz"));
            break;
        case RecipeBrand::ADVANCED_NUTRIENTS:
            Serial.println(F("Advanced Nutrients"));
            break;
        case RecipeBrand::CANNA:
            Serial.println(F("CANNA"));
            break;
        default:
            Serial.println(F("Unknown"));
    }
    
    Serial.print(F("Phase: "));
    switch(currentPhase) {
        case RecipePhase::SEEDLING:
            Serial.println(F("Seedling (Days 1-14)"));
            break;
        case RecipePhase::VEGETATIVE:
            Serial.println(F("Vegetative (Days 15-35)"));
            break;
        case RecipePhase::EARLY_BLOOM:
            Serial.println(F("Early Bloom (Days 36-49)"));
            break;
        case RecipePhase::MID_BLOOM:
            Serial.println(F("Mid Bloom (Days 50-63)"));
            break;
        case RecipePhase::LATE_BLOOM:
            Serial.println(F("Late Bloom (Days 64-77)"));
            break;
    }
    
    Serial.print(F("Day of Grow: ")); Serial.println(dayOfGrow);
    Serial.print(F("Target EC: ")); Serial.println(getTargetEC(), 2);
    
    Serial.print(F("Tank Volume: ")); 
    if (reservoir) {
        Serial.print(reservoir->getCurrentVolume(), 1);
        Serial.println(F(" L (from reservoir)"));
    } else {
        Serial.print(manualVolume, 1);
        Serial.println(F(" L (manual)"));
    }
    
    Serial.print(F("Dosing Strength: "));
    switch(dosingStrength) {
        case NutrientRatios::DosingStrength::LIGHT:
            Serial.println(F("Light (75%)"));
            break;
        case NutrientRatios::DosingStrength::AGGRESSIVE:
            Serial.println(F("Aggressive (125%)"));
            break;
        default:
            Serial.println(F("Normal (100%)"));
    }
    
    Serial.print(F("Dosing State: "));
    switch(dosingState) {
        case DosingState::IDLE:
            Serial.println(F("Idle"));
            break;
        case DosingState::DOSING_MICRO:
        case DosingState::DOSING_GROW:
        case DosingState::DOSING_BLOOM:
        case DosingState::DOSING_CALMAG:
            Serial.println(F("Dosing nutrients"));
            break;
        case DosingState::MIXING_AFTER_MICRO:
        case DosingState::MIXING_AFTER_GROW:
        case DosingState::MIXING_AFTER_BLOOM:
        case DosingState::MIXING_AFTER_CALMAG:
            Serial.println(F("Mixing delay"));
            break;
        case DosingState::COMPLETED:
            Serial.println(F("Completed"));
            break;
        case DosingState::ERROR:
            Serial.println(F("Error"));
            break;
    }
    
    Serial.print(F("Total Doses Applied: ")); Serial.println(totalDosesApplied);
    Serial.println(F("=========================================\n"));
}

// Print calculated doses
void RatioBasedDosing::printDoses() {
    Serial.println(F("\n---------- Calculated Doses ----------"));
    Serial.print(F("Micro: ")); 
    Serial.print(calculatedDoses.microML, 1); 
    Serial.println(F(" ml"));
    
    Serial.print(F("Grow: ")); 
    Serial.print(calculatedDoses.growML, 1); 
    Serial.println(F(" ml"));
    
    Serial.print(F("Bloom: ")); 
    Serial.print(calculatedDoses.bloomML, 1); 
    Serial.println(F(" ml"));
    
    Serial.print(F("CalMag: ")); 
    Serial.print(calculatedDoses.calmagML, 1); 
    Serial.println(F(" ml"));
    
    Serial.print(F("Total: ")); 
    Serial.print(calculatedDoses.totalML, 1); 
    Serial.println(F(" ml"));
    
    Serial.print(F("Estimated EC increase: ")); 
    Serial.println(calculatedDoses.estimatedECIncrease, 2);
    Serial.println(F("---------------------------------------\n"));
}

// ============= Private Methods =============

// Update phase based on day of grow
void RatioBasedDosing::updatePhase() {
    RecipePhase newPhase = NutrientRatios::getPhaseForDay(dayOfGrow);
    
    if (newPhase != currentPhase) {
        #ifdef WN_DEBUG_DOSING
        Serial.print(F("[RatioDosing] Phase auto-advanced from "));
        Serial.print(static_cast<int>(currentPhase));
        Serial.print(F(" to "));
        Serial.println(static_cast<int>(newPhase));
        #endif
        
        currentPhase = newPhase;
        
        // Save to storage
        if (storage) {
            storage->setRecipePhase(newPhase);
        }
    }
}

// Calculate individual nutrient doses
void RatioBasedDosing::calculateNutrientDoses(float currentEC, float targetEC) {
    // Get reservoir volume from ReservoirManager
    float volumeLiters;
    
    if (reservoir) {
        volumeLiters = reservoir->getCurrentVolume();
        #ifdef WN_DEBUG_DOSING
        Serial.print(F("[RatioDosing] Using reservoir volume: "));
        Serial.print(volumeLiters, 1);
        Serial.println(F(" L"));
        #endif
    } else {
        // Use manual volume as fallback if ReservoirManager not available
        volumeLiters = manualVolume;
        #ifdef WN_DEBUG_DOSING
        Serial.print(F("[RatioDosing] WARNING: No ReservoirManager! Using manual volume: "));
        Serial.print(volumeLiters, 1);
        Serial.println(F(" L"));
        #endif
    }
    
    // Get nutrient ratios for current brand and phase
    const NutrientRatios::NutrientRatio& ratios = 
        NutrientRatios::getRatio(currentBrand, currentPhase);
    
    // Calculate total ratio
    float totalRatio = ratios.micro + ratios.grow + ratios.bloom + ratios.calmag;
    
    // Avoid division by zero
    if (totalRatio <= 0) {
        calculatedDoses = {0, 0, 0, 0, 0, 0};
        return;
    }
    
    // EC deficit to make up
    float ecDeficit = targetEC - currentEC;
    
    // Calculate base ml/L needed for 1.0 EC increase
    // This varies by nutrient brand - adjust based on your nutrients
    float baseMLperEC = 4.0f;  // Default: 4ml/L for 1.0 EC increase
    
    // Adjust base rate for different brands
    switch(currentBrand) {
        case RecipeBrand::BIOBIZZ:
            baseMLperEC = 5.0f;  // Organic nutrients are less concentrated
            break;
        case RecipeBrand::ADVANCED_NUTRIENTS:
            baseMLperEC = 3.5f;  // pH Perfect series is more concentrated
            break;
        case RecipeBrand::CANNA:
            baseMLperEC = 4.0f;  // Standard concentration
            break;
    }
    
    // Calculate individual doses
    calculatedDoses.microML = NutrientRatios::calculateDoseML(
        ratios.micro, totalRatio, ecDeficit, volumeLiters, baseMLperEC);
    
    calculatedDoses.growML = NutrientRatios::calculateDoseML(
        ratios.grow, totalRatio, ecDeficit, volumeLiters, baseMLperEC);
    
    calculatedDoses.bloomML = NutrientRatios::calculateDoseML(
        ratios.bloom, totalRatio, ecDeficit, volumeLiters, baseMLperEC);
    
    calculatedDoses.calmagML = NutrientRatios::calculateDoseML(
        ratios.calmag, totalRatio, ecDeficit, volumeLiters, baseMLperEC);
    
    // Calculate total
    calculatedDoses.totalML = calculatedDoses.microML + 
                              calculatedDoses.growML + 
                              calculatedDoses.bloomML + 
                              calculatedDoses.calmagML;
    
    // Estimate EC increase
    calculatedDoses.estimatedECIncrease = 
        (calculatedDoses.microML * EC_PER_ML_MICRO +
         calculatedDoses.growML * EC_PER_ML_GROW +
         calculatedDoses.bloomML * EC_PER_ML_BLOOM +
         calculatedDoses.calmagML * EC_PER_ML_CALMAG) / volumeLiters;
}

// State machine update
void RatioBasedDosing::updateStateMachine() {
    uint32_t elapsed = millis() - stateStartTime;
    
    switch(dosingState) {
        case DosingState::DOSING_MICRO:
            if (calculatedDoses.microML > 0) {
                if (!startPumpDosing(PUMP_MICRO, calculatedDoses.microML)) {
                    handleDosingError("Failed to start Micro pump");
                    return;
                }
                transitionToNextState();
            } else {
                // Skip if no micro needed
                dosingState = DosingState::DOSING_GROW;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::MIXING_AFTER_MICRO:
            if (elapsed >= mixingDelay) {
                dosingState = DosingState::DOSING_GROW;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::DOSING_GROW:
            if (calculatedDoses.growML > 0) {
                if (!startPumpDosing(PUMP_GROW, calculatedDoses.growML)) {
                    handleDosingError("Failed to start Grow pump");
                    return;
                }
                transitionToNextState();
            } else {
                // Skip if no grow needed
                dosingState = DosingState::DOSING_BLOOM;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::MIXING_AFTER_GROW:
            if (elapsed >= mixingDelay) {
                dosingState = DosingState::DOSING_BLOOM;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::DOSING_BLOOM:
            if (calculatedDoses.bloomML > 0) {
                if (!startPumpDosing(PUMP_BLOOM, calculatedDoses.bloomML)) {
                    handleDosingError("Failed to start Bloom pump");
                    return;
                }
                transitionToNextState();
            } else {
                // Skip if no bloom needed
                dosingState = DosingState::DOSING_CALMAG;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::MIXING_AFTER_BLOOM:
            if (elapsed >= mixingDelay) {
                dosingState = DosingState::DOSING_CALMAG;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::DOSING_CALMAG:
            if (calculatedDoses.calmagML > 0) {
                if (!startPumpDosing(PUMP_CALMAG, calculatedDoses.calmagML)) {
                    handleDosingError("Failed to start CalMag pump");
                    return;
                }
                transitionToNextState();
            } else {
                // Skip if no calmag needed
                dosingState = DosingState::COMPLETED;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::MIXING_AFTER_CALMAG:
            if (elapsed >= mixingDelay) {
                dosingState = DosingState::COMPLETED;
                stateStartTime = millis();
            }
            break;
            
        case DosingState::COMPLETED:
            // Update statistics
            totalDosesApplied++;
            lastDosingTime = millis();
            
            // Save statistics
            saveStatistics();
            
            #ifdef WN_DEBUG_DOSING
            Serial.println(F("[RatioDosing] Dosing sequence completed"));
            Serial.print(F("  Total dosed: "));
            Serial.print(calculatedDoses.totalML);
            Serial.println(F(" ml"));
            #endif
            
            // Reset to idle
            dosingState = DosingState::IDLE;
            calculatedDoses = {0, 0, 0, 0, 0, 0};
            break;
            
        case DosingState::ERROR:
            // Error state - wait for manual reset
            break;
            
        default:
            break;
    }
}

// Start dosing a specific pump
bool RatioBasedDosing::startPumpDosing(uint8_t pumpIndex, float mlToDose) {
    if (!pumps) return false;
    
    // Check if pump is calibrated
    if (pumps->getFlowRate(pumpIndex) <= 0) {
        #ifdef WN_DEBUG_DOSING
        Serial.print(F("[RatioDosing] Pump "));
        Serial.print(pumpIndex);
        Serial.println(F(" not calibrated!"));
        #endif
        return false;
    }
    
    // Start the pump
    pumps->startDosing(pumpIndex, mlToDose);
    
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] Started pump "));
    Serial.print(pumpIndex);
    Serial.print(F(" for "));
    Serial.print(mlToDose, 1);
    Serial.println(F(" ml"));
    #endif
    
    return true;
}

// Check if pump dosing is complete
bool RatioBasedDosing::isPumpDosingComplete() {
    if (!pumps) return true;
    
    // Check all nutrient pumps
    return !pumps->isPumpRunning(PUMP_MICRO) &&
           !pumps->isPumpRunning(PUMP_GROW) &&
           !pumps->isPumpRunning(PUMP_BLOOM) &&
           !pumps->isPumpRunning(PUMP_CALMAG);
}

// Transition to next state
void RatioBasedDosing::transitionToNextState() {
    // Wait for pump to complete, then move to mixing state
    if (pumps) {
        pumps->update();  // Ensure pump state is current
    }
    
    // Move to appropriate mixing state
    switch(dosingState) {
        case DosingState::DOSING_MICRO:
            dosingState = DosingState::MIXING_AFTER_MICRO;
            break;
        case DosingState::DOSING_GROW:
            dosingState = DosingState::MIXING_AFTER_GROW;
            break;
        case DosingState::DOSING_BLOOM:
            dosingState = DosingState::MIXING_AFTER_BLOOM;
            break;
        case DosingState::DOSING_CALMAG:
            dosingState = DosingState::MIXING_AFTER_CALMAG;
            break;
        default:
            break;
    }
    
    stateStartTime = millis();
}

// Handle dosing errors
void RatioBasedDosing::handleDosingError(const char* errorMsg) {
    #ifdef WN_DEBUG_DOSING
    Serial.print(F("[RatioDosing] ERROR: "));
    Serial.println(errorMsg);
    #endif
    
    // Stop all pumps
    if (pumps) {
        pumps->stopAllPumps();
    }
    
    // Set error state
    dosingState = DosingState::ERROR;
    
    // Could trigger an alarm or notification here
}

// Save statistics to storage
void RatioBasedDosing::saveStatistics() {
    if (!storage) return;
    
    // Save dosing count
    storage->setSystemStat("ratio_doses", totalDosesApplied);
    
    // Save last dosing time
    storage->setSystemStat("ratio_last_dose", lastDosingTime / 1000);  // Save as seconds
}

// Load settings from storage
void RatioBasedDosing::loadSettings() {
    if (!storage) return;
    
    // Load brand
    currentBrand = storage->getRecipeBrand();
    
    // Load phase
    currentPhase = storage->getRecipePhase();
    
    // Load reservoir volume
    float storedVolume = storage->getReservoirVolume();
    if (storedVolume > 0) {
        manualVolume = storedVolume;
    }
    
    // Load statistics
    totalDosesApplied = storage->getSystemStat("ratio_doses");
    lastDosingTime = storage->getSystemStat("ratio_last_dose") * 1000;  // Convert to ms
    
    #ifdef WN_DEBUG_DOSING
    Serial.println(F("[RatioDosing] Settings loaded from storage"));
    Serial.print(F("  Volume: ")); Serial.print(manualVolume); Serial.println(F(" L"));
    #endif
}

// Validate pump availability
bool RatioBasedDosing::validatePumps() {
    if (!pumps) return false;
    
    bool allGood = true;
    
    // Check each nutrient pump
    if (pumps->getFlowRate(PUMP_MICRO) <= 0) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Warning: Micro pump not calibrated"));
        #endif
        allGood = false;
    }
    
    if (pumps->getFlowRate(PUMP_GROW) <= 0) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Warning: Grow pump not calibrated"));
        #endif
        allGood = false;
    }
    
    if (pumps->getFlowRate(PUMP_BLOOM) <= 0) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Warning: Bloom pump not calibrated"));
        #endif
        allGood = false;
    }
    
    if (pumps->getFlowRate(PUMP_CALMAG) <= 0) {
        #ifdef WN_DEBUG_DOSING
        Serial.println(F("[RatioDosing] Warning: CalMag pump not calibrated"));
        #endif
        allGood = false;
    }
    
    return allGood;
}
