# 🌊 RDWC Reservoir Manager - Integration Guide

**Complete integration of intelligent reservoir management for RDWC systems**

---

## 📋 Overview

The ReservoirManager adds RDWC-specific intelligence:
- ✅ Manual reservoir volume configuration
- ✅ Automatic dilution compensation
- ✅ Mixing delays between doses
- ✅ Water consumption tracking
- ✅ Predictive refill warnings

---

## 🚀 Step 1: Add to Config.h

Add the debug flag:

```cpp
// In src/Config/Config.h

// Debug flags
#ifndef WN_DEBUG_RESERVOIR
#define WN_DEBUG_RESERVOIR true  // Enable reservoir debug output
#endif

// RDWC Configuration
#define DEFAULT_RESERVOIR_VOLUME 60.0f      // Liters
#define DEFAULT_MIXING_DELAY 60000          // 60 seconds between doses
#define DEFAULT_REFILL_THRESHOLD 0.33f      // Refill at 33%
```

---

## 🚀 Step 2: Update DosingController

### DosingController.h Changes

Add reservoir awareness to dosing:

```cpp
#include "../Reservoir/ReservoirManager.h"

class DosingController {
private:
    PumpController* pumps = nullptr;
    ReservoirManager* reservoir = nullptr;  // ADD THIS
    
public:
    /**
     * Attach reservoir manager for intelligent dosing
     */
    void attachReservoir(ReservoirManager* reservoirPtr) {
        reservoir = reservoirPtr;
    }
    
    /**
     * Dose nutrients with reservoir-aware calculations
     * @param currentEC Current EC reading
     * @param targetEC Target EC
     * @param currentPH Current pH reading
     * @param targetPH Target pH
     * @return true if dosing was performed
     */
    bool doseSmartRDWC(float currentEC, float targetEC, 
                       float currentPH, float targetPH) {
        
        // Check if mixing is complete
        if (reservoir != nullptr && !reservoir->isMixingComplete()) {
#ifdef WN_DEBUG_PUMPS
            Serial.printf("[DosingController] Waiting for mixing: %lu s\n",
                          reservoir->getRemainingMixTime() / 1000);
#endif
            return false;
        }
        
        bool dosed = false;
        
        // Dose EC if needed
        if (abs(currentEC - targetEC) > EC_TOLERANCE) {
            if (doseEC(currentEC, targetEC)) {
                dosed = true;
            }
        }
        
        // Dose pH if needed
        if (abs(currentPH - targetPH) > PH_TOLERANCE) {
            if (dosePH(currentPH, targetPH)) {
                dosed = true;
            }
        }
        
        // Mark dosing event for mix delay
        if (dosed && reservoir != nullptr) {
            reservoir->markDosingEvent();
        }
        
        return dosed;
    }
    
    /**
     * Calculate nutrient dose taking reservoir volume into account
     */
    float calculateNutrientDose(float currentEC, float targetEC) {
        if (reservoir == nullptr) {
            // Fallback to simple calculation
            return (targetEC - currentEC) * 0.1f; // Simple ml estimate
        }
        
        // Use reservoir for accurate calculation
        // Nutrient strength: approx 1000 µS/cm per 1ml in 1L
        float nutrientStrength = 1000.0f;
        return reservoir->calculateNutrientAmount(currentEC, targetEC, nutrientStrength);
    }
    
    /**
     * Handle water top-off detected by float sensors
     * @param waterAdded Liters added
     * @param currentEC EC after water addition
     * @param currentPH pH after water addition
     */
    void onWaterTopOff(float waterAdded, float currentEC, float currentPH) {
        if (reservoir != nullptr) {
            reservoir->onWaterAdded(waterAdded, currentEC, currentPH);
            
#ifdef WN_DEBUG_PUMPS
            Serial.printf("[DosingController] Water added: %.2fL\n", waterAdded);
            Serial.printf("  EC compensation: %.0f µS/cm needed\n", 
                          reservoir->predictECAfterDilution(waterAdded, currentEC));
#endif
        }
    }
};
```

---

## 🚀 Step 3: Update main.cpp

### Add Global Objects

```cpp
// In main.cpp

#include "Reservoir/ReservoirManager.h"

// Global objects
ReservoirManager reservoir;  // ADD THIS
PHSensor phSensor;
ECSensor ecSensor;
FloatSensors floatSensors;
PumpController pumps;
DosingController dosing;
```

### Update setup()

