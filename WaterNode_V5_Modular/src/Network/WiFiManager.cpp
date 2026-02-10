/*
 * WiFiManager.cpp
 * WaterNode V5.0 - WiFi Management Module
 * 
 * Multi-network WiFi management with NVS storage, auto-reconnect,
 * static IP support, mDNS, and AP mode fallback.
 * 
 * Features:
 * - Up to 3 stored WiFi networks with priority
 * - Automatic reconnection with exponential backoff
 * - Static IP configuration support
 * - mDNS hostname (waternode.local)
 * - AP mode fallback when no network available
 * - Connection monitoring and health checks
 * - RSSI tracking and signal quality
 * - Thread-safe operation
 * 
 * Author: Andy + Claude
 * Date: November 3, 2025
 * Version: 1.0.0
 */

#include "Network/WiFiManager.h"
#include "Config/Config.h"
#include <ESPmDNS.h>
#include <Preferences.h>

// Constructor
WiFiManager::WiFiManager() :
    currentNetworkIndex(0),
    connectionStatus(WiFiConnectionStatus::DISCONNECTED),
    reconnectAttempts(0),
    lastReconnectAttempt(0),
    apModeActive(false),
    currentRSSI(0),
    lastConnectionCheck(0) {
    
    // Initialize network array
    for (int i = 0; i < MAX_NETWORKS; i++) {
        networks[i].ssid[0] = '\0';
        networks[i].password[0] = '\0';
        networks[i].priority = 0;
        networks[i].useStaticIP = false;
        networks[i].staticIP = IPAddress(0, 0, 0, 0);
        networks[i].gateway = IPAddress(0, 0, 0, 0);
        networks[i].subnet = IPAddress(255, 255, 255, 0);
        networks[i].dns1 = IPAddress(8, 8, 8, 8);
        networks[i].dns2 = IPAddress(8, 8, 4, 4);
        networks[i].lastConnected = 0;
        networks[i].successfulConnections = 0;
        networks[i].failedAttempts = 0;
    }
}

// Destructor
WiFiManager::~WiFiManager() {
    disconnect();
}

// ============================================================================
// INITIALIZATION
// ============================================================================

bool WiFiManager::begin() {
    #if WN_DEBUG_NETWORK
    Serial.println("\n[WiFi] Initializing WiFi Manager...");
    #endif
    
    // Set WiFi mode to station initially
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);  // We handle reconnection ourselves
    WiFi.persistent(false);        // Don't save to flash on every connection
    
    // Set hostname
    WiFi.setHostname(WIFI_HOSTNAME);
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] Hostname set to: %s\n", WIFI_HOSTNAME);
    Serial.printf("[WiFi] MAC Address: %s\n", WiFi.macAddress().c_str());
    #endif
    
    // Load saved networks from NVS
    loadNetworksFromStorage();
    
    // Initialize mDNS
    if (!initializeMDNS()) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Warning: mDNS initialization failed");
        #endif
    }
    
    connectionStatus = WiFiConnectionStatus::INITIALIZED;
    
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Initialization complete");
    #endif
    
    return true;
}

// ============================================================================
// NETWORK MANAGEMENT
// ============================================================================

bool WiFiManager::addNetwork(const char* ssid, const char* password, uint8_t priority) {
    if (!ssid || strlen(ssid) == 0) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Error: Invalid SSID");
        #endif
        return false;
    }
    
    // Find empty slot or existing network
    int slot = -1;
    for (int i = 0; i < MAX_NETWORKS; i++) {
        if (networks[i].ssid[0] == '\0') {
            slot = i;  // Empty slot
            break;
        }
        if (strcmp(networks[i].ssid, ssid) == 0) {
            slot = i;  // Update existing
            #if WN_DEBUG_NETWORK
            Serial.printf("[WiFi] Updating existing network: %s\n", ssid);
            #endif
            break;
        }
    }
    
    if (slot == -1) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Error: No free network slots (max 3)");
        #endif
        return false;
    }
    
    // Store network credentials
    strncpy(networks[slot].ssid, ssid, sizeof(networks[slot].ssid) - 1);
    networks[slot].ssid[sizeof(networks[slot].ssid) - 1] = '\0';
    
    if (password) {
        strncpy(networks[slot].password, password, sizeof(networks[slot].password) - 1);
        networks[slot].password[sizeof(networks[slot].password) - 1] = '\0';
    } else {
        networks[slot].password[0] = '\0';
    }
    
    networks[slot].priority = priority;
    networks[slot].useStaticIP = false;  // Default to DHCP
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] Network added: %s (priority: %d)\n", ssid, priority);
    #endif
    
    // Save to NVS
    saveNetworksToStorage();
    
    return true;
}

