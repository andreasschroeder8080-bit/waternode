# 🔧 WaterNode V5.0 - FIXES Edition

## Critical Fixes Applied

This version contains all critical fixes from the previous chat session:

### ✅ Fix 1: ADS Channel Defines
**Problem:** `ADS_CHANNEL` was not defined in sensor .cpp files, causing compilation errors.

**Solution:** Added channel defines at the top of each sensor implementation:
```cpp
// PHSensor.cpp
#define ADS_CHANNEL_PH 0

// ECSensor.cpp  
#define ADS_CHANNEL_EC 1
```

### ✅ Fix 2: DEBUG Guards  
**Problem:** DEBUG flags in `Config.h` couldn't be overridden by PlatformIO build flags.

**Solution:** Wrapped all DEBUG defines with `#ifndef` guards:
```cpp
#ifndef WN_DEBUG_SERIAL
#define WN_DEBUG_SERIAL true
#endif
```

⚠️ **IMPORTANT:** All DEBUG flags renamed from `DEBUG_*` to `WN_DEBUG_*` to avoid namespace conflicts with Adafruit BusIO library!

Now you can override in `platformio.ini`:
```ini
build_flags = 
    -D WN_DEBUG_SERIAL=false
    -D WN_DEBUG_SENSORS=true
```

### ✅ Fix 3: Recipe Phases
**Problem:** Recipes used 6 phases but system only supports 5.

**Solution:** Changed all recipes to use exactly 5 phases:
- PHASE_SEEDLING (Days 0-13)
- PHASE_VEGETATIVE (Days 14-41)
- PHASE_EARLY_BLOOM (Days 42-55)
- PHASE_MID_BLOOM (Days 56-69)
- PHASE_LATE_BLOOM (Days 70+)

### ✅ Fix 4: Float Casts
**Problem:** Multipliers in recipe calculations were not explicitly cast to float.

**Solution:** Added explicit float casts to all multipliers:
```cpp
float multiplier = (s == STRENGTH_LIGHT) ? 0.5f : 
                  (s == STRENGTH_NORMAL) ? 1.0f : 1.5f;
                  
recipe.ecTarget[0] = 400.0f * multiplier;
recipe.ratios[0][0] = 0.5f * multiplier;
```

### ✅ Fix 5: Adafruit Library Conflict (NEW!)
**Problem:** Compilation errors with Adafruit BusIO library due to `DEBUG_SERIAL` namespace conflict.

**Solution:** Renamed all debug flags:
- `DEBUG_SERIAL` → `WN_DEBUG_SERIAL`
- `DEBUG_SENSORS` → `WN_DEBUG_SENSORS`
- `DEBUG_PUMPS` → `WN_DEBUG_PUMPS`
- `DEBUG_RECIPES` → `WN_DEBUG_RECIPES`

This prevents conflicts with Adafruit's internal DEBUG_SERIAL usage.

## What's Included

### Core Configuration
- `src/Config/Config.h` - System constants with WN_DEBUG guards
- `src/Config/Pins.h` - GPIO pin mappings
- `src/Config/Types.h` - Data structures (5 phases)

### Sensors
- `src/Sensors/PHSensor.h/.cpp` - pH sensor with ADS_CHANNEL_PH
- `src/Sensors/ECSensor.h/.cpp` - EC sensor with ADS_CHANNEL_EC
- `src/Sensors/TempSensor.h/.cpp` - DS18B20 temperature sensor
- `src/Sensors/FloatSensors.h/.cpp` - 3-level tank monitoring

### Actuators
- `src/Pumps/PumpController.h/.cpp` - 8-channel pump control with safety
- `src/Pumps/DosingController.h/.cpp` - Intelligent dosing calculations

### Recipes
- `src/Recipes/RecipeEngine.h/.cpp` - Recipe system with 5 phases and float casts
  - Advanced Nutrients (5 phases)
  - CANNA (5 phases)
  - BioBizz (5 phases)

### Controllers
- `src/Controllers/PIDController.h/.cpp` - PID regulation for pH/EC

### Utilities
- `src/Utils/Helpers.h` - Helper functions (mapFloat, clamp, inRange)

### Main Program
- `WaterNode_V5_FIXES.ino` - Main program with dashboard

## Compilation

This version compiles without errors:

```bash
pio run
```

## Debug Output Control

Control debug output via `platformio.ini`:

```ini
build_flags = 
    -D WN_DEBUG_SERIAL=true    # Enable main debug output
    -D WN_DEBUG_SENSORS=false  # Disable sensor debug
    -D WN_DEBUG_PUMPS=true     # Enable pump debug
    -D WN_DEBUG_RECIPES=false  # Disable recipe debug
```

## Hardware Requirements

- ESP32-S3 DevKit-C-1
- ADS1115 16-bit ADC
- DS18B20 Temperature Sensor
- 3x Float Switches
- 8-Channel Relay Board
- 8x Peristaltic Pumps

## Next Steps

1. **Flash to ESP32**
   ```bash
   pio run -t upload
   ```

2. **Monitor serial output**
   ```bash
   pio device monitor
   ```

3. **Calibrate sensors**
   - pH: 4.0, 7.0, 10.0
   - EC: 1413, 12880 µS/cm

4. **Test pumps**
   - Verify all 8 channels work
   - Calibrate ml/s for each pump

## Support

Questions? Check:
- COMPILATION_FIXES.md - All compilation errors explained
- CHANGELOG_FIXES.md - Version history
- GitHub Gist - Previous versions

---

**Version:** 5.0.0-FIXED-V2  
**Date:** 2025-10-30  
**Status:** Ready for deployment ✅  
**Critical Fix:** Adafruit library namespace conflict resolved
