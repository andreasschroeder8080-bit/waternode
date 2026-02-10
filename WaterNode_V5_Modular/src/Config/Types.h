#ifndef TYPES_H
#define TYPES_H

#include <Arduino.h>

// ============= Recipe Types =============

// Nutrient brands (using enum class for type safety)
enum class RecipeBrand {
    BIOBIZZ = 0,
    ADVANCED_NUTRIENTS = 1,
    CANNA = 2,
    CUSTOM = 3
};

// Aliases for compatibility
using NutrientBrand = RecipeBrand;

// Recipe strength
enum class RecipeStrength {
    LIGHT = 0,       // 75%
    NORMAL = 1,      // 100%
    AGGRESSIVE = 2   // 125%
};

// Aliases for compatibility
using DosingStrength = RecipeStrength;

// Growth phases (5 phases as per V5 spec)
enum class RecipePhase {
    SEEDLING = 0,        // Days 1-14
    VEGETATIVE = 1,      // Days 15-35
    EARLY_BLOOM = 2,     // Days 36-49
    MID_BLOOM = 3,       // Days 50-63
    LATE_BLOOM = 4       // Days 64-77
};

// Aliases for compatibility
using GrowthPhase = RecipePhase;

// Legacy enum values for backward compatibility
#define PHASE_SEEDLING      RecipePhase::SEEDLING
#define PHASE_VEGETATIVE    RecipePhase::VEGETATIVE
#define PHASE_EARLY_BLOOM   RecipePhase::EARLY_BLOOM
#define PHASE_MID_BLOOM     RecipePhase::MID_BLOOM
#define PHASE_LATE_BLOOM    RecipePhase::LATE_BLOOM

#define BRAND_BIOBIZZ               RecipeBrand::BIOBIZZ
#define BRAND_ADVANCED              RecipeBrand::ADVANCED_NUTRIENTS
#define BRAND_ADVANCED_NUTRIENTS    RecipeBrand::ADVANCED_NUTRIENTS
#define BRAND_CANNA                 RecipeBrand::CANNA
#define BRAND_CUSTOM                RecipeBrand::CUSTOM

#define STRENGTH_LIGHT      RecipeStrength::LIGHT
#define STRENGTH_NORMAL     RecipeStrength::NORMAL
#define STRENGTH_AGGRESSIVE RecipeStrength::AGGRESSIVE

// Recipe phase data structure
struct PhaseData {
    RecipePhase phase;
    float phTarget;
    float ecTarget;
    float microRatio;
    float growRatio;
    float bloomRatio;
    float calMagRatio;
};

// Recipe structure
struct Recipe {
    RecipeBrand brand;
    RecipeStrength strength;
    PhaseData phases[5];
    uint16_t dayStart[5];
    char name[32];
};

// Recipe targets structure (for backward compatibility)
struct RecipeTargets {
    float phTarget;
    float phTolerance;
    float ecTarget;
    float ecTolerance;
    float microML;
    float growML;
    float bloomML;
    float calMagML;
    float additiveML;
    RecipePhase phase;
};

// ============= Sensor Types =============

// Sensor data structure
struct SensorData {
    float phValue;
    float phVoltage;
    float ecValue;
    float ecVoltage;
    float tdsValue;
    float temperature;
    unsigned long timestamp;
};

// Calibration data
struct CalibrationData {
    float lowPoint;
    float lowValue;
    float highPoint;
    float highValue;
    float offset;
    bool isCalibrated;
};

// ============= Pump Types =============

// Pump states
enum class PumpState {
    IDLE = 0,
    RUNNING = 1,
    DOSING = 2,
    ERROR = 3
};

// Legacy compatibility
#define PUMP_IDLE    PumpState::IDLE
#define PUMP_RUNNING PumpState::RUNNING
#define PUMP_DOSING  PumpState::DOSING
#define PUMP_ERROR   PumpState::ERROR

// Pump configuration
struct PumpConfig {
    uint8_t pin;
    float flowRate;      // ml/min
    float totalDosed;    // ml
    bool inverted;       // Active LOW
    bool isCalibrated;
    PumpState state;
};

// Dosing status
struct DosingStatus {
    bool isActive;
    uint8_t activePump;
    float targetVolume;
    float dosedVolume;
    uint32_t startTime;
    uint32_t estimatedTime;
};