```cpp
void setup() {
    Serial.begin(115200);
    delay(100);
    
    Serial.println("=================================");
    Serial.println("  WaterNode V5.0 - RDWC System");
    Serial.println("=================================");
    
    // ... storage initialization ...
    
    // Initialize I2C and sensors
    Wire.begin(I2C_SDA, I2C_SCL);
    ads.begin();
    sensors.begin();
    
    // Initialize float sensors FIRST
    Serial.print("[FloatSensors] Initializing... ");
    floatSensors.begin();
    Serial.println("OK");
    
    // Initialize reservoir manager
    Serial.print("[ReservoirManager] Initializing... ");
    reservoir.begin();
    
    // Load reservoir settings from storage if available
    SystemSettingsData settings;
    if (storage.loadSystemSettings(settings)) {
        reservoir.setReservoirVolume(settings.tankVolume);
    } else {
        reservoir.setReservoirVolume(DEFAULT_RESERVOIR_VOLUME);
    }
    
    // Configure mixing delay
    reservoir.setMixingDelay(DEFAULT_MIXING_DELAY);
    reservoir.setRefillThreshold(DEFAULT_REFILL_THRESHOLD);
    
    Serial.println("OK");
    
    // Initialize sensors
    phSensor.begin(&ads);
    phSensor.attachStorage(&storage);
    phSensor.loadCalibrationFromStorage();
    
    ecSensor.begin(&ads);
    ecSensor.attachStorage(&storage);
    ecSensor.loadCalibrationFromStorage();
    
    tempSensor.begin(&sensors);
    tempSensor.attachStorage(&storage);
    tempSensor.loadCalibrationFromStorage();
    
    // Initialize pumps and dosing
    pumps.begin();
    pumps.attachStorage(&storage);
    
    dosing.begin(&pumps);
    dosing.attachReservoir(&reservoir);  // IMPORTANT!
    
    // Print initial reservoir status
    reservoir.printStatus();
    
    Serial.println("\n✅ RDWC System Ready!\n");
}
```

### Update loop()

```cpp
void loop() {
    static unsigned long lastSensorRead = 0;
    static unsigned long lastDosingCheck = 0;
    static unsigned long lastStatsReset = 0;
    static FloatState lastFloatState = FLOAT_UNKNOWN;
    
    unsigned long now = millis();
    
    // Update reservoir state (fast, every loop)
    FloatState currentFloatState = floatSensors.getState();
    reservoir.update(currentFloatState);
    
    // Detect water addition
    if (currentFloatState != lastFloatState) {
        if (currentFloatState > lastFloatState) {
            // Water was added
            float estimatedAdded = 0.0f;
            
            // Estimate based on float level change
            if (lastFloatState == FLOAT_LOW && currentFloatState == FLOAT_MEDIUM) {
                estimatedAdded = 15.0f; // Approximate
            } else if (lastFloatState == FLOAT_MEDIUM && currentFloatState == FLOAT_HIGH) {
                estimatedAdded = 20.0f; // Approximate
            }
            
            if (estimatedAdded > 0.0f) {
                // Read current sensors AFTER water addition
                float currentEC = ecSensor.readEC(tempSensor.getTemperature());
                float currentPH = phSensor.readPH();
                
                dosing.onWaterTopOff(estimatedAdded, currentEC, currentPH);
            }
        }
        
        lastFloatState = currentFloatState;
    }
    
    // Read sensors
    if (now - lastSensorRead >= SENSOR_READ_INTERVAL) {
        float temp = tempSensor.getTemperature();
        float ph = phSensor.readPH();
        float ec = ecSensor.readEC(temp);
        float tds = ecSensor.getTDS();
        
        lastSensorRead = now;
    }
    
    // Dosing logic (RDWC-aware)
    if (now - lastDosingCheck >= PID_UPDATE_INTERVAL) {
        float currentPH = phSensor.getFilteredPH();
        float currentEC = ecSensor.getFilteredEC();
        
        // Get targets from recipe
        float targetPH = recipes.getCurrentPHTarget();
        float targetEC = recipes.getCurrentECTarget();
        
        // Use smart RDWC dosing
        if (dosing.doseSmartRDWC(currentEC, targetEC, currentPH, targetPH)) {
            Serial.println("[RDWC] Dosing performed - waiting for mixing...");
        }
        
        lastDosingCheck = now;
    }
    
    // Reset daily statistics at midnight (or every 24h)
    if (now - lastStatsReset >= 86400000) {  // 24 hours
        reservoir.resetDailyStats();
        lastStatsReset = now;
        
        // Save statistics to storage
        storage.saveTotalUptime(millis() / 1000);
    }
    
    // Check for refill warning
    if (reservoir.needsRefill()) {
        static unsigned long lastWarning = 0;
        if (now - lastWarning >= 300000) {  // Every 5 minutes
            Serial.println("⚠️ RESERVOIR NEEDS REFILL!");
            reservoir.printStatus();
            lastWarning = now;
        }
    }
}
```

---

## 🚀 Step 4: Serial Commands

Add these commands for manual control:

