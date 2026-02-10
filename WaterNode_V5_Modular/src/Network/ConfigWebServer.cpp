/*
 * ConfigWebServer.cpp
 * WaterNode V5.0 - WiFi Configuration Web Server
 * 
 * Provides a web interface in AP mode for WiFi configuration.
 * 
 * Author: Andy + Claude
 * Date: November 3, 2025
 * Version: 1.0.0
 */

#include "Network/ConfigWebServer.h"
#include "Config/Config.h"

// Constructor
ConfigWebServer::ConfigWebServer(WiFiManager* wifiMgr) :
    wifiManager(wifiMgr),
    server(nullptr),
    serverRunning(false) {
}

// Destructor
ConfigWebServer::~ConfigWebServer() {
    stop();
}

// ============================================================================
// SERVER CONTROL
// ============================================================================

bool ConfigWebServer::begin(uint16_t port) {
    if (serverRunning) {
        return true;
    }
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[ConfigWeb] Starting server on port %d...\n", port);
    #endif
    
    server = new WebServer(port);
    
    // Setup routes
    server->on("/", [this]() { handleRoot(); });
    server->on("/scan", HTTP_GET, [this]() { handleScan(); });
    server->on("/save", HTTP_POST, [this]() { handleSave(); });
    server->on("/status", HTTP_GET, [this]() { handleStatus(); });
    server->on("/reboot", HTTP_POST, [this]() { handleReboot(); });
    server->onNotFound([this]() { handleNotFound(); });
    
    server->begin();
    serverRunning = true;
    
    #if WN_DEBUG_NETWORK
    Serial.println("[ConfigWeb] Server started successfully");
    Serial.printf("[ConfigWeb] Access at: http://%s\n", WiFi.softAPIP().toString().c_str());
    #endif
    
    return true;
}

void ConfigWebServer::stop() {
    if (server) {
        server->stop();
        delete server;
        server = nullptr;
    }
    serverRunning = false;
    
    #if WN_DEBUG_NETWORK
    Serial.println("[ConfigWeb] Server stopped");
    #endif
}

void ConfigWebServer::handleClient() {
    if (server && serverRunning) {
        server->handleClient();
    }
}

// ============================================================================
// REQUEST HANDLERS
// ============================================================================

void ConfigWebServer::handleRoot() {
    #if WN_DEBUG_NETWORK
    Serial.println("[ConfigWeb] Serving root page");
    #endif
    
    String html = generateHTML();
    server->send(200, "text/html", html);
}

void ConfigWebServer::handleScan() {
    #if WN_DEBUG_NETWORK
    Serial.println("[ConfigWeb] Scanning networks...");
    #endif
    
    int n = wifiManager->scanNetworks();
    
    // Build JSON response
    String json = "{\"networks\":[";
    
    for (int i = 0; i < n; i++) {
        if (i > 0) json += ",";
        
        String ssid = wifiManager->getScannedSSID(i);
        int8_t rssi = wifiManager->getScannedRSSI(i);
        uint8_t encType = wifiManager->getScannedEncryption(i);
        
        json += "{";
        json += "\"ssid\":\"" + ssid + "\",";
        json += "\"rssi\":" + String(rssi) + ",";
        json += "\"encryption\":\"" + getEncryptionType(encType) + "\",";
        json += "\"icon\":\"" + getSignalIcon(rssi) + "\"";
        json += "}";
    }
    
    json += "],\"count\":" + String(n) + "}";
    
    server->send(200, "application/json", json);
    
    #if WN_DEBUG_NETWORK
    Serial.printf("[ConfigWeb] Sent %d networks\n", n);
    #endif
}

void ConfigWebServer::handleSave() {
    #if WN_DEBUG_NETWORK
    Serial.println("[ConfigWeb] Saving network configuration...");
    #endif
    
    // Get form data
    String ssid = server->arg("ssid");
    String password = server->arg("password");
    String priorityStr = server->arg("priority");
    String useStaticStr = server->arg("useStatic");
    
    // Validate
    if (ssid.length() == 0) {
        server->send(400, "application/json", "{\"success\":false,\"message\":\"SSID required\"}");
        return;
    }
    
    uint8_t priority = priorityStr.length() > 0 ? priorityStr.toInt() : 100;
    
    // Add network
    bool success = wifiManager->addNetwork(ssid.c_str(), password.c_str(), priority);
    
    // Optional: Static IP configuration
    if (useStaticStr == "true" && server->hasArg("staticIP")) {
        String staticIP = server->arg("staticIP");
        String gateway = server->arg("gateway");
        String subnet = server->arg("subnet");
        
        IPAddress ip, gw, sn;
        if (ip.fromString(staticIP) && gw.fromString(gateway) && sn.fromString(subnet)) {
            wifiManager->setStaticIP(ssid.c_str(), ip, gw, sn);
        }
    }
    
    if (success) {
        #if WN_DEBUG_NETWORK
        Serial.printf("[ConfigWeb] Network '%s' saved successfully\n", ssid.c_str());
        #endif
        
        server->send(200, "application/json", 
            "{\"success\":true,\"message\":\"Network saved! Rebooting in 3 seconds...\"}");
        
        // Schedule reboot to connect to new network
        delay(3000);
        ESP.restart();
    } else {
        server->send(500, "application/json", 
            "{\"success\":false,\"message\":\"Failed to save network\"}");
    }
}

