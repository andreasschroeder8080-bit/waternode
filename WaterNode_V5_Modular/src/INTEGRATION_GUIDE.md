# 🔌 Storage Integration Guide

**How to add persistent storage to WaterNode V5.0**

---

## 📋 Overview

This guide shows you exactly how to integrate the Storage module into your existing WaterNode code. Follow these steps in order.

---

## Step 1: Add Storage to Config.h

Add the debug flag for storage (if not already there):

```cpp
// In src/Config/Config.h

// Debug flags
#ifndef WN_DEBUG_STORAGE
#define WN_DEBUG_STORAGE true  // Enable storage debug output
#endif
```

---

## Step 2: Update PHSensor Class

### PHSensor.h Changes

```cpp
// Add at top of file
#include "../Storage/StorageManager.h"

class PHSensor {
private:
    // ... existing members ...
    
    StorageManager* storage = nullptr;  // ADD THIS

public:
    // ... existing methods ...
    
    // ADD THESE NEW METHODS:
    
    /**
     * Attach storage manager for persistent calibration
     */
    void attachStorage(StorageManager* storagePtr) {
        storage = storagePtr;
    }
    
    /**
     * Load calibration from storage
     */
    bool loadCalibrationFromStorage() {
        if (storage == nullptr) return false;
        
        PHCalibrationData cal;
        if (storage->loadPHCalibration(cal)) {
            voltage_pH4 = cal.voltage_pH4;
            voltage_pH7 = cal.voltage_pH7;
            isCalibrated = cal.isCalibrated;
            
#ifdef WN_DEBUG_SENSORS
            Serial.println("[PHSensor] Calibration loaded from storage");
            Serial.printf("  pH 4.0: %.3fV\n", voltage_pH4);
            Serial.printf("  pH 7.0: %.3fV\n", voltage_pH7);
#endif
            return true;
        }
        return false;
    }
    
    /**
     * Save calibration to storage
     */
    bool saveCalibrationToStorage() {
        if (storage == nullptr) return false;
        
        PHCalibrationData cal;
        cal.voltage_pH4 = voltage_pH4;
        cal.voltage_pH7 = voltage_pH7;
        cal.isCalibrated = isCalibrated;
        cal.timestamp = millis() / 1000;
        
        bool success = storage->savePHCalibration(cal);
        
#ifdef WN_DEBUG_SENSORS
        if (success) {
            Serial.println("[PHSensor] Calibration saved to storage");
        } else {
            Serial.println("[PHSensor] Failed to save calibration");
        }
#endif
        
        return success;
    }
};
```

### PHSensor.cpp Changes

Update the `calibrate()` method to auto-save:

```cpp
bool PHSensor::calibrate(float pH, float voltage) {
    // ... existing calibration code ...
    
    // ADD THIS AT THE END:
    saveCalibrationToStorage();
    
    return true;
}
```

---

## Step 3: Update ECSensor Class

### ECSensor.h Changes

```cpp
// Add at top
#include "../Storage/StorageManager.h"

class ECSensor {
private:
    // ... existing members ...
    
    StorageManager* storage = nullptr;  // ADD THIS

public:
    // ADD THESE NEW METHODS:
    
    void attachStorage(StorageManager* storagePtr) {
        storage = storagePtr;
    }
    
    bool loadCalibrationFromStorage() {
        if (storage == nullptr) return false;
        
        ECCalibrationData cal;
        if (storage->loadECCalibration(cal)) {
            voltage_1413 = cal.voltage_1413;
            voltage_12880 = cal.voltage_12880;
            isCalibrated = cal.isCalibrated;
            
#ifdef WN_DEBUG_SENSORS
            Serial.println("[ECSensor] Calibration loaded from storage");
            Serial.printf("  1413 µS/cm:  %.3fV\n", voltage_1413);
            Serial.printf("  12880 µS/cm: %.3fV\n", voltage_12880);
#endif
            return true;
        }
        return false;
    }
    
    bool saveCalibrationToStorage() {
        if (storage == nullptr) return false;
        
        ECCalibrationData cal;
        cal.voltage_1413 = voltage_1413;
        cal.voltage_12880 = voltage_12880;
        cal.isCalibrated = isCalibrated;
        cal.timestamp = millis() / 1000;
        
        return storage->saveECCalibration(cal);
    }
};
```