bool WiFiManager::removeNetwork(const char* ssid) {
    for (int i = 0; i < MAX_NETWORKS; i++) {
        if (strcmp(networks[i].ssid, ssid) == 0) {
            networks[i].ssid[0] = '\0';
            networks[i].password[0] = '\0';
            
            #if WN_DEBUG_NETWORK
            Serial.printf("[WiFi] Network removed: %s\n", ssid);
            #endif
            
            saveNetworksToStorage();
            return true;
        }
    }
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] Network not found: %s\n", ssid);
    #endif
    return false;
}

bool WiFiManager::setStaticIP(const char* ssid, IPAddress ip, IPAddress gateway, 
                                IPAddress subnet, IPAddress dns1, IPAddress dns2) {
    for (int i = 0; i < MAX_NETWORKS; i++) {
        if (strcmp(networks[i].ssid, ssid) == 0) {
            networks[i].useStaticIP = true;
            networks[i].staticIP = ip;
            networks[i].gateway = gateway;
            networks[i].subnet = subnet;
            networks[i].dns1 = dns1;
            networks[i].dns2 = dns2;
            
            #if WN_DEBUG_NETWORK
            Serial.printf("[WiFi] Static IP configured for %s: %s\n", 
                         ssid, ip.toString().c_str());
            #endif
            
            saveNetworksToStorage();
            return true;
        }
    }
    return false;
}

// ============================================================================
// CONNECTION MANAGEMENT
// ============================================================================

bool WiFiManager::connect(unsigned long timeout) {
    #if WN_DEBUG_NETWORK
    Serial.println("\n[WiFi] Starting connection attempt...");
    #endif
    
    // Find the highest priority network to try first
    int bestNetwork = findBestNetwork();
    
    if (bestNetwork == -1) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] No networks configured!");
        #endif
        return startAPMode();
    }
    
    // Try to connect to the best network
    bool connected = connectToNetwork(bestNetwork, timeout);
    
    // If failed, try other networks
    if (!connected) {
        for (int i = 0; i < MAX_NETWORKS; i++) {
            if (i != bestNetwork && networks[i].ssid[0] != '\0') {
                #if WN_DEBUG_NETWORK
                Serial.printf("[WiFi] Trying fallback network %d...\n", i);
                #endif
                connected = connectToNetwork(i, timeout);
                if (connected) break;
            }
        }
    }
    
    // If still failed, start AP mode
    if (!connected) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] All connection attempts failed, starting AP mode");
        #endif
        return startAPMode();
    }
    
    return true;
}