void ConfigWebServer::handleStatus() {
    NetworkInfo info;
    wifiManager->getNetworkInfo(info);
    
    String json = "{";
    json += "\"apMode\":" + String(info.isAPMode ? "true" : "false") + ",";
    json += "\"ssid\":\"" + String(info.ssid) + "\",";
    json += "\"ip\":\"" + info.ip.toString() + "\",";
    json += "\"mac\":\"" + String(info.mac) + "\"";
    json += "}";
    
    server->send(200, "application/json", json);
}

void ConfigWebServer::handleReboot() {
    server->send(200, "application/json", "{\"success\":true,\"message\":\"Rebooting...\"}");
    delay(1000);
    ESP.restart();
}

void ConfigWebServer::handleNotFound() {
    // Captive portal redirect
    String html = "<!DOCTYPE html><html><head>";
    html += "<meta http-equiv='refresh' content='0; url=/'>";
    html += "</head><body>Redirecting...</body></html>";
    server->send(200, "text/html", html);
}

// ============================================================================
// HTML GENERATION
// ============================================================================

String ConfigWebServer::generateHTML() {
    String html = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>WaterNode WiFi Setup</title>
    <style>)rawliteral";
    
    html += generateCSS();
    
    html += R"rawliteral(
    </style>
</head>
<body>
    <div class="container">
        <div class="header">
            <h1>💧 WaterNode V5.0</h1>
            <p>WiFi Configuration</p>
        </div>
        
        <div class="status-box">
            <div class="status-icon">📡</div>
            <div class="status-text">
                <strong>Access Point Mode</strong><br>
                Connect your device to configure WiFi
            </div>
        </div>
        
        <div class="section">
            <button onclick="scanNetworks()" class="btn btn-primary btn-block" id="scanBtn">
                🔍 Scan for Networks
            </button>
        </div>
        
        <div id="networkList" class="network-list"></div>
        
        <div id="configForm" class="section" style="display:none;">
            <h3>Configure Network</h3>
            <form onsubmit="saveNetwork(event)">
                <div class="form-group">
                    <label>Network Name (SSID)</label>
                    <input type="text" id="ssid" required readonly>
                </div>
                
                <div class="form-group">
                    <label>Password</label>
                    <input type="password" id="password" placeholder="Enter WiFi password">
                    <small>Leave empty for open networks</small>
                </div>
                
                <div class="form-group">
                    <label>Priority (0-255)</label>
                    <input type="number" id="priority" value="100" min="0" max="255">
                    <small>Higher values = higher priority</small>
                </div>
                
                <details class="advanced">
                    <summary>⚙️ Advanced Settings</summary>
                    <div class="form-group">
                        <label>
                            <input type="checkbox" id="useStatic" onchange="toggleStaticIP()">
                            Use Static IP
                        </label>
                    </div>
                    <div id="staticIPFields" style="display:none;">
                        <div class="form-group">
                            <label>IP Address</label>
                            <input type="text" id="staticIP" placeholder="192.168.1.100">
                        </div>
                        <div class="form-group">
                            <label>Gateway</label>
                            <input type="text" id="gateway" placeholder="192.168.1.1">
                        </div>
                        <div class="form-group">
                            <label>Subnet Mask</label>
                            <input type="text" id="subnet" value="255.255.255.0">
                        </div>
                    </div>
                </details>
                
                <button type="submit" class="btn btn-success btn-block">
                    💾 Save & Connect
                </button>
                <button type="button" onclick="cancelConfig()" class="btn btn-secondary btn-block">
                    Cancel
                </button>
            </form>
        </div>
        
        <div id="message" class="message"></div>
        
        <div class="footer">
            <small>
                AP SSID: <strong>WaterNode_Config</strong><br>
                AP IP: <strong>192.168.4.1</strong>
            </small>
        </div>
    </div>
    
    <script>)rawliteral";
    
    html += generateJS();
    
    html += R"rawliteral(
    </script>
</body>
</html>
)rawliteral";
    
    return html;
}

