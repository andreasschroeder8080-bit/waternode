#include "RecipeEngine.h"

RecipeEngine::RecipeEngine() {
    currentPhase = RecipePhase::SEEDLING;
    strength = RecipeStrength::NORMAL;
}

bool RecipeEngine::begin() {
    // Initialize with default BioBizz recipe
    setRecipe(RecipeBrand::BIOBIZZ, RecipeStrength::NORMAL);
    
    if (WN_DEBUG_RECIPES) {
        Serial.println("[RECIPE] Recipe Engine initialized");
    }
    
    return true;
}

void RecipeEngine::setRecipe(RecipeBrand brand, RecipeStrength s) {
    strength = s;
    
    switch (brand) {
        case RecipeBrand::ADVANCED_NUTRIENTS:
            currentRecipe = createAdvancedNutrientsRecipe(s);
            break;
        case RecipeBrand::CANNA:
            currentRecipe = createCANNARecipe(s);
            break;
        case RecipeBrand::BIOBIZZ:
        default:
            currentRecipe = createBioBizzRecipe(s);
            break;
    }
    
    if (WN_DEBUG_RECIPES) {
        Serial.printf("[RECIPE] Recipe set: %s (%d)\n", 
                     currentRecipe.name, static_cast<int>(strength));
    }
}

void RecipeEngine::setDayOfGrow(uint16_t day) {
    dayOfGrow = day;
    updatePhase();
}

uint16_t RecipeEngine::getDayOfGrow() const {
    return dayOfGrow;
}

void RecipeEngine::updatePhase() {
    uint16_t growDay = getDayOfGrow();
    
    // Find the appropriate phase based on day
    for(int i = 4; i >= 0; i--) {
        if(growDay >= currentRecipe.dayStart[i]) {
            // ✅ FIX: Extract phase enum from PhaseData struct
            currentPhase = currentRecipe.phases[i].phase;
            return;
        }
    }
}

float RecipeEngine::getPHTarget() const {
    for(int i = 0; i < 5; i++) {
        // ✅ FIX: Compare phase enum and access phTarget from PhaseData
        if(currentPhase == currentRecipe.phases[i].phase) {
            return currentRecipe.phases[i].phTarget;
        }
    }
    return 6.0f; // Default
}

float RecipeEngine::getECTarget() const {
    for(int i = 0; i < 5; i++) {
        // ✅ FIX: Compare phase enum and access ecTarget from PhaseData
        if(currentPhase == currentRecipe.phases[i].phase) {
            return currentRecipe.phases[i].ecTarget;
        }
    }
    return 1200.0f; // Default
}

void RecipeEngine::getNutrientRatios(float* micro, float* grow, float* bloom, float* calMag) {
    for(int i = 0; i < 5; i++) {
        // ✅ FIX: Compare phase enum and access ratios from PhaseData
        if(currentPhase == currentRecipe.phases[i].phase) {
            *micro = currentRecipe.phases[i].microRatio;
            *grow = currentRecipe.phases[i].growRatio;
            *bloom = currentRecipe.phases[i].bloomRatio;
            *calMag = currentRecipe.phases[i].calMagRatio;
            return;
        }
    }
    // Defaults
    *micro = 1.0f;
    *grow = 1.0f;
    *bloom = 1.0f;
    *calMag = 1.0f;
}

