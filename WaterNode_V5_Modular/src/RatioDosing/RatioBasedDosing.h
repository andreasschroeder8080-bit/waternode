#ifndef RATIO_BASED_DOSING_H
#define RATIO_BASED_DOSING_H

#include <Arduino.h>
#include "NutrientRatios.h"
#include "../Config/Config.h"
#include "../Config/Types.h"
#include "../Reservoir/ReservoirManager.h"
#include "../Pumps/PumpController.h"
#include "../Storage/StorageManager.h"

/**
 * @brief Ratio-Based Dosing Controller for WaterNode V5
 * 
 * Manages nutrient dosing based on manufacturer-specific ratios,
 * automatically adjusting for growth phase, EC targets, and 
 * reservoir volume. Integrates with existing pump and reservoir
 * management systems.
 * 
 * Features:
 * - Multi-brand nutrient ratio support
 * - Volume-aware dose calculations
 * - Progressive EC scheduling
 * - Automatic phase advancement
 * - Dosing strength modifiers
 * - Sequential dosing with mixing delays
 */
class RatioBasedDosing {
public:
    // Constructor
    RatioBasedDosing();
    
    // Initialize with system components
    void begin(ReservoirManager* reservoir, 
               PumpController* pumps,
               StorageManager* storage);
    
    // Main update function (call from loop)
    void update();
    
    // ============= Configuration =============
    
    // Set the nutrient brand
    void setBrand(RecipeBrand brand);
    
    // Set dosing strength (light/normal/aggressive)
    void setDosingStrength(NutrientRatios::DosingStrength strength);
    
    // Set day of grow (for phase determination)
    void setDayOfGrow(uint16_t day);
    
    // Manual phase override
    void setPhase(RecipePhase phase);
    
    // Set mixing delay between nutrients (ms)
    void setMixingDelay(uint32_t delayMs);
    
    // Set manual reservoir volume (when ReservoirManager not available)
    void setManualVolume(float volumeLiters);
    
    // ============= Dosing Control =============
    
    // Calculate doses needed based on current EC vs target
    void calculateDoses(float currentEC, float currentPH);
    
    // Execute calculated doses sequentially
    bool executeDosing();
    
    // Cancel ongoing dosing sequence
    void cancelDosing();
    
    // Check if dosing is in progress
    bool isDosingActive() const { return dosingState != DosingState::IDLE; }
    
    // ============= Information =============
    
    // Get current configuration
    RecipeBrand getBrand() const { return currentBrand; }
    RecipePhase getPhase() const { return currentPhase; }
    NutrientRatios::DosingStrength getStrength() const { return dosingStrength; }
    uint16_t getDayOfGrow() const { return dayOfGrow; }
    float getManualVolume() const { return manualVolume; }
    
    // Get calculated target EC for current phase/day
    float getTargetEC() const;
    
    // Get last calculated doses (ml)
    float getMicroDoseML() const { return calculatedDoses.microML; }
    float getGrowDoseML() const { return calculatedDoses.growML; }
    float getBloomDoseML() const { return calculatedDoses.bloomML; }
    float getCalMagDoseML() const { return calculatedDoses.calmagML; }
    
    // Get dosing statistics
    uint32_t getTotalDosesApplied() const { return totalDosesApplied; }
    uint32_t getLastDosingTime() const { return lastDosingTime; }
    
    // ============= Debug & Status =============
    
    // Print current configuration
    void printStatus();
    
    // Print calculated doses
    void printDoses();
    
private:
    // System components
    ReservoirManager* reservoir;
    PumpController* pumps;
    StorageManager* storage;
    
    // Configuration
    RecipeBrand currentBrand;
    RecipePhase currentPhase;
    NutrientRatios::DosingStrength dosingStrength;
    uint16_t dayOfGrow;
    uint32_t mixingDelay;
    float manualVolume;  // Manual volume when ReservoirManager not available
    
    // Dosing state machine
    enum class DosingState {
        IDLE,
        DOSING_MICRO,
        MIXING_AFTER_MICRO,
        DOSING_GROW,
        MIXING_AFTER_GROW,
        DOSING_BLOOM,
        MIXING_AFTER_BLOOM,
        DOSING_CALMAG,
        MIXING_AFTER_CALMAG,
        COMPLETED,
        ERROR
    };
    
    DosingState dosingState;
    uint32_t stateStartTime;
    uint32_t dosingStartTime;
    
    // Calculated doses
    struct CalculatedDoses {
        float microML;
        float growML;
        float bloomML;
        float calmagML;
        float totalML;
        float estimatedECIncrease;
    };
    
    CalculatedDoses calculatedDoses;
    
   
    // EC contribution factors (ml/L to EC conversion)
    // These should be calibrated for your specific nutrients
    static constexpr float EC_PER_ML_MICRO = 0.15f;   // EC increase per ml/L
    static constexpr float EC_PER_ML_GROW = 0.12f;
    static constexpr float EC_PER_ML_BLOOM = 0.14f;
    static constexpr float EC_PER_ML_CALMAG = 0.10f;
    
    // Statistics
    uint32_t totalDosesApplied;
    uint32_t lastDosingTime;
    uint32_t lastPhaseCheck;
    
    // ============= Private Methods =============
    
    // Update phase based on day of grow
    void updatePhase();
    
    // Calculate individual nutrient doses
    void calculateNutrientDoses(float currentEC, float targetEC);
    
    // State machine update
    void updateStateMachine();
    
    // Start dosing a specific pump
    bool startPumpDosing(uint8_t pumpIndex, float mlToDose);
    
    // Check if current pump dosing is complete
    bool isPumpDosingComplete();
    
    // Transition to next state
    void transitionToNextState();
    
    // Handle dosing errors
    void handleDosingError(const char* errorMsg);
    
    // Save statistics to storage
    void saveStatistics();
    
    // Load settings from storage
    void loadSettings();
    
    // Validate pump availability
    bool validatePumps();
};

#endif // RATIO_BASED_DOSING_H