// ============= Float Sensor Types =============

// Float sensor states (enum for comparison operations)
enum class FloatState {
    FLOAT_EMPTY = 0,     // No float active
    FLOAT_LOW = 1,       // Only float 1 active (50%)
    FLOAT_MEDIUM = 2,    // Floats 1+2 active (80%)
    FLOAT_HIGH = 3       // All floats active (100%)
};

// Make enum values available in global scope
// Note: Don't use FloatState:: prefix in macros, as they're already qualified
constexpr FloatState FLOAT_EMPTY = FloatState::FLOAT_EMPTY;
constexpr FloatState FLOAT_LOW = FloatState::FLOAT_LOW;
constexpr FloatState FLOAT_MEDIUM = FloatState::FLOAT_MEDIUM;
constexpr FloatState FLOAT_HIGH = FloatState::FLOAT_HIGH;

// Comparison operators for FloatState
inline bool operator<(FloatState a, FloatState b) {
    return static_cast<int>(a) < static_cast<int>(b);
}

inline bool operator<=(FloatState a, FloatState b) {
    return static_cast<int>(a) <= static_cast<int>(b);
}

inline bool operator>(FloatState a, FloatState b) {
    return static_cast<int>(a) > static_cast<int>(b);
}

inline bool operator>=(FloatState a, FloatState b) {
    return static_cast<int>(a) >= static_cast<int>(b);
}

inline bool operator==(FloatState a, FloatState b) {
    return static_cast<int>(a) == static_cast<int>(b);
}

inline bool operator!=(FloatState a, FloatState b) {
    return static_cast<int>(a) != static_cast<int>(b);
}

// Float level alias for compatibility
using FloatLevel = FloatState;
#define FLOAT_NONE FloatState::FLOAT_EMPTY

// Float sensor data structure
struct FloatSensorData {
    bool sensor1Active;  // 50%
    bool sensor2Active;  // 80%
    bool sensor3Active;  // 100%
    FloatState currentLevel;
};

// ============= Reservoir Types =============

// Reservoir data
struct ReservoirData {
    float currentVolume;     // Liters
    float maxVolume;         // Liters
    float consumptionRate;   // L/day
    float lastRefillVolume;  // Liters
    uint32_t lastRefillTime;
    FloatState currentLevel;
};

// ============= PID Types =============

// PID state structure
struct PIDState {
    float kp;
    float ki;
    float kd;
    float target;
    float current;
    float error;
    float lastError;
    float integral;
    float derivative;
    float output;
    float minOutput;
    float maxOutput;
    float tolerance;
    unsigned long lastUpdate;
    bool enabled;
};

// PID settings (for storage/config)
struct PIDSettings {
    float kp;
    float ki;
    float kd;
    float setpoint;
    float minOutput;
    float maxOutput;
};

// ============= System Types =============

// System state
enum class SystemState {
    INIT = 0,
    IDLE = 1,
    MONITORING = 2,
    DOSING = 3,
    FILLING = 4,
    MIXING = 5,
    ERROR = 6
};

// Legacy compatibility
#define STATE_INIT       SystemState::INIT
#define STATE_IDLE       SystemState::IDLE
#define STATE_MONITORING SystemState::MONITORING
#define STATE_DOSING     SystemState::DOSING
#define STATE_FILLING    SystemState::FILLING
#define STATE_MIXING     SystemState::MIXING
#define STATE_ERROR      SystemState::ERROR

// Error codes
enum class ErrorCode {
    NONE = 0,
    SENSOR_PH = 1,
    SENSOR_EC = 2,
    SENSOR_TEMP = 3,
    PUMP_TIMEOUT = 4,
    TANK_EMPTY = 5,
    TANK_OVERFLOW = 6,
    DOSING_FAILED = 7,
    STORAGE_FAILED = 8
};

