/**
 * @file ESPNowHandler.h
 * @brief ESP-NOW Handler for WaterNode - Receives UmweltNode & LightNode Data
 * @version 5.0.27 - ADDED: LightNode Integration
 * 
 * Handles ESP-NOW communication with:
 * - UmweltNode (environmental data)
 * - LightNode (light control & status)
 */

#ifndef ESPNOW_HANDLER_H
#define ESPNOW_HANDLER_H

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>

// ═══════════════════════════════════════════════════════════════
// UMWELT DATA STRUCTURE (Received from UmweltNode)
// ═══════════════════════════════════════════════════════════════
struct UmweltData {
    // Temperature & Humidity
    float temperature;      // Air temperature (°C)
    float humidity;         // Relative humidity (%)
    float vpd;              // Vapor Pressure Deficit (kPa)
    float dewPoint;         // Dew point (°C)
    
    // Leaf Temperature
    float leafTemp;         // Leaf surface temperature (°C)
    float leafTempDiff;     // Difference from air temp (°C)
    
    // Light
    float lux;              // Illuminance (lux)
    float ppfd;             // PPFD (µmol/m²/s)
    float dli;              // Daily Light Integral (mol/m²/day)
    
    // CO2 / Air Quality
    float co2;              // CO2 estimate (ppm)
    float airQuality;       // Air quality index (0-100)
    bool mq135Warmed;       // MQ135 warmup complete
    
    // AS7262 Spectrum (NEW)
    float specViolet;       // 450nm (µW/cm²)
    float specBlue;         // 500nm (µW/cm²)
    float specGreen;        // 550nm (µW/cm²)
    float specYellow;       // 570nm (µW/cm²)
    float specOrange;       // 600nm (µW/cm²)
    float specRed;          // 650nm (µW/cm²)
    uint16_t colorTemp;     // Color temperature (K)
    float specSensorTemp;   // Sensor temperature (°C)
    bool spectrumValid;     // Spectrum data is valid
    
    // Status
    uint32_t timestamp;     // Last update timestamp
    uint32_t lastReceived;  // When we received it (millis)
    bool valid;             // Data is valid/recent
    bool nodeOnline;        // UmweltNode is online
    
    // Node Info
    uint8_t nodeMac[6];     // MAC address of UmweltNode
    int8_t rssi;            // Signal strength
};

// ═══════════════════════════════════════════════════════════════
// LIGHT DATA STRUCTURE (Received from LightNode)  V5.0.27
// ═══════════════════════════════════════════════════════════════
struct LightData {
    // Main Light Status
    bool mainLightOn;           // Main light ON/OFF
    uint8_t brightness;         // 0-100%
    uint8_t phase;              // Grow phase (0-8)
    uint8_t photoperiod;        // Hours of light per day
    
    // Supplemental Lights
    bool uvOn;                  // UV bar ON/OFF
    bool irOn;                  // IR bar ON/OFF
    bool ozoneOn;               // Ozone generator ON/OFF
    
    // Timing
    uint8_t lightOnHour;        // Light ON time (hour)
    uint8_t lightOnMinute;      // Light ON time (minute)
    uint8_t lightOffHour;       // Light OFF time (hour)
    uint8_t lightOffMinute;     // Light OFF time (minute)
    
    // Statistics
    float dli;                  // Daily Light Integral (mol/m²/day)
    float kwh;                  // Energy consumption (kWh)
    uint32_t runMinutesToday;   // Minutes running today
    uint32_t ozoneMinutesToday; // Ozone minutes today
    
    // Mode
    uint8_t mode;               // 0=OFF, 1=Manual, 2=Schedule, 3=Sunrise, 4=Recipe
    
    // Status
    uint32_t timestamp;         // Last update timestamp
    uint32_t lastReceived;      // When we received it (millis)
    bool valid;                 // Data is valid/recent
    bool nodeOnline;            // LightNode is online
    
    // Node Info
    uint8_t nodeMac[6];         // MAC address of LightNode
    int8_t rssi;                // Signal strength
};

// ═══════════════════════════════════════════════════════════════
// ESP-NOW MESSAGE TYPES (MUST match all Nodes HydroProtocol.h!)
// ═══════════════════════════════════════════════════════════════
#define MSG_HEARTBEAT           0x01
#define MSG_SENSOR_DATA         0x02
#define MSG_COMMAND             0x03
#define MSG_CONFIG              0x04
#define MSG_ALARM               0x05
#define MSG_DISCOVERY_REQ       0x06
#define MSG_DISCOVERY_RESP      0x07
#define MSG_ACK                 0x08
#define MSG_SYNC_TIME           0x09
#define MSG_SYNC_GROW           0x0A
#define MSG_LIGHT_STATUS        0x10    // LightNode status (V5.0.27-FIXED)
#define MSG_LIGHT_COMMAND       0x11    // LightNode command