### ECSensor.cpp Changes

```cpp
bool ECSensor::calibrate(uint16_t ecValue, float voltage) {
    // ... existing calibration code ...
    
    // ADD THIS AT THE END:
    saveCalibrationToStorage();
    
    return true;
}
```

---

## Step 4: Update TempSensor Class

### TempSensor.h Changes

```cpp
#include "../Storage/StorageManager.h"

class TempSensor {
private:
    StorageManager* storage = nullptr;  // ADD THIS

public:
    void attachStorage(StorageManager* storagePtr) {
        storage = storagePtr;
    }
    
    bool loadCalibrationFromStorage() {
        if (storage == nullptr) return false;
        
        TempCalibrationData cal;
        if (storage->loadTempCalibration(cal)) {
            offset = cal.offset;
            
#ifdef WN_DEBUG_SENSORS
            Serial.printf("[TempSensor] Offset loaded: %.2f°C\n", offset);
#endif
            return true;
        }
        return false;
    }
    
    bool saveCalibrationToStorage() {
        if (storage == nullptr) return false;
        
        TempCalibrationData cal;
        cal.offset = offset;
        cal.isCalibrated = true;
        cal.timestamp = millis() / 1000;
        
        return storage->saveTempCalibration(cal);
    }
    
    void setOffset(float newOffset) {
        offset = newOffset;
        saveCalibrationToStorage();  // Auto-save when changed
    }
};
```

---

## Step 5: Update PumpController Class

### PumpController.h Changes

```cpp
#include "../Storage/StorageManager.h"

class PumpController {
private:
    StorageManager* storage = nullptr;  // ADD THIS

public:
    void attachStorage(StorageManager* storagePtr) {
        storage = storagePtr;
        loadAllCalibrationsFromStorage();
    }
    
    bool loadAllCalibrationsFromStorage() {
        if (storage == nullptr) return false;
        
        bool anyLoaded = false;
        for (uint8_t i = 0; i < 8; i++) {
            PumpCalibrationData cal;
            if (storage->loadPumpCalibration(i, cal)) {
                pumps[i].flowRate = cal.flowRate;
                pumps[i].totalRuntime = cal.totalRuntime;
                pumps[i].totalDoses = cal.totalDoses;
                pumps[i].isCalibrated = cal.isCalibrated;
                anyLoaded = true;
            }
        }
        
#ifdef WN_DEBUG_PUMPS
        if (anyLoaded) {
            Serial.println("[PumpController] Calibrations loaded from storage");
        }
#endif
        
        return anyLoaded;
    }
    
    bool savePumpCalibrationToStorage(uint8_t pumpIndex) {
        if (storage == nullptr || pumpIndex >= 8) return false;
        
        PumpCalibrationData cal;
        cal.flowRate = pumps[pumpIndex].flowRate;
        cal.totalRuntime = pumps[pumpIndex].totalRuntime;
        cal.totalDoses = pumps[pumpIndex].totalDoses;
        cal.isCalibrated = pumps[pumpIndex].isCalibrated;
        
        return storage->savePumpCalibration(pumpIndex, cal);
    }
    
    bool saveAllCalibrationsToStorage() {
        if (storage == nullptr) return false;
        
        bool success = true;
        for (uint8_t i = 0; i < 8; i++) {
            success &= savePumpCalibrationToStorage(i);
        }
        return success;
    }
};
```

### PumpController.cpp Changes

```cpp
bool PumpController::calibrate(uint8_t pumpIndex, float mlPerSecond) {
    // ... existing calibration code ...
    
    // ADD THIS AT THE END:
    savePumpCalibrationToStorage(pumpIndex);
    
    return true;
}

void PumpController::updatePumpStats(uint8_t pumpIndex, uint32_t runtime) {
    // ... existing stats update ...
    
    // Periodically save stats (every 100 doses to reduce flash wear)
    if (pumps[pumpIndex].totalDoses % 100 == 0) {
        savePumpCalibrationToStorage(pumpIndex);
    }
}
```

