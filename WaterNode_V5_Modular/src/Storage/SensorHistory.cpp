#include "SensorHistory.h"

SensorHistory::SensorHistory() 
    : _initialized(false)
    , _lastRecordTime(0)
    , _bootTimestamp(0)
    , _bootMillis(0) 
{
    memset(&_header, 0, sizeof(_header));
}

bool SensorHistory::begin() {
    Serial.println("[History] Initializing sensor history...");
    
    // Check if history file exists
    if (LittleFS.exists(HISTORY_FILE_PATH)) {
        Serial.println("[History] Found existing history file");
        if (loadHeader()) {
            // Validate header
            if (_header.magic == HISTORY_MAGIC_NUMBER && 
                _header.version == 1 &&
                _header.maxEntries == HISTORY_MAX_ENTRIES) {
                Serial.printf("[History] ✅ Loaded %u entries, interval %ums\n", 
                             _header.entryCount, _header.intervalMs);
                _initialized = true;
                return true;
            } else {
                Serial.println("[History] ⚠️ Invalid header, reinitializing...");
            }
        }
    }
    
    // Initialize new file
    Serial.println("[History] Creating new history file...");
    initializeFile();
    _initialized = true;
    return true;
}

void SensorHistory::initializeFile() {
    // Setup header
    _header.magic = HISTORY_MAGIC_NUMBER;
    _header.version = 1;
    _header.maxEntries = HISTORY_MAX_ENTRIES;
    _header.writeIndex = 0;
    _header.entryCount = 0;
    _header.intervalMs = HISTORY_DEFAULT_INTERVAL;
    _header.reserved[0] = 0;
    _header.reserved[1] = 0;
    
    // Create file with header
    File file = LittleFS.open(HISTORY_FILE_PATH, "w");
    if (!file) {
        Serial.println("[History] ❌ Failed to create history file!");
        return;
    }
    
    // Write header
    file.write((uint8_t*)&_header, sizeof(HistoryHeader));
    
    // Pre-allocate space for all entries (optional, helps prevent fragmentation)
    HistoryEntry emptyEntry = {0, 0, 0, 0};
    for (uint32_t i = 0; i < HISTORY_MAX_ENTRIES; i++) {
        file.write((uint8_t*)&emptyEntry, sizeof(HistoryEntry));
        
        // Yield every 100 entries to prevent watchdog
        if (i % 100 == 0) {
            yield();
        }
    }
    
    file.close();
    
    Serial.printf("[History] ✅ Created history file (%u bytes)\n", 
                  sizeof(HistoryHeader) + HISTORY_MAX_ENTRIES * sizeof(HistoryEntry));
}

bool SensorHistory::loadHeader() {
    File file = LittleFS.open(HISTORY_FILE_PATH, "r");
    if (!file) {
        Serial.println("[History] ❌ Cannot open history file");
        return false;
    }
    
    size_t bytesRead = file.read((uint8_t*)&_header, sizeof(HistoryHeader));
    file.close();
    
    return bytesRead == sizeof(HistoryHeader);
}

bool SensorHistory::saveHeader() {
    File file = LittleFS.open(HISTORY_FILE_PATH, "r+");
    if (!file) {
        Serial.println("[History] ❌ Cannot open history file for header update");
        return false;
    }
    
    file.seek(0);
    size_t bytesWritten = file.write((uint8_t*)&_header, sizeof(HistoryHeader));
    file.close();
    
    return bytesWritten == sizeof(HistoryHeader);
}

uint32_t SensorHistory::getFileOffset(uint32_t index) const {
    return sizeof(HistoryHeader) + index * sizeof(HistoryEntry);
}

bool SensorHistory::writeEntry(uint32_t index, const HistoryEntry& entry) {
    File file = LittleFS.open(HISTORY_FILE_PATH, "r+");
    if (!file) {
        return false;
    }
    
    file.seek(getFileOffset(index));
    size_t written = file.write((uint8_t*)&entry, sizeof(HistoryEntry));
    file.close();
    
    return written == sizeof(HistoryEntry);
}

bool SensorHistory::readEntry(uint32_t index, HistoryEntry& entry) {
    File file = LittleFS.open(HISTORY_FILE_PATH, "r");
    if (!file) {
        return false;
    }
    
    file.seek(getFileOffset(index));
    size_t bytesRead = file.read((uint8_t*)&entry, sizeof(HistoryEntry));
    file.close();
    
    return bytesRead == sizeof(HistoryEntry);
}