#define NODE_ID_BROADCAST       0x00
#define NODE_ID_WATER           0x01
#define NODE_ID_UMWELT          0x02
#define NODE_ID_LIGHT           0x03
#define NODE_ID_FAN             0x04

// ═══════════════════════════════════════════════════════════════
// COMMAND TYPES (for sending commands to LightNode)
// ═══════════════════════════════════════════════════════════════
#define CMD_LIGHT_ON            0x20
#define CMD_LIGHT_OFF           0x21
#define CMD_LIGHT_DIM           0x22
#define CMD_LIGHT_UV            0x23
#define CMD_LIGHT_IR            0x24
#define CMD_LIGHT_OZONE         0x25
#define CMD_LIGHT_MODE          0x26
#define CMD_LIGHT_SCHEDULE      0x27

// ═══════════════════════════════════════════════════════════════
// ESP-NOW MESSAGE STRUCTURES (MUST MATCH all Nodes HydroProtocol.h!)
// ═══════════════════════════════════════════════════════════════
#pragma pack(push, 1)

// Header - MUST match HydroMsgHeader (4 bytes!)
struct HydroMsgHeader {
    uint8_t type;           // HydroMsgType
    uint8_t nodeId;         // Absender Node ID
    uint8_t targetId;       // Ziel Node ID (0x00 = Broadcast)
    uint8_t sequence;       // Sequenznummer für ACK
};

// UmweltNode Sensor Message - MUST match UmweltNode exactly!
struct UmweltSensorMessage {
    HydroMsgHeader header;  // 4 bytes
    
    // SHT31
    int16_t temperature;    // °C * 100
    int16_t humidity;       // % * 100
    
    // Berechnet
    int16_t vpd;            // kPa * 1000
    int16_t dewPoint;       // °C * 100
    
    // MLX90614
    int16_t leafTemp;       // °C * 100
    int16_t leafDiff;       // °C * 100 (Blatt - Luft)
    
    // TSL2591
    uint32_t lux;           // Lux (direct value!)
    uint16_t ppfd;          // µmol/m²/s (direct value!)
    uint16_t dli;           // mol/m²/day * 10
    
    // MQ135
    uint16_t co2;           // ppm (direct)
    uint8_t airQuality;     // 0-100 Index
    
    // Status
    uint8_t sensorFlags;    // Bit 0: SHT31, 1: TSL, 2: MLX, 3: MQ135, 4: AS7262
    
    uint32_t timestamp;     // Unix Timestamp
    
    // AS7262 Spektrum (NEW)
    uint16_t specViolet;    // 450nm µW/cm² * 10
    uint16_t specBlue;      // 500nm µW/cm² * 10
    uint16_t specGreen;     // 550nm µW/cm² * 10
    uint16_t specYellow;    // 570nm µW/cm² * 10
    uint16_t specOrange;    // 600nm µW/cm² * 10
    uint16_t specRed;       // 650nm µW/cm² * 10
    uint16_t colorTemp;     // Kelvin
    uint8_t specValid;      // 0=invalid, 1=valid
    uint8_t specSensorTemp; // Sensor temp °C
};  // Total: 52 bytes

// LightNode Status Message - V5.0.27
struct LightStatusMessage {
    HydroMsgHeader header;  // 4 bytes
    
    uint8_t mainLightOn;    // 0/1
    uint8_t brightness;     // 0-100%
    uint8_t phase;          // Grow Phase
    uint8_t photoperiod;    // Stunden
    
    uint16_t dli;           // mol/m²/day * 10
    uint16_t kwh;           // kWh * 10
    
    uint8_t uvOn;           // 0/1
    uint8_t irOn;           // 0/1
    uint8_t ozoneOn;        // 0/1
    uint8_t mode;           // 0=OFF, 1=Manual, 2=Schedule, 3=Sunrise
    
    uint32_t timestamp;
};  // Total: 20 bytes

// Command Message (for sending commands to nodes)
struct CommandMessage {
    HydroMsgHeader header;
    uint8_t command;        // Command type
    uint8_t param1;         // Parameter 1
    uint16_t param2;        // Parameter 2
    int32_t param3;         // Parameter 3
};  // 12 bytes

