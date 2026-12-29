/******************************************************************************/
/*
 * File:    UpdateManager.h
 * Author:  Luke de Munk
 * Version: 0.9.0
 * 
 * Brief:   UpdateManager class for (O)ver-(T)he-(A)ir updates. Handles
 *          firmware file downloads, installation and progression states.
 * 
 *          More information:
 *          https://github.com/LukedeMunk/zyrax-home-rgbw-led-strip-controller
 */
/******************************************************************************/
#ifndef UPDATE_MANAGER_H
#define UPDATE_MANAGER_H
#include <atomic>                                                               //For sharing update state between tasks
#include "WiFiClientSecure.h"                                                   //For HTTPS downloads and OTA status reports
#include "Arduino.h"                                                            //For additional Arduino framework functionality, like String object
#include "stdint.h"                                                             //For size defined int types
#include "Preferences.h"                                                        //For non-volatile memory functionality
#include "HTTPClient.h"                                                         //For sending OTA states to the master controller
#include "Update.h"                                                             //For starting firmware updates on this chip

#include "esp_ota_ops.h"                                                        //For locating the running and inactive OTA partitions
#include "esp_app_format.h"                                                     //For checking the firmware header and chip ID
#include <algorithm>                                                            //For limiting the number of bytes read per chunk
#include <memory>                                                               //For automatic release of the OTA buffer
#include <new>                                                                  //For allocating the OTA buffer without throwing

#include "Logger.h"                                                             //For printing and saving logs
#include "Configuration.h"                                                      //For configuration variables and global constants
#include "Version.h"                                                            //For easy version conversion and comparison

class UpdateManager {
    public:
        UpdateManager();
        void initialize(uint8_t id);
        void setLedstripId(uint8_t id);
        bool updateSystem(Version version);

        /* Getters */
        uint8_t getState();

    private:
        bool _sendState();
        bool _saveState(uint16_t state);

        static void _dispatchUpdateSystem(void* parameter);
        void _taskUpdateSystem();
        bool _downloadFirmware();
        bool _streamFirmware(WiFiClient &stream, size_t size);

        Logger _l;
        Preferences _nvMemory;
        std::atomic<bool> _isUpdating{false};
        std::atomic<uint8_t> _state{OTA_STATE_IDLE};
        Version _updateToVersion;
        std::atomic<uint8_t> _ledstripId{DEFAULT_ID};
};
#endif
