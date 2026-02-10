#include "FloatSensors.h"

FloatSensors::FloatSensors() {
    currentState.sensor1Active = false;
    currentState.sensor2Active = false;
    currentState.sensor3Active = false;
    currentState.currentLevel = FloatState::FLOAT_EMPTY;
    lastChangeTime = 0;
}

bool FloatSensors::begin() {
    // Configure float sensor pins as inputs with pull-ups
    pinMode(PIN_FLOAT_1, INPUT_PULLUP);  // 50% level
    pinMode(PIN_FLOAT_2, INPUT_PULLUP);  // 80% level
    pinMode(PIN_FLOAT_3, INPUT_PULLUP);  // 100% level
    
    // Read initial state
    update();
    
    if (WN_DEBUG_SENSORS) {
        Serial.println("[FLOAT] Float sensors initialized");
        Serial.printf("[FLOAT] Pin 1 (50%%): GPIO %d\n", PIN_FLOAT_1);
        Serial.printf("[FLOAT] Pin 2 (80%%): GPIO %d\n", PIN_FLOAT_2);
        Serial.printf("[FLOAT] Pin 3 (100%%): GPIO %d\n", PIN_FLOAT_3);
    }
    
    return true;
}

void FloatSensors::update() {
    // Read float switch states (inverted logic - LOW when water present)
    bool lowState = !digitalRead(PIN_FLOAT_1);    // 50% level
    bool midState = !digitalRead(PIN_FLOAT_2);    // 80% level
    bool highState = !digitalRead(PIN_FLOAT_3);   // 100% level
    
    // Update sensor states
    currentState.sensor1Active = lowState;
    currentState.sensor2Active = midState;
    currentState.sensor3Active = highState;
    
    // Determine current level based on float states
    FloatState newLevel;
    
    if (highState && midState && lowState) {
        newLevel = FloatState::FLOAT_HIGH;      // All floats active = 100%
    } else if (midState && lowState) {
        newLevel = FloatState::FLOAT_MEDIUM;    // Medium + Low = 80%
    } else if (lowState) {
        newLevel = FloatState::FLOAT_LOW;       // Only low = 50%
    } else {
        newLevel = FloatState::FLOAT_EMPTY;     // No floats = Empty
    }
    
    // Update level if changed
    if (newLevel != currentState.currentLevel) {
        currentState.currentLevel = newLevel;
        lastChangeTime = millis();
        
        if (WN_DEBUG_SENSORS) {
            const char* levelStr = 
                newLevel == FloatState::FLOAT_HIGH ? "HIGH (100%)" :
                newLevel == FloatState::FLOAT_MEDIUM ? "MEDIUM (80%)" :
                newLevel == FloatState::FLOAT_LOW ? "LOW (50%)" : "EMPTY (0%)";
            
            Serial.printf("[FLOAT] Level changed to %s [L:%d M:%d H:%d]\n",
                         levelStr, lowState, midState, highState);
        }
    }
}

FloatState FloatSensors::getLevel() const {
    return currentState.currentLevel;
}

FloatSensorData FloatSensors::getState() const {
    return currentState;
}

bool FloatSensors::isLow() const {
    return currentState.currentLevel <= FloatState::FLOAT_LOW;
}

bool FloatSensors::isEmpty() const {
    return currentState.currentLevel == FloatState::FLOAT_EMPTY;
}

bool FloatSensors::isFull() const {
    return currentState.currentLevel == FloatState::FLOAT_HIGH;
}

uint32_t FloatSensors::getTimeSinceChange() const {
    return millis() - lastChangeTime;
}

float FloatSensors::getPercentage() const {
    switch (currentState.currentLevel) {
        case FloatState::FLOAT_HIGH:   return 100.0f;
        case FloatState::FLOAT_MEDIUM: return 80.0f;
        case FloatState::FLOAT_LOW:    return 50.0f;
        case FloatState::FLOAT_EMPTY:  return 0.0f;
        default:                       return 0.0f;
    }
}

void FloatSensors::printStatus() const {
    Serial.println("\n=== FLOAT SENSORS ===");
    
    const char* levelStr = 
        currentState.currentLevel == FloatState::FLOAT_HIGH ? "HIGH (100%)" :
        currentState.currentLevel == FloatState::FLOAT_MEDIUM ? "MEDIUM (80%)" :
        currentState.currentLevel == FloatState::FLOAT_LOW ? "LOW (50%)" : "EMPTY (0%)";
    
    Serial.printf("Current Level: %s\n", levelStr);
    Serial.printf("Sensor 1 (50%%):  %s\n", currentState.sensor1Active ? "ACTIVE" : "inactive");
    Serial.printf("Sensor 2 (80%%):  %s\n", currentState.sensor2Active ? "ACTIVE" : "inactive");
    Serial.printf("Sensor 3 (100%%): %s\n", currentState.sensor3Active ? "ACTIVE" : "inactive");
    Serial.printf("Time since last change: %lus\n", getTimeSinceChange() / 1000);
    
    Serial.println("=====================\n");
}