// Discovery Response - matches HydroProtocol.h
struct DiscoveryMessage {
    HydroMsgHeader header;
    char nodeName[16];
    char version[8];
    uint8_t capabilities;
    uint8_t mac[6];
    uint8_t reserved;
};

// Heartbeat Message
struct HeartbeatMessage {
    HydroMsgHeader header;
    uint32_t uptime;
    uint32_t freeHeap;
    int8_t rssi;
    uint8_t status;
    uint8_t sensorStatus;
    uint8_t reserved;
};

#pragma pack(pop)

// ═══════════════════════════════════════════════════════════════
// ESP-NOW HANDLER CLASS
// ═══════════════════════════════════════════════════════════════
class ESPNowHandler {
public:
    ESPNowHandler();
    
    /**
     * Initialize ESP-NOW (call after WiFi is connected)
     * @return true if successful
     */
    bool begin();
    
    /**
     * Stop ESP-NOW
     */
    void stop();
    
    /**
     * Process incoming data (call in loop)
     */
    void loop();
    
    // ═══════════════════════════════════════════════════════════
    // UMWELT NODE DATA
    // ═══════════════════════════════════════════════════════════
    const UmweltData& getUmweltData() const { return _umweltData; }
    bool isUmweltOnline() const;
    uint32_t getTimeSinceUmweltData() const;
    
    // ═══════════════════════════════════════════════════════════
    // LIGHT NODE DATA - V5.0.27
    // ═══════════════════════════════════════════════════════════
    const LightData& getLightData() const { return _lightData; }
    bool isLightOnline() const;
    uint32_t getTimeSinceLightData() const;
    
    // ═══════════════════════════════════════════════════════════
    // LIGHT NODE COMMANDS - V5.0.27
    // ═══════════════════════════════════════════════════════════
    bool sendLightOn();
    bool sendLightOff();
    bool sendLightDim(uint8_t brightness);  // 0-100%
    bool sendLightUV(bool on);
    bool sendLightIR(bool on);
    bool sendLightOzone(bool on);
    bool sendLightMode(uint8_t mode);       // 0=OFF, 1=Manual, 2=Schedule, 3=Sunrise
    
    /**
     * Get number of registered peers
     */
    uint8_t getPeerCount() const { return _peerCount; }
    
    /**
     * Check if initialized
     */
    bool isInitialized() const { return _initialized; }
    
    /**
     * Get statistics
     */
    uint32_t getPacketsReceived() const { return _packetsReceived; }
    uint32_t getPacketsDropped() const { return _packetsDropped; }
    
    // Callback setter for new data notification
    typedef void (*DataCallback)(const UmweltData& data);
    typedef void (*LightCallback)(const LightData& data);  // V5.0.27
    void onDataReceived(DataCallback callback) { _dataCallback = callback; }
    void onLightReceived(LightCallback callback) { _lightCallback = callback; }  // V5.0.27
    
private:
    bool _initialized;
    UmweltData _umweltData;
    LightData _lightData;       // V5.0.27
    uint8_t _peerCount;
    
    // Statistics
    uint32_t _packetsReceived;
    uint32_t _packetsDropped;
    uint16_t _lastSequence;
    
    // Callbacks
    DataCallback _dataCallback;
    LightCallback _lightCallback;  // V5.0.27
    
    // Static callback for ESP-NOW (must be static for C callback)
    static void onDataRecv(const uint8_t *mac, const uint8_t *data, int len);
    static ESPNowHandler* _instance;
    
    // Internal handlers
    void handleSensorData(const uint8_t* mac, const UmweltSensorMessage* msg);
    void handleLightStatus(const uint8_t* mac, const LightStatusMessage* msg);  // V5.0.27
    void handleDiscovery(const uint8_t* mac, const DiscoveryMessage* msg);
    void handleHeartbeat(const uint8_t* mac, const HydroMsgHeader* header);
    
    // Peer management
    bool addPeer(const uint8_t* mac);
    bool isPeerRegistered(const uint8_t* mac);
    
    // Send discovery response
    void sendDiscoveryResponse(const uint8_t* mac);
    
    // V5.0.27: Send command to node
    bool sendCommand(uint8_t targetNode, uint8_t cmd, uint8_t p1 = 0, uint16_t p2 = 0, int32_t p3 = 0);
};

// Global instance (extern declaration)
extern ESPNowHandler espNowHandler;

#endif // ESPNOW_HANDLER_H