String ConfigWebServer::generateCSS() {
    return R"rawliteral(
        * {
            margin: 0;
            padding: 0;
            box-sizing: border-box;
        }
        
        body {
            font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Arial, sans-serif;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            min-height: 100vh;
            padding: 20px;
        }
        
        .container {
            max-width: 600px;
            margin: 0 auto;
            background: white;
            border-radius: 16px;
            box-shadow: 0 20px 60px rgba(0,0,0,0.3);
            overflow: hidden;
        }
        
        .header {
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            color: white;
            padding: 30px 20px;
            text-align: center;
        }
        
        .header h1 {
            font-size: 28px;
            margin-bottom: 5px;
        }
        
        .header p {
            opacity: 0.9;
            font-size: 14px;
        }
        
        .status-box {
            display: flex;
            align-items: center;
            padding: 20px;
            background: #f0f4ff;
            border-bottom: 1px solid #e0e8ff;
        }
        
        .status-icon {
            font-size: 40px;
            margin-right: 15px;
        }
        
        .status-text {
            flex: 1;
            font-size: 14px;
            color: #4a5568;
        }
        
        .section {
            padding: 20px;
        }
        
        .network-list {
            max-height: 400px;
            overflow-y: auto;
        }
        
        .network-item {
            display: flex;
            align-items: center;
            padding: 15px 20px;
            border-bottom: 1px solid #e2e8f0;
            cursor: pointer;
            transition: background 0.2s;
        }
        
        .network-item:hover {
            background: #f7fafc;
        }
        
        .network-icon {
            font-size: 24px;
            margin-right: 15px;
        }
        
        .network-info {
            flex: 1;
        }
        
        .network-ssid {
            font-weight: 600;
            color: #2d3748;
            margin-bottom: 3px;
        }
        
        .network-details {
            font-size: 12px;
            color: #718096;
        }
        
        .network-lock {
            font-size: 18px;
            color: #718096;
        }
        
        .form-group {
            margin-bottom: 20px;
        }
        
        .form-group label {
            display: block;
            margin-bottom: 8px;
            font-weight: 600;
            color: #2d3748;
            font-size: 14px;
        }
        
        .form-group input[type="text"],
        .form-group input[type="password"],
        .form-group input[type="number"] {
            width: 100%;
            padding: 12px;
            border: 2px solid #e2e8f0;
            border-radius: 8px;
            font-size: 14px;
            transition: border-color 0.2s;
        }
        
        .form-group input:focus {
            outline: none;
            border-color: #667eea;
        }
        
        .form-group small {
            display: block;
            margin-top: 5px;
            font-size: 12px;
            color: #718096;
        }
        
        .btn {
            padding: 12px 20px;
            border: none;
            border-radius: 8px;
            font-size: 14px;
            font-weight: 600;
            cursor: pointer;
            transition: all 0.2s;
        }
        
        .btn-block {
            width: 100%;
            margin-bottom: 10px;
        }
        
        .btn-primary {
            background: #667eea;
            color: white;
        }
        
        .btn-primary:hover {
            background: #5568d3;
            transform: translateY(-2px);
            box-shadow: 0 5px 15px rgba(102, 126, 234, 0.4);
        }
        
        .btn-success {
            background: #48bb78;
            color: white;
        }
        
        .btn-success:hover {
            background: #38a169;
        }
        
        .btn-secondary {
            background: #cbd5e0;
            color: #2d3748;
        }
        
        .btn-secondary:hover {
            background: #a0aec0;
        }
        
        .btn:disabled {
            opacity: 0.5;
            cursor: not-allowed;
        }
        
        .advanced {
            margin-top: 20px;
            padding: 15px;
            background: #f7fafc;
            border-radius: 8px;
        }
        
        .advanced summary {
            cursor: pointer;
            font-weight: 600;
            color: #4a5568;
            user-select: none;
        }
        
        .message {
            margin: 20px;
            padding: 15px;
            border-radius: 8px;
            display: none;
        }
        
        .message.success {
            background: #c6f6d5;
            color: #22543d;
            border: 1px solid #9ae6b4;
            display: block;
        }
        
        .message.error {
            background: #fed7d7;
            color: #742a2a;
            border: 1px solid #fc8181;
            display: block;
        }
        
        .footer {
            text-align: center;
            padding: 20px;
            background: #f7fafc;
            color: #718096;
            border-top: 1px solid #e2e8f0;
        }
        
        .spinner {
            display: inline-block;
            width: 16px;
            height: 16px;
            border: 2px solid #fff;
            border-top-color: transparent;
            border-radius: 50%;
            animation: spin 0.6s linear infinite;
        }
        
        @keyframes spin {
            to { transform: rotate(360deg); }
        }
    )rawliteral";
}