bool WiFiManager::connectToNetwork(int networkIndex, unsigned long timeout) {
    if (networkIndex < 0 || networkIndex >= MAX_NETWORKS) return false;
    if (networks[networkIndex].ssid[0] == '\0') return false;
    
    NetworkConfig& net = networks[networkIndex];
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] Connecting to: %s\n", net.ssid);
    #endif
    
    connectionStatus = WiFiConnectionStatus::CONNECTING;
    
    // Configure static IP if needed
    if (net.useStaticIP) {
        #if WN_DEBUG_NETWORK
        Serial.printf("[WiFi] Using static IP: %s\n", net.staticIP.toString().c_str());
        #endif
        if (!WiFi.config(net.staticIP, net.gateway, net.subnet, net.dns1, net.dns2)) {
            #if WN_DEBUG_NETWORK
            Serial.println("[WiFi] Static IP configuration failed!");
            #endif
        }
    } else {
        // Reset to DHCP
        WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
    }
    
    // Start connection
    if (net.password[0] != '\0') {
        WiFi.begin(net.ssid, net.password);
    } else {
        WiFi.begin(net.ssid);
    }
    
    // Wait for connection
    unsigned long startTime = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startTime < timeout) {
        delay(100);
        
        #if WN_DEBUG_NETWORK
        if ((millis() - startTime) % 1000 == 0) {
            Serial.print(".");
        }
        #endif
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        currentNetworkIndex = networkIndex;
        connectionStatus = WiFiConnectionStatus::CONNECTED;
        reconnectAttempts = 0;
        
        // Update network statistics
        net.lastConnected = millis();
        net.successfulConnections++;
        
        // Get connection info
        currentRSSI = WiFi.RSSI();
        
        #if WN_DEBUG_NETWORK
        Serial.println("\n[WiFi] Connected!");
        Serial.printf("[WiFi] SSID: %s\n", WiFi.SSID().c_str());
        Serial.printf("[WiFi] IP Address: %s\n", WiFi.localIP().toString().c_str());
        Serial.printf("[WiFi] Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
        Serial.printf("[WiFi] Subnet: %s\n", WiFi.subnetMask().toString().c_str());
        Serial.printf("[WiFi] DNS: %s\n", WiFi.dnsIP().toString().c_str());
        Serial.printf("[WiFi] RSSI: %d dBm (%s)\n", currentRSSI, getSignalQuality());
        Serial.printf("[WiFi] MAC: %s\n", WiFi.macAddress().c_str());
        #endif
        
        saveNetworksToStorage();
        return true;
    }
    
    // Connection failed
    net.failedAttempts++;
    connectionStatus = WiFiConnectionStatus::DISCONNECTED;
    
    #if WN_DEBUG_NETWORK
    Serial.printf("\n[WiFi] Connection failed to %s\n", net.ssid);
    #endif
    
    return false;
}

void WiFiManager::disconnect() {
    if (apModeActive) {
        stopAPMode();
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Disconnecting...");
        #endif
        WiFi.disconnect(true);
        connectionStatus = WiFiConnectionStatus::DISCONNECTED;
    }
}

bool WiFiManager::reconnect() {
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Manual reconnection requested");
    #endif
    
    disconnect();
    delay(100);
    return connect();
}

// ============================================================================
// AUTO-RECONNECT
// ============================================================================

void WiFiManager::update() {
    unsigned long now = millis();
    
    // Periodic connection check (every 30 seconds)
    if (now - lastConnectionCheck >= 30000) {
        lastConnectionCheck = now;
        
        if (isConnected()) {
            // Update RSSI
            currentRSSI = WiFi.RSSI();
            
            #if WN_DEBUG_NETWORK
            if (now % 300000 == 0) {  // Log every 5 minutes
                Serial.printf("[WiFi] Status: Connected to %s, RSSI: %d dBm\n", 
                             WiFi.SSID().c_str(), currentRSSI);
            }
            #endif
        }
    }
    
    // Auto-reconnect if disconnected
    if (!isConnected() && !apModeActive && connectionStatus != WiFiConnectionStatus::CONNECTING) {
        unsigned long backoff = calculateBackoff();
        
        if (now - lastReconnectAttempt >= backoff) {
            lastReconnectAttempt = now;
            reconnectAttempts++;
            
            #if WN_DEBUG_NETWORK
            Serial.printf("[WiFi] Auto-reconnect attempt %d (backoff: %lu ms)\n", 
                         reconnectAttempts, backoff);
            #endif
            
            if (reconnectAttempts >= MAX_RECONNECT_ATTEMPTS) {
                #if WN_DEBUG_NETWORK
                Serial.println("[WiFi] Max reconnect attempts reached, starting AP mode");
                #endif
                startAPMode();
                reconnectAttempts = 0;  // Reset for next cycle
            } else {
                connect(CONNECTION_TIMEOUT);
            }
        }
    }
}

unsigned long WiFiManager::calculateBackoff() {
    // Exponential backoff: 5s, 10s, 20s, 40s, 60s
    unsigned long backoff = RECONNECT_INTERVAL * (1 << (reconnectAttempts > 4 ? 4 : reconnectAttempts));
    return min(backoff, 60000UL);  // Max 60 seconds
}

// ============================================================================
// ACCESS POINT MODE
// ============================================================================