Recipe RecipeEngine::createAdvancedNutrientsRecipe(RecipeStrength s) {
    Recipe recipe;
    recipe.brand = RecipeBrand::ADVANCED_NUTRIENTS;
    recipe.strength = s;
    strcpy(recipe.name, "Advanced Nutrients");
    
    float multiplier = 1.0f;
    if (s == RecipeStrength::LIGHT) multiplier = 0.75f;
    if (s == RecipeStrength::AGGRESSIVE) multiplier = 1.25f;
    
    // Phase 0: Seedling (Days 1-14)
    recipe.dayStart[0] = 1;
    recipe.phases[0].phase = RecipePhase::SEEDLING;
    recipe.phases[0].phTarget = 5.8f;
    recipe.phases[0].ecTarget = 400.0f * multiplier;
    recipe.phases[0].microRatio = 0.5f * multiplier;
    recipe.phases[0].growRatio = 1.0f * multiplier;
    recipe.phases[0].bloomRatio = 0.0f;
    recipe.phases[0].calMagRatio = 0.5f * multiplier;
    
    // Phase 1: Vegetative (Days 15-35)
    recipe.dayStart[1] = 15;
    recipe.phases[1].phase = RecipePhase::VEGETATIVE;
    recipe.phases[1].phTarget = 5.8f;
    recipe.phases[1].ecTarget = 800.0f * multiplier;
    recipe.phases[1].microRatio = 1.0f * multiplier;
    recipe.phases[1].growRatio = 2.0f * multiplier;
    recipe.phases[1].bloomRatio = 0.0f;
    recipe.phases[1].calMagRatio = 1.0f * multiplier;
    
    // Phase 2: Early Bloom (Days 36-49)
    recipe.dayStart[2] = 36;
    recipe.phases[2].phase = RecipePhase::EARLY_BLOOM;
    recipe.phases[2].phTarget = 6.0f;
    recipe.phases[2].ecTarget = 1200.0f * multiplier;
    recipe.phases[2].microRatio = 1.0f * multiplier;
    recipe.phases[2].growRatio = 1.0f * multiplier;
    recipe.phases[2].bloomRatio = 2.0f * multiplier;
    recipe.phases[2].calMagRatio = 1.5f * multiplier;
    
    // Phase 3: Mid Bloom (Days 50-63)
    recipe.dayStart[3] = 50;
    recipe.phases[3].phase = RecipePhase::MID_BLOOM;
    recipe.phases[3].phTarget = 6.0f;
    recipe.phases[3].ecTarget = 1400.0f * multiplier;
    recipe.phases[3].microRatio = 1.0f * multiplier;
    recipe.phases[3].growRatio = 0.5f * multiplier;
    recipe.phases[3].bloomRatio = 3.0f * multiplier;
    recipe.phases[3].calMagRatio = 1.5f * multiplier;
    
    // Phase 4: Late Bloom (Days 64-77)
    recipe.dayStart[4] = 64;
    recipe.phases[4].phase = RecipePhase::LATE_BLOOM;
    recipe.phases[4].phTarget = 6.2f;
    recipe.phases[4].ecTarget = 1000.0f * multiplier;
    recipe.phases[4].microRatio = 0.5f * multiplier;
    recipe.phases[4].growRatio = 0.0f;
    recipe.phases[4].bloomRatio = 2.0f * multiplier;
    recipe.phases[4].calMagRatio = 1.0f * multiplier;
    
    return recipe;
}

Recipe RecipeEngine::createCANNARecipe(RecipeStrength s) {
    Recipe recipe;
    recipe.brand = RecipeBrand::CANNA;
    recipe.strength = s;
    strcpy(recipe.name, "CANNA");
    
    float multiplier = 1.0f;
    if (s == RecipeStrength::LIGHT) multiplier = 0.75f;
    if (s == RecipeStrength::AGGRESSIVE) multiplier = 1.25f;
    
    // Phase 0: Seedling
    recipe.dayStart[0] = 1;
    recipe.phases[0].phase = RecipePhase::SEEDLING;
    recipe.phases[0].phTarget = 5.8f;
    recipe.phases[0].ecTarget = 400.0f * multiplier;
    recipe.phases[0].microRatio = 0.5f * multiplier;
    recipe.phases[0].growRatio = 1.0f * multiplier;
    recipe.phases[0].bloomRatio = 0.0f;
    recipe.phases[0].calMagRatio = 0.5f * multiplier;
    
    // Phase 1: Vegetative
    recipe.dayStart[1] = 15;
    recipe.phases[1].phase = RecipePhase::VEGETATIVE;
    recipe.phases[1].phTarget = 5.8f;
    recipe.phases[1].ecTarget = 900.0f * multiplier;
    recipe.phases[1].microRatio = 1.0f * multiplier;
    recipe.phases[1].growRatio = 2.0f * multiplier;
    recipe.phases[1].bloomRatio = 0.0f;
    recipe.phases[1].calMagRatio = 1.0f * multiplier;
    
    // Phase 2: Early Bloom
    recipe.dayStart[2] = 36;
    recipe.phases[2].phase = RecipePhase::EARLY_BLOOM;
    recipe.phases[2].phTarget = 6.0f;
    recipe.phases[2].ecTarget = 1400.0f * multiplier;
    recipe.phases[2].microRatio = 1.0f * multiplier;
    recipe.phases[2].growRatio = 1.0f * multiplier;
    recipe.phases[2].bloomRatio = 2.0f * multiplier;
    recipe.phases[2].calMagRatio = 1.0f * multiplier;
    
    // Phase 3: Mid Bloom
    recipe.dayStart[3] = 50;
    recipe.phases[3].phase = RecipePhase::MID_BLOOM;
    recipe.phases[3].phTarget = 6.0f;
    recipe.phases[3].ecTarget = 1600.0f * multiplier;
    recipe.phases[3].microRatio = 1.0f * multiplier;
    recipe.phases[3].growRatio = 0.5f * multiplier;
    recipe.phases[3].bloomRatio = 2.5f * multiplier;
    recipe.phases[3].calMagRatio = 1.5f * multiplier;
    
    // Phase 4: Late Bloom
    recipe.dayStart[4] = 64;
    recipe.phases[4].phase = RecipePhase::LATE_BLOOM;
    recipe.phases[4].phTarget = 6.2f;
    recipe.phases[4].ecTarget = 1200.0f * multiplier;
    recipe.phases[4].microRatio = 0.5f * multiplier;
    recipe.phases[4].growRatio = 0.0f;
    recipe.phases[4].bloomRatio = 2.0f * multiplier;
    recipe.phases[4].calMagRatio = 1.0f * multiplier;
    
    return recipe;
}

