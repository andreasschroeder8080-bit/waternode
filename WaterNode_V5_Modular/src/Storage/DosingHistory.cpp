#include "DosingHistory.h"

DosingHistory::DosingHistory()
    : _initialized(false)
    , _bootTimestamp(0)
    , _bootMillis(0)
{
    memset(&_header, 0, sizeof(_header));
}

bool DosingHistory::begin() {
    Serial.println("[DosingHistory] Initializing...");
    
    if (LittleFS.exists(DOSING_HISTORY_FILE)) {
        Serial.println("[DosingHistory] Found existing file");
        if (loadHeader()) {
            if (_header.magic == DOSING_MAGIC_NUMBER && 
                _header.version == 1 &&
                _header.maxEntries == DOSING_MAX_ENTRIES) {
                Serial.printf("[DosingHistory] ✅ Loaded %u entries\n", _header.entryCount);
                _initialized = true;
                return true;
            } else {
                Serial.println("[DosingHistory] ⚠️ Invalid header, reinitializing...");
            }
        }
    }
    
    Serial.println("[DosingHistory] Creating new file...");
    initializeFile();
    _initialized = true;
    return true;
}

void DosingHistory::initializeFile() {
    _header.magic = DOSING_MAGIC_NUMBER;
    _header.version = 1;
    _header.maxEntries = DOSING_MAX_ENTRIES;
    _header.writeIndex = 0;
    _header.entryCount = 0;
    memset(_header.reserved, 0, sizeof(_header.reserved));
    
    File file = LittleFS.open(DOSING_HISTORY_FILE, "w");
    if (!file) {
        Serial.println("[DosingHistory] ❌ Failed to create file!");
        return;
    }
    
    file.write((uint8_t*)&_header, sizeof(DosingHeader));
    
    // Pre-allocate entries
    DosingEntry empty = {0};
    for (uint32_t i = 0; i < DOSING_MAX_ENTRIES; i++) {
        file.write((uint8_t*)&empty, sizeof(DosingEntry));
        if (i % 50 == 0) yield();
    }
    
    file.close();
    Serial.printf("[DosingHistory] ✅ Created file (%u bytes)\n",
                  sizeof(DosingHeader) + DOSING_MAX_ENTRIES * sizeof(DosingEntry));
}

bool DosingHistory::loadHeader() {
    File file = LittleFS.open(DOSING_HISTORY_FILE, "r");
    if (!file) return false;
    
    size_t bytesRead = file.read((uint8_t*)&_header, sizeof(DosingHeader));
    file.close();
    return bytesRead == sizeof(DosingHeader);
}

bool DosingHistory::saveHeader() {
    File file = LittleFS.open(DOSING_HISTORY_FILE, "r+");
    if (!file) return false;
    
    file.seek(0);
    size_t written = file.write((uint8_t*)&_header, sizeof(DosingHeader));
    file.close();
    return written == sizeof(DosingHeader);
}

uint32_t DosingHistory::getFileOffset(uint32_t index) const {
    return sizeof(DosingHeader) + index * sizeof(DosingEntry);
}

bool DosingHistory::writeEntry(uint32_t index, const DosingEntry& entry) {
    File file = LittleFS.open(DOSING_HISTORY_FILE, "r+");
    if (!file) return false;
    
    file.seek(getFileOffset(index));
    size_t written = file.write((uint8_t*)&entry, sizeof(DosingEntry));
    file.close();
    return written == sizeof(DosingEntry);
}

bool DosingHistory::readEntry(uint32_t index, DosingEntry& entry) {
    File file = LittleFS.open(DOSING_HISTORY_FILE, "r");
    if (!file) return false;
    
    file.seek(getFileOffset(index));
    size_t bytesRead = file.read((uint8_t*)&entry, sizeof(DosingEntry));
    file.close();
    return bytesRead == sizeof(DosingEntry);
}