bool SensorHistory::addEntry(float ph, float ec, float temp) {
    if (!_initialized) {
        Serial.println("[History] Not initialized!");
        return false;
    }
    
    // Validate values
    if (isnan(ph) || isnan(ec) || isnan(temp)) {
        Serial.println("[History] Skipping NaN values");
        return false;
    }
    
    // Create entry
    HistoryEntry entry;
    entry.timestamp = getCurrentTimestamp();
    entry.ph = ph;
    entry.ec = ec;
    entry.temp = temp;
    
    // Write to current position
    if (!writeEntry(_header.writeIndex, entry)) {
        Serial.println("[History] ❌ Failed to write entry");
        return false;
    }
    
    // Update header
    _header.writeIndex = (_header.writeIndex + 1) % _header.maxEntries;
    if (_header.entryCount < _header.maxEntries) {
        _header.entryCount++;
    }
    
    // Save header
    if (!saveHeader()) {
        Serial.println("[History] ⚠️ Failed to save header");
    }
    
    Serial.printf("[History] ✅ Entry %u: pH=%.2f, EC=%.0f, T=%.1f°C\n",
                  _header.entryCount, ph, ec, temp);
    
    return true;
}

bool SensorHistory::shouldRecord() {
    unsigned long now = millis();
    
    // First call - record immediately
    if (_lastRecordTime == 0) {
        return true;
    }
    
    // Handle millis() overflow
    if (now < _lastRecordTime) {
        _lastRecordTime = now;
    }
    
    return (now - _lastRecordTime) >= _header.intervalMs;
}

bool SensorHistory::recordIfDue(float ph, float ec, float temp) {
    if (!shouldRecord()) {
        return false;
    }
    
    _lastRecordTime = millis();
    return addEntry(ph, ec, temp);
}

uint32_t SensorHistory::getEntries(HistoryEntry* entries, uint32_t maxCount, uint32_t hoursBack) {
    if (!_initialized || !entries || maxCount == 0 || _header.entryCount == 0) {
        Serial.printf("[History] getEntries early exit: init=%d, entries=%p, max=%u, count=%u\n",
                      _initialized, entries, maxCount, _header.entryCount);
        return 0;
    }
    
    uint32_t currentTime = getCurrentTimestamp();
    uint32_t cutoffSeconds = hoursBack * 3600;
    
    // Prevent underflow when system just booted
    uint32_t cutoffTime = (currentTime > cutoffSeconds) ? (currentTime - cutoffSeconds) : 0;
    
    Serial.printf("[History] getEntries: currentTime=%u, cutoff=%u, hoursBack=%u\n", 
                  currentTime, cutoffTime, hoursBack);
    
    uint32_t count = 0;
    
    // Calculate oldest entry position
    uint32_t startIndex;
    if (_header.entryCount < _header.maxEntries) {
        startIndex = 0;
    } else {
        startIndex = _header.writeIndex;
    }
    
    // Read entries from oldest to newest
    for (uint32_t i = 0; i < _header.entryCount && count < maxCount; i++) {
        uint32_t index = (startIndex + i) % _header.maxEntries;
        
        HistoryEntry entry;
        if (readEntry(index, entry)) {
            Serial.printf("[History] Entry %u: t=%u, ph=%.2f, ec=%.0f (cutoff=%u)\n",
                          index, entry.timestamp, entry.ph, entry.ec, cutoffTime);
            
            // Include entry if timestamp is valid and within range
            // Also include if we have very few entries (< 100) to ensure data shows up
            if (entry.timestamp >= cutoffTime || _header.entryCount < 100) {
                entries[count++] = entry;
            }
        }
        
        // Yield every 50 entries
        if (i % 50 == 0) {
            yield();
        }
    }
    
    Serial.printf("[History] Returning %u entries\n", count);
    return count;
}

