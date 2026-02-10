#ifndef CONFIG_H
#define CONFIG_H

// Firmware Version
#define FIRMWARE_VERSION "5.0.22-RDWC-FIXED"

// Debug Flags (can be overridden by platformio.ini build flags)
// Prefixed with WN_ to avoid conflicts with Adafruit libraries
#ifndef WN_DEBUG_SERIAL
#define WN_DEBUG_SERIAL true
#endif

#ifndef WN_DEBUG_SENSORS
#define WN_DEBUG_SENSORS true
#endif

#ifndef WN_DEBUG_PUMPS
#define WN_DEBUG_PUMPS true
#endif

#ifndef WN_DEBUG_RECIPES
#define WN_DEBUG_RECIPES true
#endif

#ifndef WN_DEBUG_LEARNING
#define WN_DEBUG_LEARNING false
#endif

#ifndef WN_DEBUG_STORAGE
#define WN_DEBUG_STORAGE true
#endif

#ifndef WN_DEBUG_NETWORK
#define WN_DEBUG_NETWORK false
#endif

#ifndef WN_DEBUG_RESERVOIR
#define WN_DEBUG_RESERVOIR true
#endif

#ifndef WN_DEBUG_AUTOFILL
#define WN_DEBUG_AUTOFILL true
#endif

#ifndef WN_DEBUG_DOSING
#define WN_DEBUG_DOSING true
#endif

// Timing Constants
#define SENSOR_READ_INTERVAL 5000      // Read sensors every 5s
#define PUMP_UPDATE_INTERVAL 100       // Check pumps every 100ms
#define PID_UPDATE_INTERVAL 30000      // PID adjust every 30s
#define DISPLAY_UPDATE_INTERVAL 1000   // Update display every 1s
#define LEARNING_UPDATE_INTERVAL 60000 // Learning update every 1 min

// Tank Configuration
#define TANK_MIN_VOLUME 10.0f
#define TANK_MAX_VOLUME 60.0f
#define TANK_LOW_LEVEL 20.0f
#define TANK_HIGH_LEVEL 55.0f

// pH Configuration
#define PH_MIN 4.0f
#define PH_MAX 8.0f
#define PH_TARGET_DEFAULT 6.0f
#define PH_TOLERANCE_DEFAULT 0.1f

// EC Configuration
#define EC_MIN 0.0f
#define EC_MAX 3000.0f
#define EC_TARGET_DEFAULT 1200.0f
#define EC_TOLERANCE_DEFAULT 50.0f

// Temperature Configuration
#define TEMP_MIN 10.0f
#define TEMP_MAX 40.0f
#define TEMP_OFFSET_DEFAULT 0.0f

// Safety Limits
#define MAX_DOSE_PER_OPERATION 100.0f   // ml
#define MAX_DAILY_DOSE_ML 2000.0f       // ml
#define MIN_TIME_BETWEEN_DOSES 300000   // 5 minutes in ms
#define PUMP_SAFETY_TIMEOUT 300000      // 5 minutes in ms

// PID Defaults
#define PID_KP_PH_DEFAULT 1.0f
#define PID_KI_PH_DEFAULT 0.1f
#define PID_KD_PH_DEFAULT 0.05f

#define PID_KP_EC_DEFAULT 1.0f
#define PID_KI_EC_DEFAULT 0.1f
#define PID_KD_EC_DEFAULT 0.05f

#endif // CONFIG_H