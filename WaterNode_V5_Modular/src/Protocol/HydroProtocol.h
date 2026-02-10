/**
 * @file HydroProtocol.h
 * @brief HydroTech ESP-NOW Communication Protocol
 * @version 1.0.0
 * 
 * Shared protocol for communication between all HydroTech nodes:
 * - WaterNode (Master)
 * - UmweltNode
 * - LightNode
 * - LüfterNode
 * 
 * This file should be identical across all nodes!
 */

#ifndef HYDRO_PROTOCOL_H
#define HYDRO_PROTOCOL_H

#include <Arduino.h>

// ═══════════════════════════════════════════════════════════════
// PROTOCOL VERSION
// ═══════════════════════════════════════════════════════════════
#define HYDRO_PROTOCOL_VERSION  0x0100  // V1.0

// ═══════════════════════════════════════════════════════════════
// NODE IDs
// ═══════════════════════════════════════════════════════════════
#define NODE_ID_BROADCAST   0x00    // Broadcast an alle
#define NODE_ID_WATER       0x01    // WaterNode (Master)
#define NODE_ID_UMWELT      0x02    // UmweltNode
#define NODE_ID_LIGHT       0x03    // LightNode
#define NODE_ID_FAN         0x04    // LüfterNode
#define NODE_ID_UNKNOWN     0xFF

// ═══════════════════════════════════════════════════════════════
// MESSAGE TYPES
// ═══════════════════════════════════════════════════════════════
enum HydroMsgType : uint8_t {
    MSG_HEARTBEAT       = 0x01,     // Lebenszeichen
    MSG_SENSOR_DATA     = 0x02,     // Sensordaten
    MSG_COMMAND         = 0x03,     // Befehl
    MSG_CONFIG          = 0x04,     // Konfiguration
    MSG_ALARM           = 0x05,     // Alarm
    MSG_DISCOVERY_REQ   = 0x06,     // Discovery Request
    MSG_DISCOVERY_RESP  = 0x07,     // Discovery Response
    MSG_ACK             = 0x08,     // Bestätigung
    MSG_SYNC_TIME       = 0x09,     // Zeit-Synchronisation
    MSG_SYNC_GROW       = 0x0A,     // Grow-Tag Sync
    MSG_LOG             = 0x0B      // Log-Nachricht
};

// ═══════════════════════════════════════════════════════════════
// COMMAND TYPES
// ═══════════════════════════════════════════════════════════════
enum HydroCmdType : uint8_t {
    CMD_RESTART         = 0x01,     // Node neustarten
    CMD_IDENTIFY        = 0x02,     // LED blinken zur Identifikation
    CMD_CALIBRATE       = 0x03,     // Kalibrierung starten
    CMD_SET_CONFIG      = 0x04,     // Konfiguration setzen
    CMD_GET_STATUS      = 0x05,     // Status anfordern
    CMD_OTA_START       = 0x06,     // OTA Update starten
    CMD_PUMP_START      = 0x10,     // Pumpe starten (WaterNode)
    CMD_PUMP_STOP       = 0x11,     // Pumpe stoppen
    CMD_LIGHT_ON        = 0x20,     // Licht an (LightNode)
    CMD_LIGHT_OFF       = 0x21,     // Licht aus
    CMD_LIGHT_DIM       = 0x22,     // Licht dimmen
    CMD_FAN_SPEED       = 0x30,     // Lüfter Geschwindigkeit
    CMD_HUMIDIFIER      = 0x31,     // Befeuchter an/aus
};

// ═══════════════════════════════════════════════════════════════
// ALARM TYPES
// ═══════════════════════════════════════════════════════════════
enum HydroAlarmType : uint8_t {
    ALARM_TEMP_LOW      = 0x01,
    ALARM_TEMP_HIGH     = 0x02,
    ALARM_HUM_LOW       = 0x03,
    ALARM_HUM_HIGH      = 0x04,
    ALARM_VPD_LOW       = 0x05,
    ALARM_VPD_HIGH      = 0x06,
    ALARM_CO2_LOW       = 0x07,
    ALARM_CO2_HIGH      = 0x08,
    ALARM_PH_LOW        = 0x10,
    ALARM_PH_HIGH       = 0x11,
    ALARM_EC_LOW        = 0x12,
    ALARM_EC_HIGH       = 0x13,
    ALARM_TANK_LOW      = 0x14,
    ALARM_TANK_EMPTY    = 0x15,
    ALARM_PUMP_ERROR    = 0x16,
    ALARM_SENSOR_ERROR  = 0x20,
    ALARM_WIFI_LOST     = 0x21,
    ALARM_NODE_OFFLINE  = 0x22,
    ALARM_OVERHEAT      = 0x30,
    ALARM_LIGHT_ERROR   = 0x31
};

// ═══════════════════════════════════════════════════════════════
// ALARM SEVERITY
// ═══════════════════════════════════════════════════════════════
enum HydroAlarmSeverity : uint8_t {
    SEVERITY_INFO       = 1,
    SEVERITY_WARNING    = 2,
    SEVERITY_CRITICAL   = 3
};