String ConfigWebServer::generateJS() {
    return R"rawliteral(
        let networks = [];
        let selectedSSID = '';
        
        function scanNetworks() {
            const btn = document.getElementById('scanBtn');
            const list = document.getElementById('networkList');
            
            btn.disabled = true;
            btn.innerHTML = '<span class="spinner"></span> Scanning...';
            list.innerHTML = '';
            
            fetch('/scan')
                .then(response => response.json())
                .then(data => {
                    networks = data.networks;
                    displayNetworks();
                    btn.disabled = false;
                    btn.innerHTML = '🔍 Scan for Networks';
                })
                .catch(error => {
                    console.error('Scan failed:', error);
                    showMessage('Scan failed. Please try again.', 'error');
                    btn.disabled = false;
                    btn.innerHTML = '🔍 Scan for Networks';
                });
        }
        
        function displayNetworks() {
            const list = document.getElementById('networkList');
            list.innerHTML = '';
            
            if (networks.length === 0) {
                list.innerHTML = '<div class="section"><p style="text-align:center;color:#718096;">No networks found</p></div>';
                return;
            }
            
            networks.forEach(network => {
                const item = document.createElement('div');
                item.className = 'network-item';
                item.onclick = () => selectNetwork(network.ssid, network.encryption);
                
                item.innerHTML = `
                    <div class="network-icon">${network.icon}</div>
                    <div class="network-info">
                        <div class="network-ssid">${network.ssid}</div>
                        <div class="network-details">
                            ${network.rssi} dBm • ${network.encryption}
                        </div>
                    </div>
                    <div class="network-lock">
                        ${network.encryption !== 'Open' ? '🔒' : ''}
                    </div>
                `;
                
                list.appendChild(item);
            });
        }
        
        function selectNetwork(ssid, encryption) {
            selectedSSID = ssid;
            document.getElementById('ssid').value = ssid;
            document.getElementById('password').required = encryption !== 'Open';
            document.getElementById('configForm').style.display = 'block';
            document.getElementById('configForm').scrollIntoView({ behavior: 'smooth' });
        }
        
        function cancelConfig() {
            document.getElementById('configForm').style.display = 'none';
            selectedSSID = '';
        }
        
        function toggleStaticIP() {
            const checked = document.getElementById('useStatic').checked;
            document.getElementById('staticIPFields').style.display = checked ? 'block' : 'none';
        }
        
        function saveNetwork(event) {
            event.preventDefault();
            
            const formData = new FormData();
            formData.append('ssid', document.getElementById('ssid').value);
            formData.append('password', document.getElementById('password').value);
            formData.append('priority', document.getElementById('priority').value);
            
            if (document.getElementById('useStatic').checked) {
                formData.append('useStatic', 'true');
                formData.append('staticIP', document.getElementById('staticIP').value);
                formData.append('gateway', document.getElementById('gateway').value);
                formData.append('subnet', document.getElementById('subnet').value);
            }
            
            const btn = event.target.querySelector('button[type="submit"]');
            btn.disabled = true;
            btn.innerHTML = '<span class="spinner"></span> Saving...';
            
            fetch('/save', {
                method: 'POST',
                body: formData
            })
            .then(response => response.json())
            .then(data => {
                if (data.success) {
                    showMessage(data.message, 'success');
                    setTimeout(() => {
                        showMessage('Connecting to WiFi network...', 'success');
                    }, 1000);
                } else {
                    showMessage(data.message, 'error');
                    btn.disabled = false;
                    btn.innerHTML = '💾 Save & Connect';
                }
            })
            .catch(error => {
                console.error('Save failed:', error);
                showMessage('Failed to save. Please try again.', 'error');
                btn.disabled = false;
                btn.innerHTML = '💾 Save & Connect';
            });
        }
        
        function showMessage(text, type) {
            const msg = document.getElementById('message');
            msg.textContent = text;
            msg.className = 'message ' + type;
            msg.scrollIntoView({ behavior: 'smooth' });
        }
        
        // Auto-scan on page load
        window.addEventListener('load', () => {
            setTimeout(scanNetworks, 500);
        });
    )rawliteral";
}

// ============================================================================
// HELPER FUNCTIONS
// ============================================================================

String ConfigWebServer::getEncryptionType(uint8_t encType) {
    switch (encType) {
        case WIFI_AUTH_OPEN:
            return "Open";
        case WIFI_AUTH_WEP:
            return "WEP";
        case WIFI_AUTH_WPA_PSK:
            return "WPA";
        case WIFI_AUTH_WPA2_PSK:
            return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:
            return "WPA/WPA2";
        case WIFI_AUTH_WPA2_ENTERPRISE:
            return "WPA2-Enterprise";
        default:
            return "Unknown";
    }
}

String ConfigWebServer::getSignalIcon(int8_t rssi) {
    if (rssi >= -50) return "📶";
    if (rssi >= -60) return "📶";
    if (rssi >= -70) return "📶";
    if (rssi >= -80) return "📶";
    return "📶";
}