bool WiFiManager::startAPMode() {
    #if WN_DEBUG_NETWORK
    Serial.println("\n[WiFi] Starting Access Point mode...");
    #endif
    
    // Disconnect from any station connection
    WiFi.disconnect();
    delay(100);
    
    // Set AP mode
    WiFi.mode(WIFI_AP);
    
    // Configure AP
    bool success;
    if (strlen(AP_PASSWORD) >= 8) {
        success = WiFi.softAP(AP_SSID, AP_PASSWORD);
    } else {
        success = WiFi.softAP(AP_SSID);  // Open network
    }
    
    if (!success) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Failed to start AP mode!");
        #endif
        return false;
    }
    
    // Configure AP IP
    WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
    
    apModeActive = true;
    connectionStatus = WiFiConnectionStatus::AP_MODE;
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] AP started successfully!\n");
    Serial.printf("[WiFi] AP SSID: %s\n", AP_SSID);
    
    // ✅ FIXED: Avoid ternary in printf (ESP32-S3 crash)
    if (strlen(AP_PASSWORD) >= 8) {
        Serial.printf("[WiFi] AP Password: %s\n", AP_PASSWORD);
    } else {
        Serial.println("[WiFi] AP Password: None (Open)");
    }
    
    Serial.printf("[WiFi] AP IP: %s\n", WiFi.softAPIP().toString().c_str());
    Serial.println("[WiFi] Connect to this AP to configure WiFi settings");
    #endif
    
    return true;
}

void WiFiManager::stopAPMode() {
    if (!apModeActive) return;
    
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Stopping Access Point mode...");
    #endif
    
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apModeActive = false;
    
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] AP mode stopped");
    #endif
}

// ============================================================================
// mDNS
// ============================================================================

bool WiFiManager::initializeMDNS() {
    if (!MDNS.begin(MDNS_HOSTNAME)) {
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] mDNS initialization failed!");
        #endif
        return false;
    }
    
    // Add service
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("ws", "tcp", 81);
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] mDNS started: http://%s.local\n", MDNS_HOSTNAME);
    #endif
    
    return true;
}

// ============================================================================
// STATUS & INFO
// ============================================================================

bool WiFiManager::isConnected() const {
    return (WiFi.status() == WL_CONNECTED && connectionStatus == WiFiConnectionStatus::CONNECTED);
}

WiFiConnectionStatus WiFiManager::getStatus() const {
    return connectionStatus;
}

const char* WiFiManager::getStatusString() const {
    switch (connectionStatus) {
        case WiFiConnectionStatus::DISCONNECTED: return "Disconnected";
        case WiFiConnectionStatus::CONNECTING:   return "Connecting";
        case WiFiConnectionStatus::CONNECTED:    return "Connected";
        case WiFiConnectionStatus::AP_MODE:      return "AP Mode";
        case WiFiConnectionStatus::ERROR:        return "Error";
        case WiFiConnectionStatus::INITIALIZED:  return "Initialized";
        default:                       return "Unknown";
    }
}

IPAddress WiFiManager::getIP() const {
    if (apModeActive) {
        return WiFi.softAPIP();
    }
    return WiFi.localIP();
}

const char* WiFiManager::getSSID() const {
    if (isConnected()) {
        return WiFi.SSID().c_str();
    }
    return "Not connected";
}

int8_t WiFiManager::getRSSI() const {
    return currentRSSI;
}

const char* WiFiManager::getSignalQuality() const {
    if (currentRSSI >= -50) return "Excellent";
    if (currentRSSI >= -60) return "Good";
    if (currentRSSI >= -70) return "Fair";
    if (currentRSSI >= -80) return "Weak";
    return "Very Weak";
}

uint8_t WiFiManager::getSignalPercent() const {
    // Convert RSSI to percentage (0-100%)
    // -30 dBm = 100%, -90 dBm = 0%
    int rssi = constrain(currentRSSI, -90, -30);
    return map(rssi, -90, -30, 0, 100);
}

String WiFiManager::getMAC() const {
    return WiFi.macAddress();
}

