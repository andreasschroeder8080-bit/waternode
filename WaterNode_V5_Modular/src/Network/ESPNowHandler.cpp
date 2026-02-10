/**
 * @file ESPNowHandler.cpp
 * @brief ESP-NOW Handler Implementation for WaterNode
 * @version 5.0.27 - ADDED: LightNode Integration
 */

#include "ESPNowHandler.h"

// ═══════════════════════════════════════════════════════════════
// STATIC INSTANCE (for C callback)
// ═══════════════════════════════════════════════════════════════
ESPNowHandler* ESPNowHandler::_instance = nullptr;
ESPNowHandler espNowHandler;  // Global instance

// ═══════════════════════════════════════════════════════════════
// CONSTRUCTOR
// ═══════════════════════════════════════════════════════════════
ESPNowHandler::ESPNowHandler()
    : _initialized(false)
    , _peerCount(0)
    , _packetsReceived(0)
    , _packetsDropped(0)
    , _lastSequence(0)
    , _dataCallback(nullptr)
    , _lightCallback(nullptr)
{
    memset(&_umweltData, 0, sizeof(_umweltData));
    memset(&_lightData, 0, sizeof(_lightData));
    _instance = this;
}

// ═══════════════════════════════════════════════════════════════
// BEGIN - Initialize ESP-NOW
// ═══════════════════════════════════════════════════════════════
bool ESPNowHandler::begin() {
    Serial.print("[ESP-NOW] Initializing... ");
    
    // Check if WiFi is ready
    if (WiFi.getMode() == WIFI_MODE_NULL) {
        Serial.println("FAILED - WiFi not initialized!");
        return false;
    }
    
    // Initialize ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("FAILED - esp_now_init error!");
        return false;
    }
    
    // Register receive callback
    esp_now_register_recv_cb(onDataRecv);
    
    _initialized = true;
    _umweltData.nodeOnline = false;
    _umweltData.valid = false;
    _lightData.nodeOnline = false;
    _lightData.valid = false;
    
    Serial.println("OK");
    Serial.printf("[ESP-NOW] WaterNode ready to receive from UmweltNode & LightNode\n");
    Serial.printf("[ESP-NOW] MAC: %s\n", WiFi.macAddress().c_str());
    
    return true;
}

// ═══════════════════════════════════════════════════════════════
// STOP - Deinitialize ESP-NOW
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::stop() {
    if (_initialized) {
        esp_now_deinit();
        _initialized = false;
        Serial.println("[ESP-NOW] Stopped");
    }
}

// ═══════════════════════════════════════════════════════════════
// LOOP - Process and check timeouts
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::loop() {
    if (!_initialized) return;
    
    // Check for UmweltNode timeout (30 seconds)
    if (_umweltData.lastReceived > 0) {
        uint32_t elapsed = millis() - _umweltData.lastReceived;
        
        if (elapsed > 30000 && _umweltData.nodeOnline) {
            _umweltData.nodeOnline = false;
            _umweltData.valid = false;
            Serial.println("[ESP-NOW] ⚠️ UmweltNode offline (no data for 30s)");
        }
    }
    
    // Check for LightNode timeout (30 seconds) - V5.0.27
    if (_lightData.lastReceived > 0) {
        uint32_t elapsed = millis() - _lightData.lastReceived;
        
        if (elapsed > 30000 && _lightData.nodeOnline) {
            _lightData.nodeOnline = false;
            _lightData.valid = false;
            Serial.println("[ESP-NOW] ⚠️ LightNode offline (no data for 30s)");
        }
    }
}

// ═══════════════════════════════════════════════════════════════
// STATUS HELPERS - UMWELT
// ═══════════════════════════════════════════════════════════════
bool ESPNowHandler::isUmweltOnline() const {
    if (!_initialized || _umweltData.lastReceived == 0) return false;
    return (millis() - _umweltData.lastReceived) < 30000;
}

uint32_t ESPNowHandler::getTimeSinceUmweltData() const {
    if (_umweltData.lastReceived == 0) return UINT32_MAX;
    return millis() - _umweltData.lastReceived;
}

// ═══════════════════════════════════════════════════════════════
// STATUS HELPERS - LIGHT (V5.0.27)
// ═══════════════════════════════════════════════════════════════
bool ESPNowHandler::isLightOnline() const {
    if (!_initialized || _lightData.lastReceived == 0) return false;
    return (millis() - _lightData.lastReceived) < 30000;
}

uint32_t ESPNowHandler::getTimeSinceLightData() const {
    if (_lightData.lastReceived == 0) return UINT32_MAX;
    return millis() - _lightData.lastReceived;
}