HistoryStats SensorHistory::getStats(uint32_t hoursBack) {
    HistoryStats stats;
    memset(&stats, 0, sizeof(stats));
    
    if (!_initialized || _header.entryCount == 0) {
        return stats;
    }
    
    // Initialize min/max
    stats.phMin = 14.0f;
    stats.phMax = 0.0f;
    stats.ecMin = 10000.0f;
    stats.ecMax = 0.0f;
    stats.tempMin = 100.0f;
    stats.tempMax = -50.0f;
    stats.oldestTimestamp = UINT32_MAX;
    stats.newestTimestamp = 0;
    
    float phSum = 0, ecSum = 0, tempSum = 0;
    uint32_t phCount = 0, ecCount = 0, tempCount = 0;  // V5.0.22: Separate counters!
    uint32_t validCount = 0;
    
    uint32_t currentTime = getCurrentTimestamp();
    uint32_t cutoffSeconds = hoursBack * 3600;
    
    // Prevent underflow when system just booted
    uint32_t cutoffTime = (currentTime > cutoffSeconds) ? (currentTime - cutoffSeconds) : 0;
    
    // Calculate start position
    uint32_t startIndex = (_header.entryCount < _header.maxEntries) ? 0 : _header.writeIndex;
    
    for (uint32_t i = 0; i < _header.entryCount; i++) {
        uint32_t index = (startIndex + i) % _header.maxEntries;
        
        HistoryEntry entry;
        if (readEntry(index, entry) && (entry.timestamp >= cutoffTime || _header.entryCount < 100)) {
            // V5.0.22: Count each sensor type separately
            
            // pH: valid range 0.5 - 14
            if (entry.ph > 0.5f && entry.ph < 14.0f) {
                if (entry.ph < stats.phMin) stats.phMin = entry.ph;
                if (entry.ph > stats.phMax) stats.phMax = entry.ph;
                phSum += entry.ph;
                phCount++;
            }
            
            // EC: valid range 10 - 10000 µS/cm
            if (entry.ec > 10.0f && entry.ec < 10000.0f) {
                if (entry.ec < stats.ecMin) stats.ecMin = entry.ec;
                if (entry.ec > stats.ecMax) stats.ecMax = entry.ec;
                ecSum += entry.ec;
                ecCount++;
            }
            
            // Temp: valid range 5 - 50°C (realistic for hydroponics)
            if (entry.temp > 5.0f && entry.temp < 50.0f) {
                if (entry.temp < stats.tempMin) stats.tempMin = entry.temp;
                if (entry.temp > stats.tempMax) stats.tempMax = entry.temp;
                tempSum += entry.temp;
                tempCount++;
            }
            
            if (entry.timestamp < stats.oldestTimestamp) stats.oldestTimestamp = entry.timestamp;
            if (entry.timestamp > stats.newestTimestamp) stats.newestTimestamp = entry.timestamp;
            
            validCount++;
        }
        
        // Yield every 50 entries
        if (i % 50 == 0) {
            yield();
        }
    }
    
    stats.entryCount = validCount;
    
    // V5.0.22: Calculate averages using per-sensor counts
    if (phCount > 0) {
        stats.phAvg = phSum / phCount;
    }
    if (ecCount > 0) {
        stats.ecAvg = ecSum / ecCount;
    }
    if (tempCount > 0) {
        stats.tempAvg = tempSum / tempCount;
    }
    
    // Reset min/max if no valid data
    if (stats.phMin > stats.phMax) {
        stats.phMin = stats.phMax = 0;
    }
    if (stats.ecMin > stats.ecMax) {
        stats.ecMin = stats.ecMax = 0;
    }
    if (stats.tempMin > stats.tempMax) {
        stats.tempMin = stats.tempMax = 0;
    }
    
    return stats;
}

void SensorHistory::setInterval(uint32_t intervalMs) {
    // Minimum 1 minute
    if (intervalMs < 60000) {
        intervalMs = 60000;
    }
    
    _header.intervalMs = intervalMs;
    saveHeader();
    
    Serial.printf("[History] Interval set to %u ms\n", intervalMs);
}

void SensorHistory::clear() {
    if (!_initialized) return;
    
    _header.writeIndex = 0;
    _header.entryCount = 0;
    saveHeader();
    
    Serial.println("[History] ✅ History cleared");
}

uint32_t SensorHistory::getCurrentTimestamp() const {
    if (_bootTimestamp > 0) {
        // We have a time reference from NTP
        unsigned long elapsed = (millis() - _bootMillis) / 1000;
        return _bootTimestamp + elapsed;
    } else {
        // No NTP, use millis as pseudo-timestamp
        return millis() / 1000;
    }
}

void SensorHistory::setTimeReference(uint32_t unixTimestamp) {
    _bootTimestamp = unixTimestamp;
    _bootMillis = millis();
    Serial.printf("[History] Time reference set: %u\n", unixTimestamp);
}