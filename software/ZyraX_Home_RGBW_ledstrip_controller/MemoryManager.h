/******************************************************************************/
/*
 * File:    MemoryManager.h
 * Author:  Luke de Munk
 * Version: 0.9.0
 * 
 * Brief:   SPIFFS initialization and mode settings in NVS.
 * 
 *          More information:
 *          https://github.com/LukedeMunk/zyrax-home-rgbw-led-strip-controller
 */
/******************************************************************************/
#ifndef MEMORY_MANAGER_H
#define MEMORY_MANAGER_H
#include "Arduino.h"                                                            //For additional Arduino framework functionality, like String object
#include "stdint.h"                                                             //For size defined int types
#include "Preferences.h"                                                        //For non-volatile memory functionality
#include "SPIFFS.h"                                                             //For file interaction with internal SPI Flash File System

#include "Logger.h"                                                             //For printing and saving logs
#include "Configuration.h"                                                      //For configuration variables and global constants

class MemoryManager {
    public:
        MemoryManager();
        bool initialize();
        ModeParameters loadModeParameters(uint8_t mode);
        String getModeJsonString(uint8_t mode);
        void writeModeParameters(uint8_t mode, ModeParameters parameters);

        /* Reset functionality */
        void resetNVvariables();
        
        /* Utilities */
        uint32_t rgbToHex(CRGB color);
        bool modeHasParameter(uint8_t mode, uint8_t parameterId);
        uint8_t getnumberOfModeParameters(uint8_t mode);
        
    private:
        String _generateModeParameterJsonString(uint8_t parameterId, String parameterValue1, bool isString1=false, String parameterValue2="");
        CRGB _stringToCRGB(String colorString);
        String _crgbToString(CRGB color);

        Logger _l;
        Preferences _nvMemory;
};
#endif