Recipe RecipeEngine::createBioBizzRecipe(RecipeStrength s) {
    Recipe recipe;
    recipe.brand = RecipeBrand::BIOBIZZ;
    recipe.strength = s;
    strcpy(recipe.name, "BioBizz");
    
    float multiplier = 1.0f;
    if (s == RecipeStrength::LIGHT) multiplier = 0.75f;
    if (s == RecipeStrength::AGGRESSIVE) multiplier = 1.25f;
    
    // Phase 0: Seedling
    recipe.dayStart[0] = 1;
    recipe.phases[0].phase = RecipePhase::SEEDLING;
    recipe.phases[0].phTarget = 6.2f;
    recipe.phases[0].ecTarget = 300.0f * multiplier;
    recipe.phases[0].microRatio = 0.3f * multiplier;
    recipe.phases[0].growRatio = 1.0f * multiplier;
    recipe.phases[0].bloomRatio = 0.0f;
    recipe.phases[0].calMagRatio = 0.3f * multiplier;
    
    // Phase 1: Vegetative
    recipe.dayStart[1] = 15;
    recipe.phases[1].phase = RecipePhase::VEGETATIVE;
    recipe.phases[1].phTarget = 6.2f;
    recipe.phases[1].ecTarget = 800.0f * multiplier;
    recipe.phases[1].microRatio = 1.0f * multiplier;
    recipe.phases[1].growRatio = 2.0f * multiplier;
    recipe.phases[1].bloomRatio = 0.0f;
    recipe.phases[1].calMagRatio = 1.0f * multiplier;
    
    // Phase 2: Early Bloom
    recipe.dayStart[2] = 36;
    recipe.phases[2].phase = RecipePhase::EARLY_BLOOM;
    recipe.phases[2].phTarget = 6.0f;
    recipe.phases[2].ecTarget = 1000.0f * multiplier;
    recipe.phases[2].microRatio = 1.0f * multiplier;
    recipe.phases[2].growRatio = 1.0f * multiplier;
    recipe.phases[2].bloomRatio = 1.5f * multiplier;
    recipe.phases[2].calMagRatio = 1.0f * multiplier;
    
    // Phase 3: Mid Bloom
    recipe.dayStart[3] = 50;
    recipe.phases[3].phase = RecipePhase::MID_BLOOM;
    recipe.phases[3].phTarget = 6.0f;
    recipe.phases[3].ecTarget = 1200.0f * multiplier;
    recipe.phases[3].microRatio = 0.5f * multiplier;
    recipe.phases[3].growRatio = 0.5f * multiplier;
    recipe.phases[3].bloomRatio = 2.0f * multiplier;
    recipe.phases[3].calMagRatio = 1.5f * multiplier;
    
    // Phase 4: Late Bloom
    recipe.dayStart[4] = 64;
    recipe.phases[4].phase = RecipePhase::LATE_BLOOM;
    recipe.phases[4].phTarget = 6.2f;
    recipe.phases[4].ecTarget = 800.0f * multiplier;
    recipe.phases[4].microRatio = 0.3f * multiplier;
    recipe.phases[4].growRatio = 0.0f;
    recipe.phases[4].bloomRatio = 1.5f * multiplier;
    recipe.phases[4].calMagRatio = 1.0f * multiplier;
    
    return recipe;
}

void RecipeEngine::printStatus() const {
    Serial.println("\n=== RECIPE STATUS ===");
    Serial.printf("Recipe: %s\n", currentRecipe.name);
    
    const char* strengthStr = 
        strength == RecipeStrength::LIGHT ? "Light (75%)" :
        strength == RecipeStrength::AGGRESSIVE ? "Aggressive (125%)" : "Normal (100%)";
    Serial.printf("Strength: %s\n", strengthStr);
    
    const char* phaseStr = 
        currentPhase == RecipePhase::SEEDLING ? "Seedling" :
        currentPhase == RecipePhase::VEGETATIVE ? "Vegetative" :
        currentPhase == RecipePhase::EARLY_BLOOM ? "Early Bloom" :
        currentPhase == RecipePhase::MID_BLOOM ? "Mid Bloom" : "Late Bloom";
    Serial.printf("Phase: %s (Day %d)\n", phaseStr, dayOfGrow);
    
    Serial.printf("pH Target: %.1f\n", getPHTarget());
    Serial.printf("EC Target: %.0f µS\n", getECTarget());
    
    float micro, grow, bloom, calMag;
    // We need to cast away const temporarily for getNutrientRatios
    const_cast<RecipeEngine*>(this)->getNutrientRatios(&micro, &grow, &bloom, &calMag);
    
    Serial.println("Nutrient Ratios:");
    Serial.printf("  Micro:  %.2f\n", micro);
    Serial.printf("  Grow:   %.2f\n", grow);
    Serial.printf("  Bloom:  %.2f\n", bloom);
    Serial.printf("  CalMag: %.2f\n", calMag);
    
    Serial.println("=====================\n");
}
