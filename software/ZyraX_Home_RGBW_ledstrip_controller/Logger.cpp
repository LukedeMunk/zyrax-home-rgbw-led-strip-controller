/******************************************************************************/
/*
 * File:    Logger.cpp
 * Author:  Luke de Munk
 * Version: 0.9.0
 * 
 * Brief:   Logger class for printing (Serial) and saving logs.
 * 
 *          More information:
 *          https://github.com/LukedeMunk/zyrax-home-rgbw-led-strip-controller
 */
/******************************************************************************/
#include "Logger.h"

const char* const Logger::_paths[2] = {"/spiffs/log1.log", "/spiffs/log2.log"};
Logger::LogFile Logger::_files[2];
uint8_t Logger::_active = 0;
QueueHandle_t Logger::_messages = nullptr;
std::atomic<uint32_t> Logger::_recordCount{0};
std::atomic<uint32_t> Logger::_dropped{0};
std::atomic<bool> Logger::_isStreaming{false};
std::atomic<bool> Logger::_isBusy{false};

#define HTTP_CODE_SERVICE_UNAVAILABLE   503
#define HTTP_CODE_OK                    200

#pragma region Main class functionality
/******************************************************************************/
/*!
  @brief    Configures the serial prefix and minimum log level.
  @param    tag                 Prefix for serial output
  @param    logLevel            Minimum level to print
*/
/******************************************************************************/
Logger::Logger(const char* tag, uint8_t logLevel) {
    _tag = tag;
    _logLevel = logLevel;
}

/******************************************************************************/
/*!
  @brief    Sets the tag prefix of the log.
  @param    tag                 Tag to set
*/
/******************************************************************************/
void Logger::setTag(const char* tag) {
    _tag = tag;
}

/******************************************************************************/
/*!
  @brief    Sets the log level of the logs that are printed.
  @param    tag                 loglevel
*/
/******************************************************************************/
void Logger::setLogLevel(uint8_t logLevel) {
    _logLevel = logLevel;
}
#pragma endregion

#pragma region Main functionality
/******************************************************************************/
/*!
  @brief    Logs a debug line.
  @param    logString           String to log
*/
/******************************************************************************/
void Logger::logd(const char* logString) {
    _log(logString, LOG_TYPE_INFO, false);

    if (_logLevel > LOG_TYPE_DEBUG) {
        return;
    }
    
    Serial.printf("DEBUG: %s: %s\n", _tag, logString);
}

/******************************************************************************/
/*!
  @brief    Logs a debug line.
  @param    logString           String to log
*/
/******************************************************************************/
void Logger::logd(String logString) {
    logd(logString.c_str());
}

/******************************************************************************/
/*!
  @brief    Logs an info line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::logi(const char* logString, bool saveToFile) {
    _log(logString, LOG_TYPE_INFO, saveToFile);

    if (_logLevel > LOG_TYPE_INFO) {
        return;
    }

    Serial.printf("NOTE: %s: %s\n", _tag, logString);
}

/******************************************************************************/
/*!
  @brief    Logs an info line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::logi(String logString, bool saveToFile) {
    logi(logString.c_str(), saveToFile);
}

/******************************************************************************/
/*!
  @brief    Logs a warning line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::logw(const char* logString, bool saveToFile) {
    _log(logString, LOG_TYPE_WARNING, saveToFile);

    if (_logLevel > LOG_TYPE_WARNING) {
        return;
    }

    Serial.printf("WARNING: %s: %s\n", _tag, logString);
}

/******************************************************************************/
/*!
  @brief    Logs a warning line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::logw(String logString, bool saveToFile) {
    logw(logString.c_str(), saveToFile);
}

/******************************************************************************/
/*!
  @brief    Logs an error line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::loge(const char* logString, bool saveToFile) {
    _log(logString, LOG_TYPE_ERROR, saveToFile);

    if (_logLevel > LOG_TYPE_ERROR) {
        return;
    }

    Serial.printf("ERROR: %s: %s\n", _tag, logString);
}

/******************************************************************************/
/*!
  @brief    Logs an error line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::loge(String logString, bool saveToFile) {
    loge(logString.c_str(), saveToFile);
}

/******************************************************************************/
/*!
  @brief    Logs a fatal error line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::logfe(const char* logString, bool saveToFile) {
    _log(logString, LOG_TYPE_FATAL_ERROR, saveToFile);

    if (_logLevel > LOG_TYPE_FATAL_ERROR) {
        return;
    }

    Serial.printf("FATAL ERROR: %s: %s\n", _tag, logString);
}

/******************************************************************************/
/*!
  @brief    Logs a fatal error line.
  @param    logString           String to log
  @param    saveToFile          When true, logs gets saved to the log file
*/
/******************************************************************************/
void Logger::logfe(String logString, bool saveToFile) {
    logfe(logString.c_str(), saveToFile);
}
#pragma endregion

