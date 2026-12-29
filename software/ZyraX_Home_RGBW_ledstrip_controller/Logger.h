/******************************************************************************/
/*
 * File:    Logger.h
 * Author:  Luke de Munk
 * Version: 0.9.0
 * 
 * Brief:   Logger class for printing (Serial) and saving logs.
 * 
 *          More information:
 *          https://github.com/LukedeMunk/zyrax-home-rgbw-led-strip-controller
 */
/******************************************************************************/
#ifndef LOGGER_H
#define LOGGER_H
#include "Arduino.h"                                                            //For additional Arduino framework functionality, like String object
#include "stdint.h"                                                             //For size defined int types
#include "ESPAsyncWebServer.h"                                                  //For streaming log downloads
#include "ArduinoJson.h"                                                        //For encoding log messages as JSON
#include <atomic>                                                               //For sharing log counters and file access between tasks
#include <cerrno>                                                               //For distinguishing missing files from read errors
#include <algorithm>                                                            //For limiting the number of bytes read per chunk

#include "Configuration.h"                                                      //For configuration variables and global constants

/* Log types */
#define LOG_TYPE_DEBUG                  0
#define LOG_TYPE_INFO                   1
#define LOG_TYPE_WARNING                2
#define LOG_TYPE_ERROR                  3
#define LOG_TYPE_FATAL_ERROR            4
#define LOG_TYPE_NONE                   100

class Logger {
    public:
        Logger(const char* tag="", uint8_t logLevel=LOG_TYPE_DEBUG);
        void setTag(const char* tag);
        void setLogLevel(uint8_t logLevel);

        /* Main functionality */
        void logd(String logString);
        void logd(const char* logString);

        void logi(String logString, bool saveToFile=true);
        void logi(const char* logString, bool saveToFile=true);

        void logw(String logString, bool saveToFile=true);
        void logw(const char* logString, bool saveToFile=true);

        void loge(String logString, bool saveToFile=true);
        void loge(const char* logString, bool saveToFile=true);

        void logfe(String logString, bool saveToFile=true);
        void logfe(const char* logString, bool saveToFile=true);

        /* Utilities */
        static void initialize();
        static uint32_t countNumberOfLogs();
        static void downloadLogs(AsyncWebServerRequest* request);

    private:
        // The generation and its complement identify the newest valid file even without a clock.
        struct LogHeader {
            uint32_t generation;
            uint32_t complement;
        };

        struct LogFile {
            uint32_t generation = 0;
            uint32_t end = sizeof(LogHeader);
            uint32_t count = 0;
            bool isSealed = false;
        };

        struct LogMessage {
            time_t timestamp;
            uint8_t type;
            char text[320];
        };

        static bool _scanFile(uint8_t index);
        static bool _recoverFiles();
        static bool _rotateFile();
        static bool _appendBatch(const char* data, size_t length, uint32_t count);
        static size_t _encodeLine(const LogMessage &message, char* output);
        static size_t _readFile(uint8_t index, size_t offset, uint8_t* output, size_t length);
        static void _taskWriteLogs(void* parameter);
        void _log(const char* logString, uint8_t type, bool saveToFile=true);

        /* Shared by all loggers, regardless of their serial tag. */
        static const char* const _paths[2];
        static LogFile _files[2];
        static uint8_t _active;
        static QueueHandle_t _messages;
        static std::atomic<uint32_t> _recordCount;
        static std::atomic<uint32_t> _dropped;
        static std::atomic<bool> _isStreaming;
        static std::atomic<bool> _isBusy;

        const char* _tag;
        uint8_t _logLevel;
};
#endif
