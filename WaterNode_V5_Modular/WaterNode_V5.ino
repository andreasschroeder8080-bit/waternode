// =============================================================================
// WATERNODE V5.0 - MAIN PROGRAM
// Modular Hydroponic Automation System
// =============================================================================

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <Adafruit_ADS1X15.h>

// Config
#include "Config/Config.h"
#include "Config/Pins.h"
#include "Config/Types.h"

// Sensors
#include "Sensors/PHSensor.h"
#include "Sensors/ECSensor.h"
#include "Sensors/TempSensor.h"
#include "Sensors/FloatSensors.h"

// Pumps
#include "Pumps/PumpController.h"
#include "Pumps/DosingController.h"

// Recipes
#include "Recipes/RecipeEngine.h"

// Controllers
#include "Controllers/PIDController.h"

// =============================================================================
// GLOBAL OBJECTS
// =============================================================================

Adafruit_ADS1115 ads;

PHSensor* phSensor;
ECSensor* ecSensor;
TempSensor* tempSensor;
FloatSensors* floatSensors;

PumpController* pumpController;
DosingController* dosingController;

RecipeEngine* recipeEngine;

PIDController* phPID;
PIDController* ecPID;

// Data structures
SensorData currentData;
SystemStatus systemStatus;

// Timing
unsigned long lastSensorRead = 0;
unsigned long lastPIDUpdate = 0;
unsigned long lastDisplay = 0;

// =============================================================================
// SETUP
// =============================================================================

void setup() {
    Serial.begin(115200);
    delay(2000);
    
    Serial.println("\n\n=================================");
    Serial.println("   WATERNODE V5.0 STARTING");
    Serial.println("=================================\n");
    
    // Initialize I2C
    Wire.begin(ADS1115_SDA_PIN, ADS1115_SCL_PIN);
    delay(100);
    
    // Initialize ADS1115
    Serial.println("[INIT] Initializing ADS1115...");
    if (!ads.begin()) {
        Serial.println("[ERROR] ADS1115 not found!");
        while(1) delay(1000);
    }
    ads.setGain(GAIN_ONE);
    Serial.println("[OK] ADS1115 initialized");
    
    // Initialize Sensors
    Serial.println("\n[INIT] Initializing Sensors...");
    phSensor = new PHSensor(&ads);
    ecSensor = new ECSensor(&ads);
    tempSensor = new TempSensor();
    floatSensors = new FloatSensors();
    
    phSensor->begin();
    ecSensor->begin();
    tempSensor->begin();
    floatSensors->begin();
    
    Serial.println("[OK] All sensors initialized");
    
    // Initialize Pumps
    Serial.println("\n[INIT] Initializing Pumps...");
    pumpController = new PumpController();
    pumpController->begin();
    
    dosingController = new DosingController(pumpController);
    Serial.println("[OK] Pump system initialized");
    
    // Initialize Recipe Engine
    Serial.println("\n[INIT] Initializing Recipe Engine...");
    recipeEngine = new RecipeEngine();
    
    // Load BioBizz recipe by default
    Recipe biobizz = RecipeEngine::getBioBizzRecipe(STRENGTH_NORMAL);
    recipeEngine->loadRecipe(biobizz);
    recipeEngine->setPhase(PHASE_VEGETATIVE);
    Serial.println("[OK] Recipe engine initialized");
    
    // Initialize PID Controllers
    Serial.println("\n[INIT] Initializing PID Controllers...");
    phPID = new PIDController();
    phPID->setTunings(PID_KP_PH_DEFAULT, PID_KI_PH_DEFAULT, PID_KD_PH_DEFAULT);
    phPID->setTarget(PH_TARGET_DEFAULT, PH_TOLERANCE_DEFAULT);
    phPID->enable();
    
    ecPID = new PIDController();
    ecPID->setTunings(PID_KP_EC_DEFAULT, PID_KI_EC_DEFAULT, PID_KD_EC_DEFAULT);
    ecPID->setTarget(EC_TARGET_DEFAULT, EC_TOLERANCE_DEFAULT);
    ecPID->enable();
    Serial.println("[OK] PID controllers initialized");
    
    // System ready
    systemStatus.initialized = true;
    systemStatus.uptime = millis();
    systemStatus.emergencyStop = false;
    
    Serial.println("\n=================================");
    Serial.println("   WATERNODE V5.0 READY!");
    Serial.println("=================================\n");
    
    delay(1000);
}

// =============================================================================
// MAIN LOOP
// =============================================================================