// ═══════════════════════════════════════════════════════════════
// CAPABILITIES BITFIELD
// ═══════════════════════════════════════════════════════════════
// Für UmweltNode
#define CAP_TEMPERATURE     (1 << 0)
#define CAP_HUMIDITY        (1 << 1)
#define CAP_VPD             (1 << 2)
#define CAP_CO2             (1 << 3)
#define CAP_LUX             (1 << 4)
#define CAP_LEAF_TEMP       (1 << 5)
#define CAP_SPECTRAL        (1 << 6)
#define CAP_DLI             (1 << 7)

// Für WaterNode
#define CAP_PH              (1 << 0)
#define CAP_EC              (1 << 1)
#define CAP_WATER_TEMP      (1 << 2)
#define CAP_TANK_LEVEL      (1 << 3)
#define CAP_PUMPS           (1 << 4)
#define CAP_AUTODOSING      (1 << 5)

// Für LightNode
#define CAP_LIGHT_PWM       (1 << 0)
#define CAP_UV              (1 << 1)
#define CAP_IR              (1 << 2)
#define CAP_OZONE           (1 << 3)
#define CAP_SCHEDULER       (1 << 4)

// ═══════════════════════════════════════════════════════════════
// MESSAGE STRUCTURES
// ═══════════════════════════════════════════════════════════════

// Base Header (alle Messages beginnen damit)
struct HydroMsgHeader {
    uint8_t type;           // HydroMsgType
    uint8_t nodeId;         // Absender Node ID
    uint8_t targetId;       // Ziel Node ID (0x00 = Broadcast)
    uint8_t sequence;       // Sequenznummer für ACK
} __attribute__((packed));

// ═══════════════════════════════════════════════════════════════
// HEARTBEAT MESSAGE
// ═══════════════════════════════════════════════════════════════
struct HeartbeatMessage {
    HydroMsgHeader header;
    uint32_t uptime;        // Sekunden
    uint32_t freeHeap;      // Bytes
    int8_t rssi;            // WiFi RSSI
    uint8_t status;         // 0=OK, 1=Warning, 2=Error
    uint8_t sensorStatus;   // Bitfield: Sensoren OK
    uint8_t reserved;
} __attribute__((packed));  // 16 bytes

// ═══════════════════════════════════════════════════════════════
// DISCOVERY REQUEST
// ═══════════════════════════════════════════════════════════════
struct DiscoveryRequest {
    HydroMsgHeader header;
    uint16_t protocolVersion;
    uint8_t requestingNode;
    uint8_t reserved;
} __attribute__((packed));  // 8 bytes

// ═══════════════════════════════════════════════════════════════
// DISCOVERY RESPONSE
// ═══════════════════════════════════════════════════════════════
struct DiscoveryResponse {
    HydroMsgHeader header;
    char nodeName[16];      // z.B. "UmweltNode"
    char version[8];        // z.B. "5.0.0"
    uint8_t capabilities;   // Bitfield
    uint8_t mac[6];         // MAC Adresse
    uint8_t reserved;
} __attribute__((packed));  // 36 bytes

// ═══════════════════════════════════════════════════════════════
// UMWELT SENSOR DATA (mit Spektrum)
// ═══════════════════════════════════════════════════════════════
struct UmweltSensorMessage {
    HydroMsgHeader header;
    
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
    uint32_t lux;           // Lux
    uint16_t ppfd;          // µmol/m²/s
    uint16_t dli;           // mol/m²/day * 10
    
    // MQ135
    uint16_t co2;           // ppm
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
} __attribute__((packed));  // 52 bytes

// ═══════════════════════════════════════════════════════════════
// WATER SENSOR DATA
// ═══════════════════════════════════════════════════════════════
struct WaterSensorMessage {
    HydroMsgHeader header;
    
    int16_t ph;             // pH * 100 (z.B. 620 = 6.20)
    int16_t ec;             // µS/cm
    int16_t waterTemp;      // °C * 100
    uint8_t tankLevel;      // 0-100%
    uint8_t pumpStatus;     // Bitfield: welche Pumpen laufen
    
    uint32_t timestamp;
} __attribute__((packed));  // 16 bytes

// ═══════════════════════════════════════════════════════════════
// LIGHT STATUS DATA
// ═══════════════════════════════════════════════════════════════
struct LightStatusMessage {
    HydroMsgHeader header;
    
    uint8_t mainLightOn;    // 0/1
    uint8_t brightness;     // 0-100%
    uint8_t phase;          // Grow Phase
    uint8_t photoperiod;    // Stunden
    
    uint16_t dli;           // mol/m²/day * 10
    uint16_t kwh;           // kWh * 10
    
    uint8_t uvOn;           // 0/1
    uint8_t irOn;           // 0/1
    uint8_t ozoneOn;        // 0/1
    uint8_t reserved;
    
    uint32_t timestamp;
} __attribute__((packed));  // 20 bytes