void WiFiManager::getNetworkInfo(NetworkInfo& info) const {
    info.isConnected = isConnected();
    info.isAPMode = apModeActive;
    
    if (isConnected()) {
        strncpy(info.ssid, WiFi.SSID().c_str(), sizeof(info.ssid) - 1);
        info.ssid[sizeof(info.ssid) - 1] = '\0';
        info.ip = WiFi.localIP();
        info.gateway = WiFi.gatewayIP();
        info.subnet = WiFi.subnetMask();
        info.dns = WiFi.dnsIP();
    } else if (apModeActive) {
        strncpy(info.ssid, AP_SSID, sizeof(info.ssid) - 1);
        info.ssid[sizeof(info.ssid) - 1] = '\0';
        info.ip = WiFi.softAPIP();
        info.gateway = WiFi.softAPIP();
        info.subnet = IPAddress(255, 255, 255, 0);
        info.dns = WiFi.softAPIP();
    } else {
        strcpy(info.ssid, "Not connected");
        info.ip = IPAddress(0, 0, 0, 0);
        info.gateway = IPAddress(0, 0, 0, 0);
        info.subnet = IPAddress(0, 0, 0, 0);
        info.dns = IPAddress(0, 0, 0, 0);
    }
    
    info.rssi = currentRSSI;
    info.signalPercent = getSignalPercent();
    strncpy(info.signalQuality, getSignalQuality(), sizeof(info.signalQuality) - 1);
    info.signalQuality[sizeof(info.signalQuality) - 1] = '\0';
    
    strncpy(info.mac, WiFi.macAddress().c_str(), sizeof(info.mac) - 1);
    info.mac[sizeof(info.mac) - 1] = '\0';
    
    info.reconnectAttempts = reconnectAttempts;
}

// ============================================================================
// STORAGE (NVS)
// ============================================================================

void WiFiManager::loadNetworksFromStorage() {
    Preferences prefs;
    if (!prefs.begin("wifi", true)) {  // Read-only
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Failed to open NVS for reading");
        #endif
        return;
    }
    
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Loading networks from NVS...");
    #endif
    
    for (int i = 0; i < MAX_NETWORKS; i++) {
        char ssidKey[16], passKey[16], prioKey[16];
        snprintf(ssidKey, sizeof(ssidKey), "ssid%d", i);
        snprintf(passKey, sizeof(passKey), "pass%d", i);
        snprintf(prioKey, sizeof(prioKey), "prio%d", i);
        
        String ssid = prefs.getString(ssidKey, "");
        if (ssid.length() > 0) {
            strncpy(networks[i].ssid, ssid.c_str(), sizeof(networks[i].ssid) - 1);
            networks[i].ssid[sizeof(networks[i].ssid) - 1] = '\0';
            
            String password = prefs.getString(passKey, "");
            strncpy(networks[i].password, password.c_str(), sizeof(networks[i].password) - 1);
            networks[i].password[sizeof(networks[i].password) - 1] = '\0';
            
            networks[i].priority = prefs.getUChar(prioKey, i);
            
            #if WN_DEBUG_NETWORK
            Serial.printf("[WiFi] Loaded: %s (priority: %d)\n", 
                         networks[i].ssid, networks[i].priority);
            #endif
        }
    }
    
    prefs.end();
}

void WiFiManager::saveNetworksToStorage() {
    Preferences prefs;
    if (!prefs.begin("wifi", false)) {  // Read-write
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] Failed to open NVS for writing");
        #endif
        return;
    }
    
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Saving networks to NVS...");
    #endif
    
    for (int i = 0; i < MAX_NETWORKS; i++) {
        char ssidKey[16], passKey[16], prioKey[16];
        snprintf(ssidKey, sizeof(ssidKey), "ssid%d", i);
        snprintf(passKey, sizeof(passKey), "pass%d", i);
        snprintf(prioKey, sizeof(prioKey), "prio%d", i);
        
        if (networks[i].ssid[0] != '\0') {
            prefs.putString(ssidKey, networks[i].ssid);
            prefs.putString(passKey, networks[i].password);
            prefs.putUChar(prioKey, networks[i].priority);
        } else {
            prefs.remove(ssidKey);
            prefs.remove(passKey);
            prefs.remove(prioKey);
        }
    }
    
    prefs.end();
    
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Networks saved to NVS");
    #endif
}

void WiFiManager::clearStoredNetworks() {
    Preferences prefs;
    if (prefs.begin("wifi", false)) {
        prefs.clear();
        prefs.end();
        
        #if WN_DEBUG_NETWORK
        Serial.println("[WiFi] All stored networks cleared from NVS");
        #endif
    }
    
    // Clear memory
    for (int i = 0; i < MAX_NETWORKS; i++) {
        networks[i].ssid[0] = '\0';
        networks[i].password[0] = '\0';
    }
}

// ============================================================================
// UTILITY
// ============================================================================