void loop() {
    unsigned long now = millis();
    
    // Update pump controller (high frequency)
    pumpController->update();
    
    // Read sensors (every 5 seconds)
    if (now - lastSensorRead >= SENSOR_READ_INTERVAL) {
        readSensors();
        lastSensorRead = now;
    }
    
    // PID control (every 30 seconds)
    if (now - lastPIDUpdate >= 30000) {
        runPIDControl();
        lastPIDUpdate = now;
    }
    
    // Display update (every 1 second)
    if (now - lastDisplay >= 1000) {
        displayStatus();
        lastDisplay = now;
    }
    
    // Small delay to prevent watchdog
    delay(10);
}

// =============================================================================
// SENSOR READING
// =============================================================================

void readSensors() {
    // Read temperature first (needed for pH/EC compensation)
    currentData.temperature = tempSensor->read();
    
    // Read pH and EC with temperature compensation
    currentData.phValue = phSensor->readWithTemp(currentData.temperature);
    currentData.phRaw = phSensor->getRawVoltage();
    
    currentData.ecValue = ecSensor->readWithTemp(currentData.temperature);
    currentData.ecRaw = ecSensor->getRawVoltage();
    currentData.tdsValue = ecSensor->getTDS();
    
    // Read float sensors
    floatSensors->update();
    currentData.floatState = floatSensors->getState();
    currentData.waterLevel = floatSensors->getEstimatedLevel();
    
    currentData.timestamp = millis();
    currentData.valid = true;
    
    if (DEBUG_SENSORS) {
        Serial.println("\n--- SENSOR READINGS ---");
        Serial.printf("pH: %.2f (%.3fV)\n", currentData.phValue, currentData.phRaw);
        Serial.printf("EC: %d µS/cm (%.3fV)\n", (int)currentData.ecValue, currentData.ecRaw);
        Serial.printf("TDS: %d ppm\n", (int)currentData.tdsValue);
        Serial.printf("Temp: %.1f°C\n", currentData.temperature);
        Serial.printf("Water Level: %.0f%%\n", currentData.waterLevel);
        Serial.println("----------------------");
    }
}

// =============================================================================
// PID CONTROL
// =============================================================================

void runPIDControl() {
    if (!currentData.valid) return;
    
    RecipePhase phase = recipeEngine->getCurrentPhase();
    
    // pH PID
    phPID->setTarget(phase.phTarget, PH_TOLERANCE_DEFAULT);
    float phOutput = phPID->compute(currentData.phValue);
    
    if (abs(phOutput) > 0.1) {
        dosingController->adjustPH(currentData.phValue, phase.phTarget);
        if (DEBUG_PUMPS) {
            Serial.printf("[PID] pH adjustment: %.2f -> %.2f\n", 
                         currentData.phValue, phase.phTarget);
        }
    }
    
    // EC PID
    ecPID->setTarget(phase.ecTarget, EC_TOLERANCE_DEFAULT);
    float ecOutput = ecPID->compute(currentData.ecValue);
    
    if (abs(ecOutput) > 0.1 && currentData.ecValue < phase.ecTarget) {
        dosingController->doseNutrients(currentData.ecValue, phase.ecTarget);
        if (DEBUG_PUMPS) {
            Serial.printf("[PID] EC adjustment: %d -> %d\n", 
                         (int)currentData.ecValue, (int)phase.ecTarget);
        }
    }
}

// =============================================================================
// DISPLAY STATUS
// =============================================================================

void displayStatus() {
    static int displayCounter = 0;
    displayCounter++;
    
    if (displayCounter % 10 == 0) {  // Every 10 seconds
        Serial.println("\n╔════════════════════════════════════════╗");
        Serial.println("║      WATERNODE V5.0 - STATUS          ║");
        Serial.println("╠════════════════════════════════════════╣");
        Serial.printf("║ pH:    %.2f  EC: %4d  Temp: %.1f°C ║\n", 
                     currentData.phValue, 
                     (int)currentData.ecValue, 
                     currentData.temperature);
        Serial.printf("║ Water Level: %3.0f%%  Uptime: %lu min ║\n",
                     currentData.waterLevel,
                     millis() / 60000);
        
        // Pump status
        bool anyRunning = false;
        for (int i = 0; i < NUM_PUMPS; i++) {
            if (pumpController->isPumpRunning(i)) {
                Serial.printf("║ Pump %d (%s): RUNNING           ║\n", 
                             i, PUMP_NAMES[i]);
                anyRunning = true;
            }
        }
        if (!anyRunning) {
            Serial.println("║ All Pumps: IDLE                       ║");
        }
        
        Serial.println("╚════════════════════════════════════════╝\n");
    }
}

// =============================================================================
// END OF MAIN
// =============================================================================