// Legacy compatibility
#define ERROR_NONE           ErrorCode::NONE
#define ERROR_SENSOR_PH      ErrorCode::SENSOR_PH
#define ERROR_SENSOR_EC      ErrorCode::SENSOR_EC
#define ERROR_SENSOR_TEMP    ErrorCode::SENSOR_TEMP
#define ERROR_PUMP_TIMEOUT   ErrorCode::PUMP_TIMEOUT
#define ERROR_TANK_EMPTY     ErrorCode::TANK_EMPTY
#define ERROR_TANK_OVERFLOW  ErrorCode::TANK_OVERFLOW
#define ERROR_DOSING_FAILED  ErrorCode::DOSING_FAILED
#define ERROR_STORAGE_FAILED ErrorCode::STORAGE_FAILED

// System statistics
struct SystemStats {
    uint32_t uptime;         // Seconds
    uint32_t totalDoses;     // Count
    float totalVolumeDosed;  // ml
    float totalWaterAdded;   // Liters
    uint32_t errors;         // Count
    uint32_t lastErrorCode;
};

// ============= Storage Types =============

// Storage keys
enum class StorageKey {
    DEVICE_NAME = 0,
    PH_CALIBRATION = 1,
    EC_CALIBRATION = 2,
    TEMP_OFFSET = 3,
    PUMP_CALIBRATION = 4,
    RECIPE_BRAND = 5,
    RECIPE_PHASE = 6,
    RECIPE_STRENGTH = 7,
    PH_TARGET = 8,
    EC_TARGET = 9,
    RESERVOIR_VOLUME = 10,
    SYSTEM_STATS = 11,
    PID_SETTINGS = 12,
    DAY_OF_GROW = 13
};

// Legacy compatibility
#define KEY_DEVICE_NAME       StorageKey::DEVICE_NAME
#define KEY_PH_CALIBRATION    StorageKey::PH_CALIBRATION
#define KEY_EC_CALIBRATION    StorageKey::EC_CALIBRATION
#define KEY_TEMP_OFFSET       StorageKey::TEMP_OFFSET
#define KEY_PUMP_CALIBRATION  StorageKey::PUMP_CALIBRATION
#define KEY_RECIPE_BRAND      StorageKey::RECIPE_BRAND
#define KEY_RECIPE_PHASE      StorageKey::RECIPE_PHASE
#define KEY_RECIPE_STRENGTH   StorageKey::RECIPE_STRENGTH
#define KEY_PH_TARGET         StorageKey::PH_TARGET
#define KEY_EC_TARGET         StorageKey::EC_TARGET
#define KEY_RESERVOIR_VOLUME  StorageKey::RESERVOIR_VOLUME
#define KEY_SYSTEM_STATS      StorageKey::SYSTEM_STATS
#define KEY_PID_SETTINGS      StorageKey::PID_SETTINGS
#define KEY_DAY_OF_GROW       StorageKey::DAY_OF_GROW

// ============= Network Types =============

// WiFi status
enum class WiFiStatus {
    DISCONNECTED = 0,
    CONNECTING = 1,
    CONNECTED = 2,
    AP_MODE = 3
};

// Legacy compatibility
#define WIFI_DISCONNECTED WiFiStatus::DISCONNECTED
#define WIFI_CONNECTING   WiFiStatus::CONNECTING
#define WIFI_CONNECTED    WiFiStatus::CONNECTED
#define WIFI_AP_MODE      WiFiStatus::AP_MODE

// ============= Display Types =============

// Display pages (for OLED DisplayManager)
enum class DisplayPage {
    HOME = 0,       // Overview/Status page
    SENSORS = 1,    // Detailed sensor readings
    PUMPS = 2,      // Pump status and control
    SYSTEM = 3,     // System info (WiFi, Memory, Uptime)
    MENU = 4,       // Settings menu
    COUNT = 5       // Total number of pages
};

// Legacy compatibility (deprecated - use DisplayPage::HOME etc)
#define PAGE_MAIN     DisplayPage::HOME
#define PAGE_SENSORS  DisplayPage::SENSORS
#define PAGE_PUMPS    DisplayPage::PUMPS
#define PAGE_RECIPE   DisplayPage::MENU
#define PAGE_SETTINGS DisplayPage::SYSTEM
#define PAGE_STATS    DisplayPage::SYSTEM

// Menu items (for OLED DisplayManager)
enum class MenuItem {
    BRIGHTNESS = 0,
    CONTRAST,
    SCREENSAVER,
    CALIBRATE,
    RESET,
    BACK,
    COUNT
};

#endif // TYPES_H