// ═══════════════════════════════════════════════════════════════
// STATIC CALLBACK - Receives all ESP-NOW data
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::onDataRecv(const uint8_t *mac, const uint8_t *data, int len) {
    if (!_instance || !_instance->_initialized) return;
    if (len < (int)sizeof(HydroMsgHeader)) return;
    
    const HydroMsgHeader* header = (const HydroMsgHeader*)data;
    
    // Route by source node
    switch (header->nodeId) {
        case NODE_ID_UMWELT:
            // UmweltNode messages
            switch (header->type) {
                case MSG_SENSOR_DATA:
                    if (len >= (int)sizeof(UmweltSensorMessage)) {
                        _instance->handleSensorData(mac, (const UmweltSensorMessage*)data);
                    }
                    break;
                case MSG_DISCOVERY_RESP:
                    if (len >= (int)sizeof(DiscoveryMessage)) {
                        _instance->handleDiscovery(mac, (const DiscoveryMessage*)data);
                    }
                    break;
                case MSG_HEARTBEAT:
                    _instance->handleHeartbeat(mac, header);
                    break;
            }
            break;
            
        case NODE_ID_LIGHT:
            // LightNode messages (V5.0.27-FIXED)
            switch (header->type) {
                case MSG_LIGHT_STATUS:  // 0x10 - LightNode sends this, not MSG_SENSOR_DATA!
                    if (len >= (int)sizeof(LightStatusMessage)) {
                        _instance->handleLightStatus(mac, (const LightStatusMessage*)data);
                    }
                    break;
                case MSG_DISCOVERY_RESP:
                    if (len >= (int)sizeof(DiscoveryMessage)) {
                        _instance->handleDiscovery(mac, (const DiscoveryMessage*)data);
                    }
                    break;
                case MSG_HEARTBEAT:
                    _instance->handleHeartbeat(mac, header);
                    break;
            }
            break;
            
        default:
            // Unknown node
            Serial.printf("[ESP-NOW] Unknown node ID: 0x%02X\n", header->nodeId);
            break;
    }
}

// ═══════════════════════════════════════════════════════════════
// HANDLE SENSOR DATA from UmweltNode
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::handleSensorData(const uint8_t* mac, const UmweltSensorMessage* msg) {
    _packetsReceived++;
    
    // Check for sequence gaps (packet loss detection)
    if (_lastSequence > 0 && msg->header.sequence != (_lastSequence + 1) % 256) {
        uint8_t expected = (_lastSequence + 1) % 256;
        uint8_t gap = (msg->header.sequence - expected) % 256;
        if (gap > 0 && gap < 100) {  // Reasonable gap check
            _packetsDropped += gap;
        }
    }
    _lastSequence = msg->header.sequence;
    
    // Store MAC address
    memcpy(_umweltData.nodeMac, mac, 6);
    
    // ════════════════════════════════════════════════════════════
    // DECODE SENSOR DATA (matching HydroProtocol.h exactly!)
    // ════════════════════════════════════════════════════════════
    
    // SHT31 - Temperature & Humidity
    _umweltData.temperature = msg->temperature / 100.0f;    // °C * 100 → °C
    _umweltData.humidity = msg->humidity / 100.0f;          // % * 100 → %
    
    // Calculated values
    _umweltData.vpd = msg->vpd / 1000.0f;                   // kPa * 1000 → kPa
    _umweltData.dewPoint = msg->dewPoint / 100.0f;          // °C * 100 → °C
    
    // MLX90614 - Leaf Temperature
    _umweltData.leafTemp = msg->leafTemp / 100.0f;          // °C * 100 → °C
    _umweltData.leafTempDiff = msg->leafDiff / 100.0f;      // °C * 100 → °C
    
    // TSL2591 - Light (FIXED: direct values!)
    _umweltData.lux = (float)msg->lux;                      // Direct lux value
    _umweltData.ppfd = (float)msg->ppfd;                    // Direct PPFD (NOT /10!)
    _umweltData.dli = msg->dli / 10.0f;                     // mol/m²/day * 10 → mol/m²/day
    
    // MQ135 - CO2 & Air Quality
    _umweltData.co2 = (float)msg->co2;                      // Direct ppm
    _umweltData.airQuality = (float)msg->airQuality;        // 0-100 index
    _umweltData.mq135Warmed = (msg->sensorFlags & 0x08) != 0;  // Bit 3 = MQ135 valid
    
    // AS7262 - Spectrum (NEW)
    _umweltData.spectrumValid = (msg->specValid != 0);
    if (_umweltData.spectrumValid) {
        _umweltData.specViolet = msg->specViolet / 10.0f;   // µW/cm² * 10 → µW/cm²
        _umweltData.specBlue = msg->specBlue / 10.0f;
        _umweltData.specGreen = msg->specGreen / 10.0f;
        _umweltData.specYellow = msg->specYellow / 10.0f;
        _umweltData.specOrange = msg->specOrange / 10.0f;
        _umweltData.specRed = msg->specRed / 10.0f;
        _umweltData.colorTemp = msg->colorTemp;
        _umweltData.specSensorTemp = (float)msg->specSensorTemp;
    }
    
    // Update status
    _umweltData.timestamp = msg->timestamp;
    _umweltData.lastReceived = millis();
    _umweltData.valid = true;
    _umweltData.nodeOnline = true;
    
    // Add peer if not registered
    if (!isPeerRegistered(mac)) {
        addPeer(mac);
    }
    
    // Notify callback
    if (_dataCallback) {
        _dataCallback(_umweltData);
    }
    
    // Debug output (every 10th packet)
    static uint32_t debugCounter = 0;
    if (++debugCounter % 10 == 0) {
        Serial.printf("[ESP-NOW] Umwelt: %.1f°C, %.0f%%, VPD=%.2f, Leaf=%.1f°C, %dlux, PPFD=%d, CO2=%.0fppm",
                      _umweltData.temperature, _umweltData.humidity,
                      _umweltData.vpd, _umweltData.leafTemp,
                      (int)_umweltData.lux, (int)_umweltData.ppfd, _umweltData.co2);
        if (_umweltData.spectrumValid) {
            Serial.printf(", Spectrum: %dK", _umweltData.colorTemp);
        }
        Serial.println();
    }
}

