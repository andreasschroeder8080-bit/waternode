/**
 * NVSHelper.h
 * Low-level Non-Volatile Storage wrapper for ESP32
 * Handles reading/writing various data types to NVS flash
 */

#ifndef NVSHELPER_H
#define NVSHELPER_H

#include <Arduino.h>
#include <Preferences.h>

class NVSHelper {
public:
    /**
     * Initialize NVS system
     * @return true if successful
     */
    bool begin();

    /**
     * Open a namespace for reading/writing
     * @param namespaceName Namespace to open (max 15 chars)
     * @param readOnly true for read-only access
     * @return true if successful
     */
    bool openNamespace(const char* namespaceName, bool readOnly = false);

    /**
     * Close current namespace
     */
    void closeNamespace();

    /**
     * Clear all data in current namespace
     * @return true if successful
     */
    bool clearNamespace();

    /**
     * Check if a key exists in current namespace
     * @param key Key name to check
     * @return true if key exists
     */
    bool keyExists(const char* key);

    // Write functions
    bool writeUInt8(const char* key, uint8_t value);
    bool writeUInt16(const char* key, uint16_t value);
    bool writeUInt32(const char* key, uint32_t value);
    bool writeInt8(const char* key, int8_t value);
    bool writeInt16(const char* key, int16_t value);
    bool writeInt32(const char* key, int32_t value);
    bool writeFloat(const char* key, float value);
    bool writeDouble(const char* key, double value);
    bool writeBool(const char* key, bool value);
    bool writeString(const char* key, const char* value);
    bool writeString(const char* key, String value);
    bool writeBytes(const char* key, const void* value, size_t len);

    // Read functions with default values
    uint8_t readUInt8(const char* key, uint8_t defaultValue = 0);
    uint16_t readUInt16(const char* key, uint16_t defaultValue = 0);
    uint32_t readUInt32(const char* key, uint32_t defaultValue = 0);
    int8_t readInt8(const char* key, int8_t defaultValue = 0);
    int16_t readInt16(const char* key, int16_t defaultValue = 0);
    int32_t readInt32(const char* key, int32_t defaultValue = 0);
    float readFloat(const char* key, float defaultValue = 0.0f);
    double readDouble(const char* key, double defaultValue = 0.0);
    bool readBool(const char* key, bool defaultValue = false);
    String readString(const char* key, const char* defaultValue = "");
    size_t readBytes(const char* key, void* buffer, size_t maxLen);

    /**
     * Get last error message
     * @return Error description
     */
    const char* getLastError() const { return lastError; }

    /**
     * Check if NVS is currently open
     * @return true if namespace is open
     */
    bool isOpen() const { return namespaceOpen; }

private:
    Preferences preferences;
    bool namespaceOpen = false;
    char lastError[64] = {0};

    void setError(const char* error);
};

#endif // NVSHELPER_H