bool DosingHistory::addEntry(uint8_t pumpIndex, float mlDosed, uint16_t durationMs, 
                              DosingReason reason) {
    if (!_initialized) return false;
    if (pumpIndex >= NUM_PUMPS) return false;
    if (mlDosed <= 0) return false;
    
    DosingEntry entry;
    entry.timestamp = getCurrentTimestamp();
    entry.pumpIndex = pumpIndex;
    entry.reason = static_cast<uint8_t>(reason);
    entry.durationMs = durationMs;
    entry.mlDosed = mlDosed;
    memset(entry.reserved, 0, sizeof(entry.reserved));
    
    if (!writeEntry(_header.writeIndex, entry)) {
        Serial.println("[DosingHistory] ❌ Write failed");
        return false;
    }
    
    _header.writeIndex = (_header.writeIndex + 1) % _header.maxEntries;
    if (_header.entryCount < _header.maxEntries) {
        _header.entryCount++;
    }
    
    saveHeader();
    
    Serial.printf("[DosingHistory] ✅ %s: %.1f ml\n", 
                  PUMP_NAMES[pumpIndex], mlDosed);
    return true;
}

uint32_t DosingHistory::getEntries(DosingEntry* entries, uint32_t maxCount, uint32_t hoursBack) {
    if (!_initialized || !entries || maxCount == 0 || _header.entryCount == 0) {
        return 0;
    }
    
    uint32_t currentTime = getCurrentTimestamp();
    uint32_t cutoffTime = 0;
    if (hoursBack > 0) {
        uint32_t cutoffSeconds = hoursBack * 3600;
        cutoffTime = (currentTime > cutoffSeconds) ? (currentTime - cutoffSeconds) : 0;
    }
    
    uint32_t count = 0;
    uint32_t startIndex = (_header.entryCount < _header.maxEntries) ? 0 : _header.writeIndex;
    
    for (uint32_t i = 0; i < _header.entryCount && count < maxCount; i++) {
        uint32_t index = (startIndex + i) % _header.maxEntries;
        
        DosingEntry entry;
        if (readEntry(index, entry)) {
            if (hoursBack == 0 || entry.timestamp >= cutoffTime) {
                entries[count++] = entry;
            }
        }
        if (i % 50 == 0) yield();
    }
    
    return count;
}

DosingStats DosingHistory::getStats(uint32_t hoursBack) {
    DosingStats stats;
    memset(&stats, 0, sizeof(stats));
    
    if (!_initialized || _header.entryCount == 0) return stats;
    
    stats.oldestTimestamp = UINT32_MAX;
    stats.newestTimestamp = 0;
    
    uint32_t currentTime = getCurrentTimestamp();
    uint32_t cutoffTime = 0;
    if (hoursBack > 0) {
        uint32_t cutoffSeconds = hoursBack * 3600;
        cutoffTime = (currentTime > cutoffSeconds) ? (currentTime - cutoffSeconds) : 0;
    }
    
    uint32_t startIndex = (_header.entryCount < _header.maxEntries) ? 0 : _header.writeIndex;
    
    for (uint32_t i = 0; i < _header.entryCount; i++) {
        uint32_t index = (startIndex + i) % _header.maxEntries;
        
        DosingEntry entry;
        if (readEntry(index, entry)) {
            if (hoursBack == 0 || entry.timestamp >= cutoffTime) {
                stats.totalDoses++;
                stats.totalVolume += entry.mlDosed;
                
                if (entry.pumpIndex < NUM_PUMPS) {
                    stats.pumps[entry.pumpIndex].count++;
                    stats.pumps[entry.pumpIndex].totalMl += entry.mlDosed;
                    if (entry.timestamp > stats.pumps[entry.pumpIndex].lastTimestamp) {
                        stats.pumps[entry.pumpIndex].lastTimestamp = entry.timestamp;
                    }
                }
                
                if (entry.timestamp < stats.oldestTimestamp) stats.oldestTimestamp = entry.timestamp;
                if (entry.timestamp > stats.newestTimestamp) stats.newestTimestamp = entry.timestamp;
            }
        }
        if (i % 50 == 0) yield();
    }
    
    return stats;
}

DosingStats DosingHistory::getTodayStats() {
    // Get stats for last 24 hours
    return getStats(24);
}