// ═══════════════════════════════════════════════════════════════
// HANDLE LIGHT STATUS from LightNode (V5.0.27)
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::handleLightStatus(const uint8_t* mac, const LightStatusMessage* msg) {
    _packetsReceived++;
    
    // Store MAC address
    memcpy(_lightData.nodeMac, mac, 6);
    
    // Decode Light Status
    _lightData.mainLightOn = (msg->mainLightOn != 0);
    _lightData.brightness = msg->brightness;
    _lightData.phase = msg->phase;
    _lightData.photoperiod = msg->photoperiod;
    
    _lightData.dli = msg->dli / 10.0f;     // mol/m²/day * 10 → mol/m²/day
    _lightData.kwh = msg->kwh / 10.0f;     // kWh * 10 → kWh
    
    _lightData.uvOn = (msg->uvOn != 0);
    _lightData.irOn = (msg->irOn != 0);
    _lightData.ozoneOn = (msg->ozoneOn != 0);
    _lightData.mode = msg->mode;
    
    // Update status
    _lightData.timestamp = msg->timestamp;
    _lightData.lastReceived = millis();
    _lightData.valid = true;
    _lightData.nodeOnline = true;
    
    // Add peer if not registered
    if (!isPeerRegistered(mac)) {
        addPeer(mac);
    }
    
    // Notify callback
    if (_lightCallback) {
        _lightCallback(_lightData);
    }
    
    // Debug output (every 10th packet)
    static uint32_t lightDebugCounter = 0;
    if (++lightDebugCounter % 10 == 0) {
        Serial.printf("[ESP-NOW] 💡 Light: %s, %d%%, Phase=%d, UV=%d, IR=%d, Ozone=%d, Mode=%d\n",
                      _lightData.mainLightOn ? "ON" : "OFF",
                      _lightData.brightness,
                      _lightData.phase,
                      _lightData.uvOn,
                      _lightData.irOn,
                      _lightData.ozoneOn,
                      _lightData.mode);
    }
}

// ═══════════════════════════════════════════════════════════════
// HANDLE DISCOVERY from Nodes
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::handleDiscovery(const uint8_t* mac, const DiscoveryMessage* msg) {
    char macStr[18];
    snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    
    Serial.printf("[ESP-NOW] 📡 Discovery from %s: %s %s\n",
                  macStr, msg->nodeName, msg->version);
    
    // Add as peer
    if (addPeer(mac)) {
        Serial.printf("[ESP-NOW] ✅ Added %s as peer\n", msg->nodeName);
        
        // Store MAC based on node type
        if (msg->header.nodeId == NODE_ID_UMWELT) {
            memcpy(_umweltData.nodeMac, mac, 6);
        } else if (msg->header.nodeId == NODE_ID_LIGHT) {
            memcpy(_lightData.nodeMac, mac, 6);
        }
        
        // Send discovery response
        sendDiscoveryResponse(mac);
    }
}

// ═══════════════════════════════════════════════════════════════
// HANDLE HEARTBEAT from Nodes
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::handleHeartbeat(const uint8_t* mac, const HydroMsgHeader* header) {
    // Update timestamps based on node type
    if (header->nodeId == NODE_ID_UMWELT) {
        _umweltData.lastReceived = millis();
        _umweltData.nodeOnline = true;
    } else if (header->nodeId == NODE_ID_LIGHT) {
        _lightData.lastReceived = millis();
        _lightData.nodeOnline = true;
    }
    
    // Add peer if not registered
    if (!isPeerRegistered(mac)) {
        addPeer(mac);
    }
}

