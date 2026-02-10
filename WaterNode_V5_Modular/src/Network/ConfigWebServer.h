#ifndef CONFIG_WEBSERVER_H
#define CONFIG_WEBSERVER_H

/**
 * @file ConfigWebServer.h
 * @brief WiFi Configuration Portal WebServer
 * @version 5.0.22
 * 
 * Features:
 * - Runs in AP mode for initial WiFi setup
 * - Web-based network configuration
 * - Network scanning
 * - Status display
 */

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>

// Include WiFiManager for full class definition
#include "WiFiManager.h"

/**
 * ConfigWebServer - WiFi Configuration Portal
 * 
 * Runs on port 80 in AP mode to allow users to configure WiFi credentials
 */
class ConfigWebServer {
public:
    ConfigWebServer(WiFiManager* wifiMgr);
    ~ConfigWebServer();
    
    /**
     * Start the configuration server
     * @param port Port to listen on (default 80)
     * @return true if started successfully
     */
    bool begin(uint16_t port = 80);
    
    /**
     * Stop the configuration server
     */
    void stop();
    
    /**
     * Handle incoming requests - call in loop()
     */
    void handleClient();
    
    /**
     * Check if server is running
     */
    bool isRunning() const { return serverRunning; }
    
private:
    WiFiManager* wifiManager;
    WebServer* server;
    bool serverRunning;
    
    // Request handlers
    void handleRoot();
    void handleScan();
    void handleSave();
    void handleStatus();
    void handleReboot();
    void handleNotFound();
    
    // HTML generation
    String generateHTML();
    String generateCSS();
    String generateJS();
    
    // Helpers
    String getEncryptionType(uint8_t encType);
    String getSignalIcon(int8_t rssi);
};

#endif // CONFIG_WEBSERVER_H