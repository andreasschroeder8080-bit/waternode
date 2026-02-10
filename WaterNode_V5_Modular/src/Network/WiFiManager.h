/*
 * WiFiManager.h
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

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <WiFi.h>
#include <IPAddress.h>

// ============================================================================
// CONFIGURATION
// ============================================================================

// Network Limits
#define MAX_NETWORKS 3              // Maximum number of stored networks

// Connection Settings
#define CONNECTION_TIMEOUT 20000    // Timeout for initial connection (ms)
#define RECONNECT_INTERVAL 5000     // Base interval between reconnect attempts (ms)
#define MAX_RECONNECT_ATTEMPTS 5    // Max attempts before starting AP mode

// Hostname & mDNS
#define WIFI_HOSTNAME "waternode"   // Network hostname
#define MDNS_HOSTNAME "waternode"   // mDNS name (waternode.local)

// Access Point Settings (Fallback)
#define AP_SSID "WaterNode_Config"  // AP SSID when no connection
#define AP_PASSWORD "waternode123"  // AP password (min 8 chars, or empty for open)
#define AP_CHANNEL 6                // AP WiFi channel
#define AP_MAX_CONNECTIONS 4        // Max simultaneous AP clients

// AP Default IP Configuration
const IPAddress AP_IP(192, 168, 4, 1);           // AP IP address
const IPAddress AP_GATEWAY(192, 168, 4, 1);      // AP gateway
const IPAddress AP_SUBNET(255, 255, 255, 0);     // AP subnet mask

// ============================================================================
// ENUMERATIONS
// ============================================================================

enum class WiFiConnectionStatus : uint8_t {
    DISCONNECTED = 0,
    CONNECTING,
    CONNECTED,
    AP_MODE,
    ERROR,
    INITIALIZED
};

// ============================================================================
// STRUCTURES
// ============================================================================

struct NetworkConfig {
    char ssid[33];                  // WiFi SSID (max 32 chars + null)
    char password[64];              // WiFi password (max 63 chars + null)
    uint8_t priority;               // Connection priority (0-255, higher = better)
    bool useStaticIP;               // Use static IP instead of DHCP
    IPAddress staticIP;             // Static IP address
    IPAddress gateway;              // Gateway IP
    IPAddress subnet;               // Subnet mask
    IPAddress dns1;                 // Primary DNS
    IPAddress dns2;                 // Secondary DNS
    unsigned long lastConnected;    // Last successful connection timestamp
    uint32_t successfulConnections; // Number of successful connections
    uint32_t failedAttempts;        // Number of failed attempts
};

struct NetworkInfo {
    bool isConnected;               // Currently connected to WiFi
    bool isAPMode;                  // AP mode active
    char ssid[33];                  // Current SSID
    IPAddress ip;                   // Current IP address
    IPAddress gateway;              // Gateway IP
    IPAddress subnet;               // Subnet mask
    IPAddress dns;                  // DNS server
    int8_t rssi;                    // Signal strength (dBm)
    uint8_t signalPercent;          // Signal strength (0-100%)
    char signalQuality[16];         // Signal quality text
    char mac[18];                   // MAC address
    uint8_t reconnectAttempts;      // Current reconnect attempt count
};

// ============================================================================
// WIFI MANAGER CLASS
// ============================================================================

class WiFiManager {
public:
    // Constructor & Destructor
    WiFiManager();
    ~WiFiManager();
    
    // Initialization
    bool begin();
    
    // Network Management
    bool addNetwork(const char* ssid, const char* password, uint8_t priority = 100);
    bool removeNetwork(const char* ssid);
    bool setStaticIP(const char* ssid, IPAddress ip, IPAddress gateway, 
                     IPAddress subnet, 
                     IPAddress dns1 = IPAddress(8, 8, 8, 8),
                     IPAddress dns2 = IPAddress(8, 8, 4, 4));
    
    // Connection Management
    bool connect(unsigned long timeout = CONNECTION_TIMEOUT);
    bool connectToNetwork(int networkIndex, unsigned long timeout = CONNECTION_TIMEOUT);
    void disconnect();
    bool reconnect();
    
    // Auto-Reconnect
    void update();  // Call this in main loop!
    unsigned long calculateBackoff();
    
    // Access Point Mode (Fallback)
    bool startAPMode();
    void stopAPMode();
    bool isAPMode() const { return apModeActive; }
    
    // Status & Info
    bool isConnected() const;
    WiFiConnectionStatus getStatus() const;
    const char* getStatusString() const;
    IPAddress getIP() const;
    const char* getSSID() const;
    int8_t getRSSI() const;
    const char* getSignalQuality() const;
    uint8_t getSignalPercent() const;
    String getMAC() const;
    void getNetworkInfo(NetworkInfo& info) const;
    
    // Storage (NVS)
    void loadNetworksFromStorage();
    void saveNetworksToStorage();
    void clearStoredNetworks();
    
    // Utility
    void printNetworkList() const;
    void printStatus() const;
    
    // Network Scanning
    int scanNetworks();
    int getScannedNetworkCount() const;
    String getScannedSSID(int index) const;
    int8_t getScannedRSSI(int index) const;
    uint8_t getScannedEncryption(int index) const;
    bool hasConfiguredNetworks() const;
    
private:
    // Network Configuration
    NetworkConfig networks[MAX_NETWORKS];
    int currentNetworkIndex;
    
    // Connection State
    WiFiConnectionStatus connectionStatus;
    uint8_t reconnectAttempts;
    unsigned long lastReconnectAttempt;
    bool apModeActive;
    
    // Signal Monitoring
    int8_t currentRSSI;
    unsigned long lastConnectionCheck;
    
    // Private Methods
    bool initializeMDNS();
    int findBestNetwork() const;
};

#endif // WIFI_MANAGER_H