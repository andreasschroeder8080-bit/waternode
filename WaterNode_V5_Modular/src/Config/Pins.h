#ifndef PINS_H
#define PINS_H

// ============================================================
// WATERNODE V5.0 - ESP32-S3 PIN CONFIGURATION
// Hardware: ESP32-S3-N16R8 (16MB Flash + 8MB PSRAM)
// ============================================================

// ===== I2C DUAL BUS CONFIGURATION =====
// I2C Bus 0: ADS1115 (pH/EC Sensors)
#define I2C_SDA     1       // I2C0_SDA - ADS1115
#define I2C_SCL     2       // I2C0_SCL - ADS1115

// I2C Bus 1: OLED Display (optional)
#define I2C1_SDA    4       // I2C1_SDA - OLED Display
#define I2C1_SCL    5       // I2C1_SCL - OLED Display

// ===== ADS1115 (16-bit ADC) =====
#define ADS1115_ADDRESS     0x48
#define ADS_CHANNEL_PH      0       // Channel A0 - pH Sensor
#define ADS_CHANNEL_EC      1       // Channel A1 - EC Sensor
#define ADS_CHANNEL_AUX     2       // Channel A2 - Auxiliary
#define ADS_CHANNEL_GND     3       // Channel A3 - Ground Reference

// ===== TEMPERATURE SENSOR (DS18B20) =====
#define TEMP_SENSOR_PIN     7       // OneWire Temperature Sensor

// ===== FLOAT SWITCHES (3-Level System) =====
// Active LOW logic (pulled HIGH, active when LOW)
#define FLOAT_LOW_PIN       8       // Tank Low (~25%)
#define FLOAT_MEDIUM_PIN    9       // Tank Medium (~50%)
#define FLOAT_HIGH_PIN      10      // Tank High (~100%)

// Float switch logic
#define FLOAT_ACTIVE_LOW    true    // true = switches pull LOW when active

// ===== FLOAT PIN ALIASES (for code compatibility) =====
// Map to 3-float system (Low, Medium, High)
#define PIN_FLOAT_1         FLOAT_LOW_PIN       // GPIO 8 - ~25% level
#define PIN_FLOAT_2         FLOAT_MEDIUM_PIN    // GPIO 9 - ~50% level
#define PIN_FLOAT_3         FLOAT_HIGH_PIN      // GPIO 10 - ~100% level

// ===== 8-CHANNEL RELAY BOARD (Pumps) =====
// Active LOW logic for most relay boards
#define PUMP_0_PIN          11      // Pump 0 - pH Down
#define PUMP_1_PIN          12      // Pump 1 - pH Up
#define PUMP_2_PIN          13      // Pump 2 - Nutrient A (Micro)
#define PUMP_3_PIN          14      // Pump 3 - Nutrient B (Grow)
#define PUMP_4_PIN          15      // Pump 4 - Nutrient C (Bloom)
#define PUMP_5_PIN          16      // Pump 5 - CalMag
#define PUMP_6_PIN          17      // Pump 6 - Additives
#define PUMP_7_PIN          18      // Pump 7 - Refill (Fresh Water)

// Pump logic
#define PUMP_ACTIVE_LOW     true    // true = relay activates on LOW

// ===== PUMP INDEX MAPPING (for code compatibility) =====
#define PUMP_PH_DOWN        0       // pH Down pump
#define PUMP_PH_UP          1       // pH Up pump
#define PUMP_MICRO          2       // Nutrient Micro
#define PUMP_GROW           3       // Nutrient Grow
#define PUMP_BLOOM          4       // Nutrient Bloom
#define PUMP_CALMAG         5       // CalMag
#define PUMP_ADDITIVE       6       // Additives
#define PUMP_REFILL         7       // Refill/Top-off

// ===== RELAY PIN ALIASES (for legacy code compatibility) =====
#define RELAY_PH_DOWN_PIN   PUMP_0_PIN
#define RELAY_PH_UP_PIN     PUMP_1_PIN
#define RELAY_MICRO_PIN     PUMP_2_PIN
#define RELAY_GROW_PIN      PUMP_3_PIN
#define RELAY_BLOOM_PIN     PUMP_4_PIN
#define RELAY_CALMAG_PIN    PUMP_5_PIN
#define RELAY_ADDITIVE_PIN  PUMP_6_PIN
#define RELAY_REFILL_PIN    PUMP_7_PIN

// ===== RELAY CONTROL LOGIC =====
#define RELAY_ON            LOW     // Active LOW relay boards
#define RELAY_OFF           HIGH

// ===== STATUS LED =====
#define LED_PIN             48      // Onboard LED (ESP32-S3 DevKit)

// ===== OLED DISPLAY (Optional) =====
#define OLED_ADDRESS        0x3C    // I2C address for SSD1306
#define OLED_RESET          -1      // Reset pin (-1 if sharing reset pin)
#define SCREEN_WIDTH        128
#define SCREEN_HEIGHT       64

// ===== PIN ARRAYS FOR ITERATION =====
static const uint8_t PUMP_PINS[] = {
    PUMP_0_PIN, PUMP_1_PIN, PUMP_2_PIN, PUMP_3_PIN,
    PUMP_4_PIN, PUMP_5_PIN, PUMP_6_PIN, PUMP_7_PIN
};

static const uint8_t FLOAT_PINS[] = {
    FLOAT_LOW_PIN, FLOAT_MEDIUM_PIN, FLOAT_HIGH_PIN
};

static const char* FLOAT_NAMES[] = {
    "Tank Low", "Tank Mid", "Tank High"
};

// ===== SYSTEM CONSTANTS =====
#define NUM_PUMPS           8
#define NUM_FLOATS          3
#define NUM_NUTRIENTS       5       // Pumps 2-6 for nutrients

// ===== PIN VALIDATION =====
// Check for pin conflicts at compile time
#if I2C_SDA == I2C_SCL
    #error "I2C SDA and SCL cannot be the same pin!"
#endif

#if I2C1_SDA == I2C1_SCL
    #error "I2C1 SDA and SCL cannot be the same pin!"
#endif

// ===== NOTES =====
// ESP32-S3 Pin Restrictions:
// - GPIO 0: Strapping pin (boot mode)
// - GPIO 3: Strapping pin (JTAG)
// - GPIO 45: Strapping pin (VDD_SPI)
// - GPIO 46: Strapping pin (ROM messages)
// - GPIO 19-20: USB D- and D+ (don't use if using USB)
// - GPIO 26-32: Not available on some variants
// - GPIO 33-37: Not available on WROOM variants
//
// Safe pins for ESP32-S3: 1-18, 21, 38-48
// This configuration uses pins 1-18 and 48 - all safe!

#endif // PINS_H