```cpp
void handleSerialCommands() {
    if (!Serial.available()) return;
    
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    
    if (cmd.startsWith("res.volume ")) {
        // Set reservoir volume: res.volume 60
        float volume = cmd.substring(11).toFloat();
        reservoir.setReservoirVolume(volume);
        Serial.printf("✓ Reservoir volume set to %.1fL\n", volume);
    }
    else if (cmd.startsWith("res.current ")) {
        // Set current volume: res.current 45
        float volume = cmd.substring(12).toFloat();
        reservoir.setCurrentVolume(volume);
        Serial.printf("✓ Current volume set to %.1fL\n", volume);
    }
    else if (cmd.startsWith("res.mixtime ")) {
        // Set mixing delay: res.mixtime 120
        uint32_t seconds = cmd.substring(12).toInt();
        reservoir.setMixingDelay(seconds * 1000);
        Serial.printf("✓ Mix delay set to %lu seconds\n", seconds);
    }
    else if (cmd == "res.status") {
        reservoir.printStatus();
    }
    else if (cmd == "res.reset") {
        reservoir.resetDailyStats();
        Serial.println("✓ Daily statistics reset");
    }
    else if (cmd.startsWith("res.added ")) {
        // Manually log water addition: res.added 10
        float liters = cmd.substring(10).toFloat();
        float ec = ecSensor.getFilteredEC();
        float ph = phSensor.getFilteredPH();
        reservoir.onWaterAdded(liters, ec, ph);
        Serial.printf("✓ Logged %.1fL water addition\n", liters);
    }
}

void loop() {
    handleSerialCommands();
    // ... rest of loop ...
}
```

---

## 🧪 Testing Procedure

### 1. Initial Setup

```
# Set your reservoir size
res.volume 60

# Set current fill level (use measuring tape or weight)
res.current 45

# Check status
res.status
```

### 2. Test Water Detection

1. Add water manually to reservoir
2. Watch float sensors trigger
3. Check Serial for dilution calculation
4. Verify volume updated

### 3. Test Mixing Delay

```
# Set short delay for testing
res.mixtime 30

# Trigger dosing
# Watch for "Waiting for mixing" messages
# Verify 30 second delay between doses
```

### 4. Test Consumption Tracking

1. Let system run for 24 hours
2. Check daily statistics: `res.status`
3. Verify water consumption rate
4. Check "time until empty" prediction

### 5. Test Dilution Compensation

Before water addition:
- EC: 1200 µS/cm
- Volume: 40L

Add 10L water:
- Expected EC: ~1000 µS/cm (dilution)
- System should auto-compensate

---

## 📊 Example Serial Output

```
╔══════════════════════════════════════╗
║      RESERVOIR STATUS (RDWC)        ║
╠══════════════════════════════════════╣
║ Volume:     45.0 / 60.0 L (75%)    
║ State:      NORMAL                    
╠──────────────────────────────────────╣
║ LOW float:  15.0 L
║ MED float:  30.0 L
║ HIGH float: 50.0 L
╠──────────────────────────────────────╣
║ Mixing:     ✓ Complete (ready)
║ Mix delay:  60 seconds
╠──────────────────────────────────────╣
║ Last Top-Off:
║   Age:      15 min ago
║   Added:    10.00 L
║   EC:       1200 → 1050 µS/cm
║   pH:       6.20 → 6.35
╠──────────────────────────────────────╣
║ Today's Statistics:
║   Water:    25.5 L (43% consumed)
║   Top-offs: 3 times
║   Doses:    12 times
║   Avg EC:   1180 µS/cm
║   Avg pH:   6.15
║   Rate:     28.3 L/day
║   Empty in: 38.2 hours
╠──────────────────────────────────────╣
║ ✓ No refill needed (>33%)         
╚══════════════════════════════════════╝
```

---

## 🎯 RDWC Best Practices

### Mixing Delays
- **Recommended:** 60-120 seconds between doses
- **Why:** RDWC takes time to circulate and mix
- **Adjust:** Based on your pump flow rate

### Volume Calibration
1. Measure actual volume with scale or marks
2. Use `res.current XX` to set accurate volume
3. Float sensors auto-calibrate from this point

### Water Addition
- **Manual logging:** `res.added 10` after top-off
- **Auto-detection:** Works if float sensors change
- **Best practice:** Log manually for accuracy

### Daily Monitoring
- Check `res.status` daily
- Monitor consumption rate (should be consistent)
- Refill before hitting LOW threshold

---

## ⚠️ Important Notes

### Dilution Effect
When adding water:
- EC drops proportionally
- pH may shift toward tap water pH
- System compensates automatically
- Wait for mixing before reading sensors

### Consumption Tracking
- Needs 24h for accurate rate calculation
- Rate should be steady (sudden changes = problem)
- High consumption = plants drinking well
- Low consumption = check roots/temperature

### Float Sensor Accuracy
- Float sensors give approximate volume
- Use `res.current` for precise calibration
- Volume estimates improve over time

---

## 🐛 Troubleshooting

**Volume not tracking correctly:**
- Manually set with `res.current XX`
- Check float sensor wiring
- Verify float positions

**Dosing too frequent:**
- Increase mixing delay: `res.mixtime 120`
- Check if sensors are stable
- Verify EC/pH tolerance settings

**Water consumption seems wrong:**
- Reset stats: `res.reset`
- Check for leaks in system
- Verify float sensors working

**"Waiting for mixing" every time:**
- Check mixing delay setting
- Verify system clock (millis())
- Restart ESP32 if stuck

---

## ✅ Integration Complete!

Your RDWC system now has:
- ✅ Intelligent reservoir management
- ✅ Dilution compensation
- ✅ Mixing delays
- ✅ Consumption tracking
- ✅ Predictive warnings

**Next step:** Add ratio-based nutrient dosing! 🚀