/******************************************************************************/
/*!
  @brief    Counts complete log lines and detects an incomplete last line.
  @param    index               Log file index
  @returns  bool                True if the file was read or does not exist
*/
/******************************************************************************/
bool Logger::_scanFile(uint8_t index) {
    LogFile result;
    FILE* file = fopen(_paths[index], "rb");

    if (!file) {
        if (errno != ENOENT) {
            return false;
        }

        _files[index] = result;
        return true;
    }

    LogHeader header;
    if (fread(&header, 1, sizeof(header), file) != sizeof(header) ||
        !header.generation || header.complement != ~header.generation) {
        bool isTorn = !ferror(file);
        fclose(file);

        if (isTorn) {
            _files[index] = result;
        }

        return isTorn;
    }

    result.generation = header.generation;
    uint32_t position = sizeof(header);
    uint8_t buffer[512];
    size_t length;

    while ((length = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        for (size_t i = 0; i < length; i++) {
            position++;

            if (buffer[i] == '\n') {
                result.end = position;
                result.count++;
            }
        }

        if ((position - sizeof(header)) % 8192 == 0) {
            vTaskDelay(1);
        }

        if (position > MAX_LOG_FILE_SIZE) {
            fclose(file);
            return false;
        }
    }

    bool isValid = !ferror(file);
    fclose(file);

    if (isValid) {
        result.isSealed = position != result.end;
        _files[index] = result;
    }

    return isValid;
}

/******************************************************************************/
/*!
  @brief    Restores the active file and total log count from both files.
  @returns  bool                True if both files were checked successfully
*/
/******************************************************************************/
bool Logger::_recoverFiles() {
    if (!_scanFile(0) || !_scanFile(1)) {
        return false;
    }

    _active = _files[1].generation > _files[0].generation ? 1 : 0;
    _recordCount = _files[0].count + _files[1].count;

    return true;
}

/******************************************************************************/
/*!
  @brief    Opens the first log file or replaces the oldest file.
  @returns  bool                True if the new file header was written
*/
/******************************************************************************/
bool Logger::_rotateFile() {
    uint8_t next = _files[_active].generation ? 1 - _active : _active;
    uint32_t generation = _files[_active].generation + 1;

    if (!generation) {
        return false;
    }

    FILE* file = fopen(_paths[next], "wb");
    if (!file) {
        return false;
    }

    LogHeader header = {generation, ~generation};
    bool hasHeader = fwrite(&header, 1, sizeof(header), file) == sizeof(header);
    if (fclose(file) != 0 || !hasHeader) {
        return false;
    }

    _recordCount -= _files[next].count;
    _files[next] = LogFile();
    _files[next].generation = generation;
    _active = next;

    return true;
}

/******************************************************************************/
/*!
  @brief    Appends log lines and delays rotation during a download.
  @param    data                Buffer containing complete JSON lines
  @param    length              Number of bytes in the buffer
  @param    count               Number of log lines
  @returns  bool                False if the writer should retry this batch
*/
/******************************************************************************/
bool Logger::_appendBatch(const char* data, size_t length, uint32_t count) {
    static bool needsRecovery = false;

    if (needsRecovery) {
        if (_isStreaming || !_recoverFiles()) {
            return false;
        }

        needsRecovery = false;
    }

    if (!_files[_active].generation || _files[_active].isSealed || _files[_active].end + length > MAX_LOG_FILE_SIZE) {
        if (_isStreaming) {
            return false;
        }

        if (!_rotateFile()) {
            needsRecovery = true;
            return false;
        }
    }

    FILE* file = fopen(_paths[_active], "r+b");

    if (!file) {
        needsRecovery = true;
        return false;
    }

    bool isWritten = fseek(file, 0, SEEK_END) == 0 &&
                     ftell(file) == long(_files[_active].end) &&
                     fwrite(data, 1, length, file) == length && fflush(file) == 0;

    if (fclose(file) != 0 || !isWritten) {
        needsRecovery = true;
        _dropped += count;                                                  //Do not replay a possibly committed prefix
        return true;
    }

    _files[_active].end += length;
    _files[_active].count += count;
    _recordCount += count;

    return true;
}

/******************************************************************************/
/*!
  @brief    Converts a log message to a newline-terminated JSON string.
  @param    message             Timestamped log message
  @param    output              Buffer of at least LOG_LINE_SIZE bytes
  @returns  size_t              Number of bytes written, or zero on failure
*/
/******************************************************************************/
size_t Logger::_encodeLine(const LogMessage &message, char* output) {
    char date[11] = {};
    char clockTime[9] = {};
    struct tm localTime;

    if (message.timestamp && localtime_r(&message.timestamp, &localTime)) {
        strftime(date, sizeof(date), "%d-%m-%Y", &localTime);
        strftime(clockTime, sizeof(clockTime), "%H:%M:%S", &localTime);
    }

    JsonDocument json;
    json["type"] = message.type;
    json["log"] = message.text;
    json["date"] = date;
    json["time"] = clockTime;

    if (json.overflowed()) {
        return 0;
    }

    size_t length = serializeJson(json, output, LOG_LINE_SIZE);
    if (length >= LOG_LINE_SIZE) {
        return 0;
    }

    output[length] = '\n';
    return length + 1;
}

/******************************************************************************/
/*!
  @brief    Restores the log files and starts the shared writer task.
*/
/******************************************************************************/
void Logger::initialize() {
    if (!_recoverFiles()) {
        Serial.println("Cannot recover logs, using serial only");
        return;
    }

    _messages = xQueueCreate(LOG_QUEUE_DEPTH, sizeof(LogMessage));

    /* 
     * Low priority worker keeps serialization and SPIFFS garbage
     * collection off the LED task.
     */
    if (!_messages || xTaskCreate(_taskWriteLogs, "WriteLogs", 4096, nullptr, 1, nullptr) != pdPASS) {
        if (_messages) {
            vQueueDelete(_messages);
            _messages = nullptr;
        }

        Serial.println("Cannot start log writer");
    }
}

/******************************************************************************/
/*!
  @brief    Returns the number of complete log lines in both files.
  @returns  uint32_t            Number of stored log lines
*/
/******************************************************************************/
uint32_t Logger::countNumberOfLogs() {
    return _recordCount.load();
}

/******************************************************************************/
/*!
  @brief    Queues a log message without waiting for flash access.
  @param    logString           String to log
  @param    type                Log message type
  @param    saveToFile          When true, queue the message for storage
*/
/******************************************************************************/
void Logger::_log(const char* logString, uint8_t type, bool saveToFile) {
    if (!_messages || !saveToFile) {
        return;
    }

    LogMessage message = {};
    message.type = type;
    message.timestamp = currentDateTime.isConfigured() ? time(nullptr) : 0;

    if (strlcpy(message.text, logString, sizeof(message.text)) >= sizeof(message.text) ||
        xQueueSend(_messages, &message, 0) != pdTRUE) {
        _dropped++;
    }
}

/******************************************************************************/
/*!
  @brief    Groups queued log messages and writes them to SPIFFS.
  @param    parameter           Unused FreeRTOS task argument
*/
/******************************************************************************/
void Logger::_taskWriteLogs(void* parameter) {
    (void) parameter;
    static char batch[4 * LOG_LINE_SIZE];
    static_assert(sizeof(batch) + sizeof(LogHeader) <= MAX_LOG_FILE_SIZE, "Log file too small");
    LogMessage message;

    for (;;) {
        uint32_t count = 0;
        size_t length = 0;
        if (xQueueReceive(_messages, &message, pdMS_TO_TICKS(1000)) == pdTRUE) {
            vTaskDelay(pdMS_TO_TICKS(50));

            for (uint8_t i = 0; i < 4; i++) {
                size_t size = _encodeLine(message, batch + length);

                if (size) {
                    count++;
                    length += size;
                } else {
                    _dropped++;
                }

                if (i == 3 || xQueueReceive(_messages, &message, 0) != pdTRUE) {
                    break;
                }
            }
        }

        uint8_t retries = 0;

        while (count) {
            if (!_isBusy.exchange(true)) {
                bool isDone = _appendBatch(batch, length, count);
                _isBusy = false;

                if (isDone) {
                    break;
                }
            }

            if (++retries >= 40) {
                _dropped += count;
                break;
            }

            vTaskDelay(pdMS_TO_TICKS(250));
        }

        uint32_t errors = _dropped.exchange(0);

        if (errors) {
            Serial.printf("WARNING: %lu log records not confirmed on flash\n", (unsigned long) errors);
        }
    }
}


/******************************************************************************/
/*!
  @brief    Reads a section of a log file, skipping the file header.
  @param    index               Log file index
  @param    offset              Byte offset from the first log line
  @param    output              Destination buffer
  @param    length              Maximum number of bytes to read
  @returns  size_t              Number of bytes read
*/
/******************************************************************************/
size_t Logger::_readFile(uint8_t index, size_t offset, uint8_t* output, size_t length) {
    FILE* file = fopen(_paths[index], "rb");
    if (!file) {
        return 0;
    }

    size_t bytes = 0;
    if (fseek(file, sizeof(LogHeader) + offset, SEEK_SET) == 0) {
        bytes = fread(output, 1, length, file);
    }

    fclose(file);

    return bytes;
}

/******************************************************************************/
/*!
  @brief    Sends all stored log lines in chronological order.
  @param    request             Pointer to the HTTP request
*/
/******************************************************************************/
void Logger::downloadLogs(AsyncWebServerRequest* request) {
    if (!_messages || _isBusy.exchange(true)) {
        request->send(HTTP_CODE_SERVICE_UNAVAILABLE);
        return;
    }

    if (_isStreaming) {
        _isBusy = false;
        request->send(HTTP_CODE_SERVICE_UNAVAILABLE);
        return;
    }

    /*
     * Fix the response length before allowing the writer to append more records
     */
    uint8_t oldest = 1 - _active;
    size_t firstLength = _files[oldest].end - sizeof(LogHeader);
    size_t totalLength = firstLength + _files[_active].end - sizeof(LogHeader);
    uint32_t count = countNumberOfLogs();
    _isStreaming = totalLength > 0;
    _isBusy = false;

    if (!totalLength) {
        request->send(HTTP_CODE_OK, "application/json", "");
        return;
    }

    /* 
     * Rotation must also resume when a client disconnects before the last byte
     */
    request->onDisconnect([]() {
        _isStreaming = false;
    });

    AsyncWebServerResponse* response = request->beginResponse("application/json", totalLength,
        [request, oldest, firstLength, totalLength](uint8_t* buffer, size_t capacity, size_t offset) {
            size_t bytes;

            if (offset < firstLength) {
                bytes = _readFile(oldest, offset, buffer, std::min(capacity, firstLength - offset));
            } else {
                bytes = _readFile(1 - oldest, offset - firstLength, buffer, std::min(capacity, totalLength - offset));
            }

            if (!bytes || offset + bytes == totalLength) {
                request->onDisconnect(nullptr);
                _isStreaming = false;
            }

            return bytes;
        });

    if (!response) {
        request->onDisconnect(nullptr);
        _isStreaming = false;
        request->send(HTTP_CODE_SERVICE_UNAVAILABLE);
        return;
    }
    
    response->addHeader("X-Log-Count", String(count));
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
}