void DosingHistory::exportCSV(String& output, uint32_t hoursBack) {
    output = "Timestamp,DateTime,Pump,PumpName,Volume_ml,Duration_ms,Reason\n";
    
    if (!_initialized || _header.entryCount == 0) return;
    
    uint32_t currentTime = getCurrentTimestamp();
    uint32_t cutoffTime = 0;
    if (hoursBack > 0) {
        uint32_t cutoffSeconds = hoursBack * 3600;
        cutoffTime = (currentTime > cutoffSeconds) ? (currentTime - cutoffSeconds) : 0;
    }
    
    const char* reasonNames[] = {"Manual", "Auto_pH", "Auto_EC", "Scheduled", "Ratio"};
    
    uint32_t startIndex = (_header.entryCount < _header.maxEntries) ? 0 : _header.writeIndex;
    
    for (uint32_t i = 0; i < _header.entryCount; i++) {
        uint32_t index = (startIndex + i) % _header.maxEntries;
        
        DosingEntry entry;
        if (readEntry(index, entry)) {
            if (hoursBack == 0 || entry.timestamp >= cutoffTime) {
                // Format timestamp as ISO date
                time_t ts = entry.timestamp;
                struct tm* tm = localtime(&ts);
                char dateStr[32];
                strftime(dateStr, sizeof(dateStr), "%Y-%m-%d %H:%M:%S", tm);
                
                const char* pumpName = (entry.pumpIndex < NUM_PUMPS) ? 
                                        PUMP_NAMES[entry.pumpIndex] : "Unknown";
                const char* reason = (entry.reason < 5) ? 
                                      reasonNames[entry.reason] : "Unknown";
                
                char line[128];
                snprintf(line, sizeof(line), "%u,%s,%u,%s,%.2f,%u,%s\n",
                         entry.timestamp, dateStr, entry.pumpIndex, pumpName,
                         entry.mlDosed, entry.durationMs, reason);
                output += line;
            }
        }
        if (i % 50 == 0) yield();
    }
}

void DosingHistory::exportJSON(String& output, uint32_t hoursBack) {
    output = "{\"entries\":[";
    
    if (!_initialized || _header.entryCount == 0) {
        output += "]}";
        return;
    }
    
    uint32_t currentTime = getCurrentTimestamp();
    uint32_t cutoffTime = 0;
    if (hoursBack > 0) {
        uint32_t cutoffSeconds = hoursBack * 3600;
        cutoffTime = (currentTime > cutoffSeconds) ? (currentTime - cutoffSeconds) : 0;
    }
    
    const char* reasonNames[] = {"Manual", "Auto_pH", "Auto_EC", "Scheduled", "Ratio"};
    
    uint32_t startIndex = (_header.entryCount < _header.maxEntries) ? 0 : _header.writeIndex;
    bool first = true;
    
    for (uint32_t i = 0; i < _header.entryCount; i++) {
        uint32_t index = (startIndex + i) % _header.maxEntries;
        
        DosingEntry entry;
        if (readEntry(index, entry)) {
            if (hoursBack == 0 || entry.timestamp >= cutoffTime) {
                if (!first) output += ",";
                first = false;
                
                const char* pumpName = (entry.pumpIndex < NUM_PUMPS) ? 
                                        PUMP_NAMES[entry.pumpIndex] : "Unknown";
                const char* reason = (entry.reason < 5) ? 
                                      reasonNames[entry.reason] : "Unknown";
                
                char json[200];
                snprintf(json, sizeof(json), 
                    "{\"t\":%u,\"p\":%u,\"name\":\"%s\",\"ml\":%.2f,\"ms\":%u,\"r\":\"%s\"}",
                    entry.timestamp, entry.pumpIndex, pumpName,
                    entry.mlDosed, entry.durationMs, reason);
                output += json;
            }
        }
        if (i % 50 == 0) yield();
    }
    
    output += "]}";
}

void DosingHistory::clear() {
    if (!_initialized) return;
    
    _header.writeIndex = 0;
    _header.entryCount = 0;
    saveHeader();
    
    Serial.println("[DosingHistory] ✅ Cleared");
}

uint32_t DosingHistory::getCurrentTimestamp() const {
    if (_bootTimestamp > 0) {
        unsigned long elapsed = (millis() - _bootMillis) / 1000;
        return _bootTimestamp + elapsed;
    }
    return millis() / 1000;
}

void DosingHistory::setTimeReference(uint32_t unixTimestamp) {
    _bootTimestamp = unixTimestamp;
    _bootMillis = millis();
    Serial.printf("[DosingHistory] Time reference: %u\n", unixTimestamp);
}