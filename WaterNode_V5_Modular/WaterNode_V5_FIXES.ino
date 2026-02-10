/*
 * WaterNode V5.0 - FIXES Edition
 * 
 * CRITICAL FIXES APPLIED:
 * 1. ADS_CHANNEL defines in PHSensor.cpp and ECSensor.cpp
 * 2. DEBUG flags with #ifndef guards in Config.h
 * 3. All recipes use 5 phases (not 6)
 * 4. All multipliers properly cast to float
 * 
 * Date: 2025-10-30
 */

#include <Wire.h>
#include <Adafruit_ADS1X15.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#include "src/Config/Config.h"
#include "src/Config/Pins.h"
#include "src/Config/Types.h"
#include "src/Sensors/PHSensor.h"
#include "src/Sensors/ECSensor.h"
#include "src/Pumps/PumpController.h"
#include "src/Recipes/RecipeEngine.h"

// Hardware instances
Adafruit_ADS1115 ads;
OneWire oneWire(TEMP_SENSOR_PIN);
DallasTemperature tempSensors(&oneWire);

// System modules
PHSensor phSensor(&ads);
ECSensor ecSensor(&ads);
PumpController pumps;
RecipeEngine recipes;

// Timing
unsigned long lastSensorRead = 0;
unsigned long lastPumpUpdate = 0;

// Sensor data
SensorData data;

void setup() {
    Serial.begin(115200);
    Serial.println("\n\n=================================");
    Serial.println("  WaterNode V5.0 - FIXES");
    Serial.println("=================================");
    Serial.printf("Firmware: %s\n", FIRMWARE_VERSION);
    Serial.println();
    
    // Initialize I2C
    Wire.begin(I2C_SDA, I2C_SCL);
    Serial.println("[I2C] Initialized");
    
    // Initialize ADS1115
    if(!ads.begin(ADS1115_ADDRESS)) {
        Serial.println("[ADS1115] FAILED!");
        while(1);
    }
    ads.setGain(GAIN_ONE);  // ±4.096V range
    Serial.println("[ADS1115] OK");
    
    // Initialize temperature sensor
    tempSensors.begin();
    Serial.printf("[DS18B20] Found %d sensors\n", tempSensors.getDeviceCount());
    
    // Initialize modules
    phSensor.begin();
    ecSensor.begin();
    pumps.begin();
    recipes.begin();
    
    // Set default recipe
    recipes.setRecipe(BRAND_BIOBIZZ, STRENGTH_NORMAL);
    recipes.setGrowDay(1);
    
    Serial.println("\n✅ System Ready!\n");
    Serial.println("DEBUG Settings:");
    Serial.printf("  SERIAL:  %s\n", WN_DEBUG_SERIAL ? "ON" : "OFF");
    Serial.printf("  SENSORS: %s\n", WN_DEBUG_SENSORS ? "ON" : "OFF");
    Serial.printf("  PUMPS:   %s\n", WN_DEBUG_PUMPS ? "ON" : "OFF");
    Serial.printf("  RECIPES: %s\n", WN_DEBUG_RECIPES ? "ON" : "OFF");
    Serial.println();
}

void loop() {
    unsigned long now = millis();
    
    // Read sensors
    if(now - lastSensorRead >= SENSOR_READ_INTERVAL) {
        lastSensorRead = now;
        
        // Read temperature
        tempSensors.requestTemperatures();
        data.temperature = tempSensors.getTempCByIndex(0);
        
        // Read pH and EC
        data.phValue = phSensor.read();
        data.phVoltage = phSensor.readRaw();
        data.ecValue = ecSensor.read(data.temperature);
        data.ecVoltage = ecSensor.readRaw();
        data.tdsValue = ecSensor.getTDS(data.ecValue);
        data.timestamp = now;
        
        // Print dashboard
        printDashboard();
    }
    
    // Update pumps
    if(now - lastPumpUpdate >= PUMP_UPDATE_INTERVAL) {
        lastPumpUpdate = now;
        pumps.update();
    }
    
    delay(10);  // Small delay to prevent WDT
}

void printDashboard() {
    Serial.println("\n┌─────────────────────────────────────────┐");
    Serial.println("│       WaterNode V5.0 Dashboard          │");
    Serial.println("├─────────────────────────────────────────┤");
    Serial.printf("│ pH:    %.2f (%.3fV)                  │\n", data.phValue, data.phVoltage);
    Serial.printf("│ EC:    %.0f µS/cm (%.3fV)            │\n", data.ecValue, data.ecVoltage);
    Serial.printf("│ TDS:   %.0f ppm                       │\n", data.tdsValue);
    Serial.printf("│ Temp:  %.1f°C                        │\n", data.temperature);
    Serial.println("├─────────────────────────────────────────┤");
    Serial.printf("│ Recipe: %s                     │\n", "BioBizz");
    Serial.printf("│ Phase:  %s                  │\n", "Seedling");
    Serial.printf("│ Day:    %d                              │\n", recipes.getGrowDay());
    Serial.println("├─────────────────────────────────────────┤");
    Serial.printf("│ Targets:                                │\n");
    Serial.printf("│   pH:  %.1f ±%.1f                      │\n", 
        recipes.getPHTarget(), PH_TOLERANCE_DEFAULT);
    Serial.printf("│   EC:  %.0f ±%.0f µS/cm              │\n", 
        recipes.getECTarget(), EC_TOLERANCE_DEFAULT);
    Serial.println("└─────────────────────────────────────────┘");
    Serial.printf("Uptime: %lu s | Free Heap: %d KB\n\n", 
        millis()/1000, ESP.getFreeHeap()/1024);
}