---

## Step 6: Update main.cpp

### Add Global Storage Object

```cpp
// At top of main.cpp
#include "Storage/StorageManager.h"

// Global objects
StorageManager storage;  // ADD THIS
PHSensor phSensor;
ECSensor ecSensor;
TempSensor tempSensor;
PumpController pumps;
RecipeEngine recipes;
```

### Update setup() Function

```cpp
void setup() {
    Serial.begin(115200);
    delay(100);
    
    Serial.println("=================================");
    Serial.println("  WaterNode V5.0 - Storage Ready");
    Serial.println("=================================");
    Serial.println("Firmware: " FIRMWARE_VERSION);
    Serial.println();
    
    // ===== INITIALIZE STORAGE FIRST =====
    Serial.print("[Storage] Initializing... ");
    if (!storage.begin()) {
        Serial.println("FAILED!");
        Serial.println("ERROR: Cannot continue without storage");
        while(1) { delay(1000); }  // Halt
    }
    Serial.println("OK");
    
    // Check if first boot
    if (storage.isFirstBoot()) {
        Serial.println("\n╔════════════════════════════════════╗");
        Serial.println("║      FIRST BOOT DETECTED          ║");
        Serial.println("║  Welcome to WaterNode V5.0!       ║");
        Serial.println("║  Please calibrate all sensors.    ║");
        Serial.println("╚════════════════════════════════════╝\n");
        
        storage.setFirstBootComplete();
    } else {
        Serial.println("[Storage] Loading saved data...");
        storage.printStatus();
    }
    
    // Initialize I2C and ADS1115
    Serial.print("[I2C] Initializing... ");
    Wire.begin(I2C_SDA, I2C_SCL);
    ads.begin();
    ads.setGain(GAIN_ONE);
    Serial.println("OK");
    
    // Initialize temperature sensor
    Serial.print("[DS18B20] Searching... ");
    sensors.begin();
    uint8_t deviceCount = sensors.getDeviceCount();
    Serial.print("Found ");
    Serial.print(deviceCount);
    Serial.println(" sensor(s)");
    
    // Initialize sensor objects
    Serial.print("[PHSensor] Initializing... ");
    phSensor.begin(&ads);
    phSensor.attachStorage(&storage);  // ADD THIS
    phSensor.loadCalibrationFromStorage();  // ADD THIS
    Serial.println("OK");
    
    Serial.print("[ECSensor] Initializing... ");
    ecSensor.begin(&ads);
    ecSensor.attachStorage(&storage);  // ADD THIS
    ecSensor.loadCalibrationFromStorage();  // ADD THIS
    Serial.println("OK");
    
    Serial.print("[TempSensor] Initializing... ");
    tempSensor.begin(&sensors);
    tempSensor.attachStorage(&storage);  // ADD THIS
    tempSensor.loadCalibrationFromStorage();  // ADD THIS
    Serial.println("OK");
    
    // Initialize pumps
    Serial.print("[PumpController] Initializing... ");
    pumps.begin();
    pumps.attachStorage(&storage);  // ADD THIS - also loads calibrations
    Serial.println("OK");
    
    // Initialize recipe engine
    Serial.print("[RecipeEngine] Initializing... ");
    recipes.begin();
    
    // Load saved recipe
    RecipeStorageData savedRecipe;
    if (storage.loadRecipe(savedRecipe)) {
        recipes.setRecipe(savedRecipe.brand, savedRecipe.strength);
        recipes.setPhase(savedRecipe.phase);
        recipes.setDay(savedRecipe.currentDay);
        Serial.println("OK (Loaded from storage)");
    } else {
        // Use defaults
        recipes.setRecipe(BRAND_BIOBIZZ, STRENGTH_NORMAL);
        Serial.println("OK (Using defaults)");
    }
    
    // ... rest of setup ...
    
    Serial.println("\n✅ System Ready!\n");
}
```