// ═══════════════════════════════════════════════════════════════
// FAN STATUS DATA
// ═══════════════════════════════════════════════════════════════
struct FanStatusMessage {
    HydroMsgHeader header;
    
    uint8_t exhaustSpeed;   // 0-100%
    uint8_t intakeSpeed;    // 0-100%
    uint8_t humidifierOn;   // 0/1
    uint8_t heaterOn;       // 0/1
    uint8_t dehumidifierOn; // 0/1
    uint8_t mode;           // 0=Manual, 1=Auto
    uint8_t reserved[2];
    
    uint32_t timestamp;
} __attribute__((packed));  // 16 bytes

// ═══════════════════════════════════════════════════════════════
// ALARM MESSAGE
// ═══════════════════════════════════════════════════════════════
struct AlarmMessage {
    HydroMsgHeader header;
    
    uint8_t alarmType;      // HydroAlarmType
    uint8_t severity;       // HydroAlarmSeverity
    int16_t value;          // Aktueller Wert * 100
    int16_t threshold;      // Schwellwert * 100
    char message[24];       // Kurze Beschreibung
    
    uint32_t timestamp;
} __attribute__((packed));  // 40 bytes

// ═══════════════════════════════════════════════════════════════
// COMMAND MESSAGE
// ═══════════════════════════════════════════════════════════════
struct CommandMessage {
    HydroMsgHeader header;
    
    uint8_t command;        // HydroCmdType
    uint8_t param1;         // Parameter 1
    uint16_t param2;        // Parameter 2
    int32_t param3;         // Parameter 3 (oder float as int)
    
} __attribute__((packed));  // 12 bytes

// ═══════════════════════════════════════════════════════════════
// ACK MESSAGE
// ═══════════════════════════════════════════════════════════════
struct AckMessage {
    HydroMsgHeader header;
    
    uint8_t ackSequence;    // Sequenz der bestätigten Nachricht
    uint8_t success;        // 0=Fehler, 1=OK
    uint16_t errorCode;     // Fehlercode wenn success=0
} __attribute__((packed));  // 8 bytes

// ═══════════════════════════════════════════════════════════════
// TIME SYNC MESSAGE
// ═══════════════════════════════════════════════════════════════
struct TimeSyncMessage {
    HydroMsgHeader header;
    
    uint32_t unixTime;      // Unix Timestamp
    int8_t timezone;        // Offset in Stunden
    uint8_t dstActive;      // Sommerzeit aktiv
    uint8_t reserved[2];
} __attribute__((packed));  // 12 bytes

// ═══════════════════════════════════════════════════════════════
// GROW SYNC MESSAGE
// ═══════════════════════════════════════════════════════════════
struct GrowSyncMessage {
    HydroMsgHeader header;
    
    uint16_t growDay;       // Tag im Grow
    uint8_t phase;          // Grow Phase (0-8)
    uint8_t isFlowering;    // 0=Veg, 1=Flower
    uint8_t brand;          // Nährstoff-Marke
    uint8_t strength;       // Stärke 0-100%
    uint8_t reserved[2];
    
    uint32_t growStartDate; // Unix Timestamp Start
} __attribute__((packed));  // 16 bytes

// ═══════════════════════════════════════════════════════════════
// HELPER FUNCTIONS
// ═══════════════════════════════════════════════════════════════

inline const char* getNodeName(uint8_t nodeId) {
    switch (nodeId) {
        case NODE_ID_WATER:  return "WaterNode";
        case NODE_ID_UMWELT: return "UmweltNode";
        case NODE_ID_LIGHT:  return "LightNode";
        case NODE_ID_FAN:    return "LüfterNode";
        default:             return "Unknown";
    }
}

inline const char* getMsgTypeName(uint8_t type) {
    switch (type) {
        case MSG_HEARTBEAT:      return "Heartbeat";
        case MSG_SENSOR_DATA:    return "SensorData";
        case MSG_COMMAND:        return "Command";
        case MSG_CONFIG:         return "Config";
        case MSG_ALARM:          return "Alarm";
        case MSG_DISCOVERY_REQ:  return "DiscoveryReq";
        case MSG_DISCOVERY_RESP: return "DiscoveryResp";
        case MSG_ACK:            return "ACK";
        case MSG_SYNC_TIME:      return "TimeSync";
        case MSG_SYNC_GROW:      return "GrowSync";
        default:                 return "Unknown";
    }
}

// ═══════════════════════════════════════════════════════════════
// MESSAGE VALIDATION
// ═══════════════════════════════════════════════════════════════

inline bool isValidMessage(const uint8_t* data, size_t len) {
    if (len < sizeof(HydroMsgHeader)) return false;
    
    const HydroMsgHeader* header = (const HydroMsgHeader*)data;
    
    // Check message type
    if (header->type < MSG_HEARTBEAT || header->type > MSG_LOG) return false;
    
    // Check node ID
    if (header->nodeId > NODE_ID_FAN && header->nodeId != NODE_ID_UNKNOWN) return false;
    
    return true;
}

#endif // HYDRO_PROTOCOL_H