// ═══════════════════════════════════════════════════════════════
// PEER MANAGEMENT
// ═══════════════════════════════════════════════════════════════
bool ESPNowHandler::addPeer(const uint8_t* mac) {
    if (isPeerRegistered(mac)) {
        return true;  // Already registered
    }
    
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, mac, 6);
    peerInfo.channel = 0;  // Same channel as WiFi
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) == ESP_OK) {
        _peerCount++;
        return true;
    }
    
    return false;
}

bool ESPNowHandler::isPeerRegistered(const uint8_t* mac) {
    return esp_now_is_peer_exist(mac);
}

// ═══════════════════════════════════════════════════════════════
// SEND DISCOVERY RESPONSE
// ═══════════════════════════════════════════════════════════════
void ESPNowHandler::sendDiscoveryResponse(const uint8_t* mac) {
    // Build discovery request message (tells nodes we're the master)
    struct {
        HydroMsgHeader header;
        uint16_t protocolVersion;
        uint8_t requestingNode;
        uint8_t reserved;
    } response;
    
    response.header.type = MSG_DISCOVERY_REQ;
    response.header.nodeId = NODE_ID_WATER;
    response.header.targetId = NODE_ID_BROADCAST;
    response.header.sequence = 0;
    response.protocolVersion = 0x0100;  // V1.0
    response.requestingNode = NODE_ID_WATER;
    response.reserved = 0;
    
    esp_err_t result = esp_now_send(mac, (uint8_t*)&response, sizeof(response));
    
    if (result == ESP_OK) {
        Serial.println("[ESP-NOW] ✅ Discovery response sent");
    } else {
        Serial.printf("[ESP-NOW] ⚠️ Failed to send discovery response: %d\n", result);
    }
}

// ═══════════════════════════════════════════════════════════════
// SEND COMMAND TO NODE (V5.0.27)
// ═══════════════════════════════════════════════════════════════
bool ESPNowHandler::sendCommand(uint8_t targetNode, uint8_t cmd, uint8_t p1, uint16_t p2, int32_t p3) {
    if (!_initialized) {
        Serial.println("[ESP-NOW] ⚠️ Not initialized");
        return false;
    }
    
    // Get target MAC
    const uint8_t* targetMac = nullptr;
    if (targetNode == NODE_ID_LIGHT) {
        targetMac = _lightData.nodeMac;
    } else if (targetNode == NODE_ID_UMWELT) {
        targetMac = _umweltData.nodeMac;
    }
    
    // Check if we have a valid MAC
    bool hasValidMac = false;
    if (targetMac) {
        for (int i = 0; i < 6; i++) {
            if (targetMac[i] != 0) {
                hasValidMac = true;
                break;
            }
        }
    }
    
    if (!hasValidMac) {
        Serial.printf("[ESP-NOW] ⚠️ No MAC for node 0x%02X\n", targetNode);
        return false;
    }
    
    // Build command message
    CommandMessage cmdMsg;
    cmdMsg.header.type = MSG_COMMAND;
    cmdMsg.header.nodeId = NODE_ID_WATER;
    cmdMsg.header.targetId = targetNode;
    cmdMsg.header.sequence = 0;
    cmdMsg.command = cmd;
    cmdMsg.param1 = p1;
    cmdMsg.param2 = p2;
    cmdMsg.param3 = p3;
    
    esp_err_t result = esp_now_send(targetMac, (uint8_t*)&cmdMsg, sizeof(cmdMsg));
    
    if (result == ESP_OK) {
        Serial.printf("[ESP-NOW] ✅ Sent CMD 0x%02X to node 0x%02X\n", cmd, targetNode);
        return true;
    } else {
        Serial.printf("[ESP-NOW] ⚠️ Failed to send command: %d\n", result);
        return false;
    }
}

// ═══════════════════════════════════════════════════════════════
// LIGHT NODE COMMANDS (V5.0.27)
// ═══════════════════════════════════════════════════════════════
bool ESPNowHandler::sendLightOn() {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_ON);
}

bool ESPNowHandler::sendLightOff() {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_OFF);
}

bool ESPNowHandler::sendLightDim(uint8_t brightness) {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_DIM, brightness);
}

bool ESPNowHandler::sendLightUV(bool on) {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_UV, on ? 1 : 0);
}

bool ESPNowHandler::sendLightIR(bool on) {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_IR, on ? 1 : 0);
}

bool ESPNowHandler::sendLightOzone(bool on) {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_OZONE, on ? 1 : 0);
}

bool ESPNowHandler::sendLightMode(uint8_t mode) {
    return sendCommand(NODE_ID_LIGHT, CMD_LIGHT_MODE, mode);
}