### Add Periodic Storage Saves in loop()

```cpp
void loop() {
    static unsigned long lastUpdate = 0;
    static unsigned long lastStatsSave = 0;
    
    // ... existing sensor reads and control logic ...
    
    // Save statistics every hour (to reduce flash wear)
    if (millis() - lastStatsSave > 3600000) {  // 1 hour
        storage.saveTotalUptime(millis() / 1000);
        
        // Count total doses from all pumps
        uint32_t totalDoses = 0;
        for (uint8_t i = 0; i < 8; i++) {
            // totalDoses += pumps.getTotalDoses(i);  // Add getter if needed
        }
        storage.saveTotalDoses(totalDoses);
        
        lastStatsSave = millis();
        
#ifdef WN_DEBUG_STORAGE
        Serial.println("[Storage] Statistics saved");
#endif
    }
}
```

---

## Step 7: Add Serial Commands (Optional)

Add these commands for easy testing via Serial:

```cpp
void handleSerialCommands() {
    if (!Serial.available()) return;
    
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    
    if (cmd == "storage.status") {
        storage.printStatus();
    }
    else if (cmd == "storage.reset") {
        Serial.println("Factory reset - are you sure? Type 'yes' to confirm:");
        while (!Serial.available()) delay(10);
        String confirm = Serial.readStringUntil('\n');
        if (confirm == "yes") {
            storage.factoryReset();
            Serial.println("✓ Factory reset complete. Rebooting...");
            delay(1000);
            ESP.restart();
        }
    }
    else if (cmd == "cal.save") {
        phSensor.saveCalibrationToStorage();
        ecSensor.saveCalibrationToStorage();
        tempSensor.saveCalibrationToStorage();
        pumps.saveAllCalibrationsToStorage();
        Serial.println("✓ All calibrations saved");
    }
    else if (cmd == "cal.load") {
        phSensor.loadCalibrationFromStorage();
        ecSensor.loadCalibrationFromStorage();
        tempSensor.loadCalibrationFromStorage();
        pumps.loadAllCalibrationsFromStorage();
        Serial.println("✓ All calibrations loaded");
    }
}

void loop() {
    handleSerialCommands();
    // ... rest of loop ...
}
```

---

## Step 8: Testing Checklist

After integration, test these features:

### First Boot Test
1. Upload firmware
2. Check Serial for "FIRST BOOT DETECTED"
3. Verify storage.printStatus() shows no calibrations

### Calibration Persistence Test
1. Calibrate pH sensor (e.g., `phSensor.calibrate(7.0, 1.65)`)
2. Check Serial for "saved to storage"
3. Reset ESP32 (power cycle)
4. Check Serial for "loaded from storage"
5. Verify calibration values match

### Factory Reset Test
1. Send `storage.reset` via Serial
2. Confirm with `yes`
3. After reboot, verify all data cleared

### Long-term Test
1. Let system run for multiple power cycles
2. Verify calibrations persist
3. Check statistics accumulate correctly

---

## 📊 Verification Commands

Open Serial Monitor and try these:

```
storage.status      - Show all stored data
storage.reset       - Factory reset (requires confirmation)
cal.save            - Save all calibrations
cal.load            - Load all calibrations
```

---

## ⚠️ Important Notes

1. **Flash Wear**: Don't save data on every loop! Save:
   - Calibrations: On change only
   - Statistics: Hourly maximum
   - Settings: On user change only

2. **Error Handling**: Always check return values:
   ```cpp
   if (!storage.savePHCalibration(cal)) {
       Serial.println("Failed to save calibration!");
   }
   ```

3. **Power Loss**: NVS is safe even during write operations

4. **First Boot**: Always check `isFirstBoot()` to set defaults

---

## ✅ Integration Complete!

After following these steps, your WaterNode will have:
- ✅ Persistent calibration data
- ✅ Saved recipes and settings
- ✅ Statistics tracking
- ✅ Power-cycle safe operation
- ✅ Factory reset capability

**Your calibrations will now survive power cycles!** 🎉
