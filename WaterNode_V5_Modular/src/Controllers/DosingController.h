#ifndef DOSINGCONTROLLER_H
#define DOSINGCONTROLLER_H

#include "../Pumps/PumpController.h"
#include "../Config/Types.h"
#include "../Config/Config.h"
#include "../Config/Pins.h"

/**
 * @brief Dosing Controller for nutrient management
 * 
 * Manages automated dosing of nutrients and pH adjustments
 * based on current phase and target values.
 */
class DosingController {
public:
    /**
     * Constructor
     * @param controller Pointer to PumpController instance
     */
    DosingController(PumpController* controller);
    
    /**
     * Set current growth phase with targets
     * @param phase Growth phase (SEEDLING, VEGETATIVE, etc.)
     * @param phTarget Target pH value
     * @param ecTarget Target EC value
     * @param micro Micro nutrient ratio
     * @param grow Grow nutrient ratio
     * @param bloom Bloom nutrient ratio
     * @param calMag CalMag ratio
     */
    void setPhase(GrowthPhase phase, float phTarget, float ecTarget,
                  float micro, float grow, float bloom, float calMag);
    
    /**
     * Dose nutrients based on current vs target EC
     * @param currentEC Current EC reading
     * @param targetEC Target EC value
     * @return true if dosing was initiated
     */
    bool doseNutrients(float currentEC, float targetEC);
    
    /**
     * Adjust pH towards target
     * @param currentPH Current pH reading
     * @param targetPH Target pH value
     * @return true if pH adjustment was initiated
     */
    bool adjustPH(float currentPH, float targetPH);
    
    /**
     * Top off with water
     * @param ml Milliliters to add
     * @return true if top-off was initiated
     */
    bool topOff(float ml);
    
    /**
     * Get current phase data
     */
    PhaseData getCurrentPhase() const { return currentPhase; }
    
    // ============================================================
    // ✅ NEW: GETTER METHODS FOR TARGET VALUES (V5.0.18-TARGETS)
    // ============================================================
    
    /**
     * Get target pH value
     * @return Target pH (typically 5.5 - 6.5)
     */
    float getTargetPH() const { return currentPhase.phTarget; }
    
    /**
     * Get target EC value
     * @return Target EC in µS/cm (typically 800 - 2200)
     */
    float getTargetEC() const { return currentPhase.ecTarget; }
    
    /**
     * Get pH tolerance range
     * @return pH tolerance (default: ±0.2)
     */
    float getPHTolerance() const { return PH_TOLERANCE_DEFAULT; }
    
    /**
     * Get EC tolerance range
     * @return EC tolerance in µS/cm (default: ±50)
     */
    float getECTolerance() const { return EC_TOLERANCE_DEFAULT; }
    
    /**
     * Get current growth phase
     * @return GrowthPhase enum value
     */
    GrowthPhase getPhase() const { return currentPhase.phase; }
    
    // NOTE: Nutrient ratios are managed by RatioBasedDosing, not DosingController
    // Use RatioBasedDosing::getMicroDoseML(), getGrowDoseML(), etc. instead
    
private:
    PumpController* pumpCtrl;
    PhaseData currentPhase;  // ✅ Changed from RecipePhase to PhaseData
    
    /**
     * Calculate ml to dose based on ratio and target EC
     * @param ratio Nutrient ratio
     * @param targetEC Target EC value
     * @return Milliliters to dose
     */
    float calculateMl(float ratio, float targetEC);
};

#endif // DOSINGCONTROLLER_H