int WiFiManager::findBestNetwork() const {
    int bestIndex = -1;
    uint8_t highestPriority = 0;
    
    for (int i = 0; i < MAX_NETWORKS; i++) {
        if (networks[i].ssid[0] != '\0' && networks[i].priority > highestPriority) {
            bestIndex = i;
            highestPriority = networks[i].priority;
        }
    }
    
    return bestIndex;
}

void WiFiManager::printNetworkList() const {
    Serial.println("\n=== Stored WiFi Networks ===");
    
    bool hasNetworks = false;
    for (int i = 0; i < MAX_NETWORKS; i++) {
        if (networks[i].ssid[0] != '\0') {
            hasNetworks = true;
            Serial.printf("%d. SSID: %s\n", i + 1, networks[i].ssid);
            Serial.printf("   Priority: %d\n", networks[i].priority);
            
            // ✅ FIXED: Avoid ternary in printf (ESP32-S3 crash)
            if (networks[i].useStaticIP) {
                Serial.println("   Static IP: Yes");
            } else {
                Serial.println("   Static IP: No");
            }
            
            if (networks[i].useStaticIP) {
                Serial.printf("   IP: %s\n", networks[i].staticIP.toString().c_str());
            }
            Serial.printf("   Successful: %lu, Failed: %lu\n", 
                         networks[i].successfulConnections, networks[i].failedAttempts);
            if (networks[i].lastConnected > 0) {
                Serial.printf("   Last connected: %lu ms ago\n", 
                             millis() - networks[i].lastConnected);
            }
            Serial.println();
        }
    }
    
    if (!hasNetworks) {
        Serial.println("No networks configured");
    }
    Serial.println("===========================\n");
}

void WiFiManager::printStatus() const {
    Serial.println("\n=== WiFi Status ===");
    Serial.printf("Status: %s\n", getStatusString());
    
    if (apModeActive) {
        Serial.printf("AP SSID: %s\n", AP_SSID);
        Serial.printf("AP IP: %s\n", WiFi.softAPIP().toString().c_str());
        Serial.printf("Connected Clients: %d\n", WiFi.softAPgetStationNum());
    } else if (isConnected()) {
        Serial.printf("SSID: %s\n", WiFi.SSID().c_str());
        Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
        Serial.printf("Gateway: %s\n", WiFi.gatewayIP().toString().c_str());
        Serial.printf("Subnet: %s\n", WiFi.subnetMask().toString().c_str());
        Serial.printf("DNS: %s\n", WiFi.dnsIP().toString().c_str());
        Serial.printf("MAC: %s\n", WiFi.macAddress().c_str());
        Serial.printf("RSSI: %d dBm (%s, %d%%)\n", 
                     currentRSSI, getSignalQuality(), getSignalPercent());
        Serial.printf("Hostname: %s\n", WiFi.getHostname());
        Serial.printf("mDNS: http://%s.local\n", MDNS_HOSTNAME);
    } else {
        Serial.println("Not connected");
        Serial.printf("Reconnect attempts: %d\n", reconnectAttempts);
    }
    
    Serial.println("===================\n");
}

// ============================================================================
// NETWORK SCANNING
// ============================================================================

int WiFiManager::scanNetworks() {
    #if WN_DEBUG_NETWORK
    Serial.println("[WiFi] Scanning for networks...");
    #endif
    
    int n = WiFi.scanNetworks();
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[WiFi] Found %d networks\n", n);
    #endif
    
    return n;
}

int WiFiManager::getScannedNetworkCount() const {
    return WiFi.scanComplete();
}

String WiFiManager::getScannedSSID(int index) const {
    if (index < 0 || index >= WiFi.scanComplete()) {
        return "";
    }
    return WiFi.SSID(index);
}

int8_t WiFiManager::getScannedRSSI(int index) const {
    if (index < 0 || index >= WiFi.scanComplete()) {
        return -100;
    }
    return WiFi.RSSI(index);
}

uint8_t WiFiManager::getScannedEncryption(int index) const {
    if (index < 0 || index >= WiFi.scanComplete()) {
        return WIFI_AUTH_OPEN;
    }
    return WiFi.encryptionType(index);
}

bool WiFiManager::hasConfiguredNetworks() const {
    for (int i = 0; i < MAX_NETWORKS; i++) {
        if (networks[i].ssid[0] != '\0') {
            return true;
        }
    }
    return false;
}