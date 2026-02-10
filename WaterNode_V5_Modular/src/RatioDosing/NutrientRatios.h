#ifndef NUTRIENT_RATIOS_H
#define NUTRIENT_RATIOS_H

#include "../Config/Types.h"

/**
 * @brief Nutrient Ratio System for WaterNode V5
 * 
 * Defines manufacturer-specific nutrient ratios for different brands
 * and growth phases. All ratios are normalized to maintain proper
 * proportions while scaling to target EC values.
 * 
 * Ratio Format: {Micro, Grow, Bloom}
 * - Values represent relative proportions
 * - Actual ml/L calculated based on EC target and reservoir volume
 */

namespace NutrientRatios {

// Growth phase duration in days
struct PhaseDuration {
    uint8_t startDay;
    uint8_t endDay;
};

// EC progression within a phase (2-3 steps)
struct ECProgression {
    float week1_EC;
    float week2_EC;
    float week3_EC;  // 0 if phase is only 2 weeks
};

// Nutrient ratio definition
struct NutrientRatio {
    float micro;   // Micro nutrients
    float grow;    // Grow/Veg nutrients  
    float bloom;   // Bloom/Flower nutrients
    float calmag;  // CalMag supplement (optional)
};

// Dosing strength modifiers
enum class DosingStrength {
    LIGHT = 0,      // 75% strength
    NORMAL = 1,     // 100% strength
    AGGRESSIVE = 2  // 125% strength
};

// Phase durations (same for all brands)
const PhaseDuration PHASE_DURATIONS[5] = {
    {1, 14},   // SEEDLING: Days 1-14
    {15, 35},  // VEGETATIVE: Days 15-35
    {36, 49},  // EARLY_BLOOM: Days 36-49
    {50, 63},  // MID_BLOOM: Days 50-63
    {64, 77}   // LATE_BLOOM: Days 64-77
};

// EC Progressions per phase (target values)
const ECProgression EC_PROGRESSIONS[5] = {
    {0.4, 0.6, 0.0},  // SEEDLING: Start low
    {0.8, 1.2, 1.4},  // VEGETATIVE: Gradual increase
    {1.6, 1.8, 0.0},  // EARLY_BLOOM: Transition
    {2.0, 2.2, 0.0},  // MID_BLOOM: Peak feeding
    {1.8, 1.4, 0.0}   // LATE_BLOOM: Taper down
};

// ============= BioBizz Organic Ratios =============
// Based on BioBizz feeding schedule for cannabis
const NutrientRatio BIOBIZZ_RATIOS[5] = {
    // SEEDLING: Minimal feeding
    {0.0, 0.5, 0.0, 0.0},  // Root Juice only
    
    // VEGETATIVE: Grow dominant
    {0.5, 2.0, 0.0, 0.5},  // Fish Mix + Bio-Grow
    
    // EARLY_BLOOM: Transition
    {0.5, 1.0, 1.5, 0.5},  // Balanced transition
    
    // MID_BLOOM: Bloom dominant
    {1.0, 0.5, 2.5, 0.5},  // Bio-Bloom peak
    
    // LATE_BLOOM: Ripening
    {0.5, 0.0, 2.0, 0.0}   // Top-Max + Bio-Bloom
};

// ============= Advanced Nutrients Ratios =============
// Based on pH Perfect series feeding schedule
const NutrientRatio ADVANCED_NUTRIENTS_RATIOS[5] = {
    // SEEDLING: Gentle start
    {0.5, 0.5, 0.5, 0.0},  // Equal parts, low strength
    
    // VEGETATIVE: Grow focused
    {1.0, 2.0, 0.5, 1.0},  // Grow/Micro/Bloom + B-52
    
    // EARLY_BLOOM: Switching
    {1.5, 1.0, 1.5, 1.0},  // Balanced with Micro boost
    
    // MID_BLOOM: Maximum bloom
    {2.0, 0.0, 3.0, 1.0},  // Micro/Bloom + Big Bud
    
    // LATE_BLOOM: Finishing
    {1.0, 0.0, 2.0, 0.5}   // Overdrive formula
};

// ============= CANNA Ratios =============
// Based on CANNA Coco feeding schedule
const NutrientRatio CANNA_RATIOS[5] = {
    // SEEDLING: Start phase
    {0.5, 1.0, 0.0, 0.0},  // Canna Start/Rhizotonic
    
    // VEGETATIVE: Vega phase
    {1.0, 2.5, 0.0, 0.5},  // Canna Vega A+B
    
    // EARLY_BLOOM: Flores transition
    {1.0, 1.0, 2.0, 0.5},  // Switch to Flores
    
    // MID_BLOOM: Flores peak
    {1.5, 0.0, 3.0, 1.0},  // Flores + PK 13/14
    
    // LATE_BLOOM: Flush phase
    {0.5, 0.0, 1.5, 0.0}   // Reduced Flores + Boost
};

// ============= Helper Functions =============

/**
 * Get the appropriate ratios for a brand and phase
 */
inline const NutrientRatio& getRatio(RecipeBrand brand, RecipePhase phase) {
    switch(brand) {
        case RecipeBrand::BIOBIZZ:
            return BIOBIZZ_RATIOS[static_cast<int>(phase)];
        
        case RecipeBrand::ADVANCED_NUTRIENTS:
            return ADVANCED_NUTRIENTS_RATIOS[static_cast<int>(phase)];
        
        case RecipeBrand::CANNA:
            return CANNA_RATIOS[static_cast<int>(phase)];
        
        default:
            // Default to BioBizz if unknown
            return BIOBIZZ_RATIOS[static_cast<int>(phase)];
    }
}

/**
 * Get EC target for current day and phase
 */
inline float getECTarget(RecipePhase phase, uint16_t dayOfGrow) {
    const ECProgression& prog = EC_PROGRESSIONS[static_cast<int>(phase)];
    const PhaseDuration& duration = PHASE_DURATIONS[static_cast<int>(phase)];
    
    uint8_t daysInPhase = dayOfGrow - duration.startDay + 1;
    uint8_t phaseLengthDays = duration.endDay - duration.startDay + 1;
    
    // Determine which week we're in
    if (daysInPhase <= 7) {
        return prog.week1_EC;
    } else if (daysInPhase <= 14) {
        return prog.week2_EC;
    } else if (prog.week3_EC > 0) {
        return prog.week3_EC;
    } else {
        return prog.week2_EC;  // Stay at week 2 if no week 3
    }
}

/**
 * Apply strength modifier to EC target
 */
inline float applyStrengthModifier(float targetEC, DosingStrength strength) {
    switch(strength) {
        case DosingStrength::LIGHT:
            return targetEC * 0.75f;
        case DosingStrength::AGGRESSIVE:
            return targetEC * 1.25f;
        case DosingStrength::NORMAL:
        default:
            return targetEC;
    }
}

/**
 * Determine current phase based on day of grow
 */
inline RecipePhase getPhaseForDay(uint16_t dayOfGrow) {
    if (dayOfGrow <= 14) return RecipePhase::SEEDLING;
    else if (dayOfGrow <= 35) return RecipePhase::VEGETATIVE;
    else if (dayOfGrow <= 49) return RecipePhase::EARLY_BLOOM;
    else if (dayOfGrow <= 63) return RecipePhase::MID_BLOOM;
    else return RecipePhase::LATE_BLOOM;
}

/**
 * Calculate actual ml to dose based on ratio, EC target, and volume
 * This is a simplified calculation - actual implementation should
 * consider the EC contribution of each nutrient type
 */
inline float calculateDoseML(float ratioValue, float totalRatio, 
                            float targetEC, float volumeLiters,
                            float baseStrengthML = 4.0f) {
    // Normalize the ratio value
    float normalized = ratioValue / totalRatio;
    
    // Base calculation: ml/L for 1.0 EC
    // Adjust baseStrengthML based on nutrient concentration
    float mlPerLiterPer1EC = baseStrengthML;
    
    // Calculate total ml needed
    float totalML = normalized * targetEC * mlPerLiterPer1EC * volumeLiters;
    
    return totalML;
}

} // namespace NutrientRatios

#endif // NUTRIENT_RATIOS_H
