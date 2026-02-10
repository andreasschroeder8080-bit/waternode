#ifndef RECIPE_ENGINE_H
#define RECIPE_ENGINE_H

#include <Arduino.h>
#include "../Config/Types.h"
#include "../Config/Config.h"

class RecipeEngine {
public:
    RecipeEngine();
    
    // Initialization
    bool begin();
    
    // Recipe management
    void setRecipe(RecipeBrand brand, RecipeStrength strength);
    Recipe getCurrentRecipe() const { return currentRecipe; }
    
    // Growth tracking
    void setDayOfGrow(uint16_t day);
    uint16_t getDayOfGrow() const;
    void updatePhase();
    
    // Current targets
    float getPHTarget() const;
    float getECTarget() const;
    void getNutrientRatios(float* micro, float* grow, float* bloom, float* calMag);
    
    // Phase info
    RecipePhase getCurrentPhase() const { return currentPhase; }
    
    // Status
    void printStatus() const;
    
private:
    Recipe currentRecipe;
    RecipePhase currentPhase;
    RecipeStrength strength;
    uint16_t dayOfGrow;
    
    // Recipe creation
    Recipe createAdvancedNutrientsRecipe(RecipeStrength s);
    Recipe createCANNARecipe(RecipeStrength s);
    Recipe createBioBizzRecipe(RecipeStrength s);
};

#endif // RECIPE_ENGINE_H
