/******************************************************************************/
/*
 * File:    UpdateManager.cpp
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
#include "UpdateManager.h"

/******************************************************************************/
/*!
  @brief    Initializes the update manager and its logger.
*/
/******************************************************************************/
UpdateManager::UpdateManager() {
    _l.setTag("UpdateManager");
}

/******************************************************************************/
/*!
  @brief    Checks the running firmware version and OTA partition after a
            restart.
  @param    id                  LED strip controller ID
*/
/******************************************************************************/
void UpdateManager::initialize(uint8_t id) {
    _ledstripId = id;
    if (!_nvMemory.begin(NV_MEM_CONFIG, true)) {
        _l.logw("Could not read OTA state");
        return;
    }

    uint16_t saved = _nvMemory.getUShort("otaState", OTA_STATE_IDLE);
    if (saved == OTA_STATE_IDLE) {
        _nvMemory.end();
        return;
    }

    String version = _nvMemory.getString("updateToVer", "");
    uint32_t address = _nvMemory.getUInt("otaTarget", 0);
    _nvMemory.end();

    const esp_partition_t* running = esp_ota_get_running_partition();
    bool isInstalled = saved == OTA_STATE_INSTALLING_FIRMWARE && running && running->address == address;

    if (isInstalled && version == FIRMWARE_VERSION) {
        _state = OTA_STATE_FINISHED;
        _l.logi("OTA update succeeded");
    } else {
        _state = OTA_STATE_FAILED;
        _l.loge("OTA interrupted or unexpected firmware version");
    }

    if (_sendState()) {
        _saveState(OTA_STATE_IDLE);
    }

    _state = OTA_STATE_IDLE;
}

/******************************************************************************/
/*!
  @brief    Updates the device ID used in OTA status reports.
  @param    id                  LED strip controller ID
*/
/******************************************************************************/
void UpdateManager::setLedstripId(uint8_t id) {
    _ledstripId = id;
}

/******************************************************************************/
/*!
  @brief    Starts a firmware update if no other update is running.
  @param    version             Firmware version to install
  @returns  bool                True if the update task was started
*/
/******************************************************************************/
bool UpdateManager::updateSystem(Version version) {
    if (_isUpdating.exchange(true)) {
        return false;
    }

    _updateToVersion = version;
    if (xTaskCreate(_dispatchUpdateSystem,
                    "UpdateSystem",
                    UPDATE_TASK_STACK_SIZE,
                    this,
                    UPDATE_TASK_PRIORITY, nullptr) != pdPASS
                ) {
        _isUpdating = false;
        _l.loge("Could not create OTA task");
        return false;
    }

    return true;
}

/******************************************************************************/
/*!
  @brief    Returns the local OTA state.
  @returns  uint8_t             Current OTA state
*/
/******************************************************************************/
uint8_t UpdateManager::getState() {
    return _state.load();
}

/******************************************************************************/
/*!
  @brief    Saves the OTA state in non-volatile memory.
  @param    state               OTA state to save
  @returns  bool                True if the state was saved
*/
/******************************************************************************/
bool UpdateManager::_saveState(uint16_t state) {
    if (!_nvMemory.begin(NV_MEM_CONFIG)) {
        _l.loge("Cannot open OTA settings");
        return false;
    }

    bool isSaved = _nvMemory.putUShort("otaState", state) == sizeof(state);
    _nvMemory.end();

    if (!isSaved) {
        _l.loge("Could not persist OTA state");
    }

    return isSaved;
}

/******************************************************************************/
/*!
  @brief    Reports the current OTA state to the master controller.
  @returns  bool                True if the master controller accepted the report
*/
/******************************************************************************/
bool UpdateManager::_sendState() {
    uint8_t state = getState();
    // The master accepts failures as an idle report with a separate failure flag.
    uint8_t reportedState = state == OTA_STATE_FAILED ? OTA_STATE_IDLE : state;
    String payload = String("state=") + String(reportedState) + "&id=" + String(_ledstripId.load());
    if (state == OTA_STATE_FAILED) {
        payload += "&failed=1";
    }

    for (uint8_t attempt = 0; attempt < HTTP_RETRIES; attempt++) {
        WiFiClientSecure client;
#ifdef OTA_CA_CERT
        client.setCACert(OTA_CA_CERT);
#else
        client.setInsecure();                                                   //Legacy deployments without a provisioned CA
#endif
        client.setHandshakeTimeout(OTA_TIMEOUT_MS / 1000);
        HTTPClient http;
        http.setConnectTimeout(HTTP_TIMEOUT);
        http.setTimeout(OTA_TIMEOUT_MS);

        if (http.begin(client, String(MASTER_SERVER_ADDRESS) + MASTER_CMD_SET_OTA_STATE)) {
            int code = http.POST(payload);
            http.end();

            if (code == HTTP_CODE_OK) {
                return true;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(250));
    }

    _l.logw("Cannot report OTA state");

    return false;
}

/******************************************************************************/
/*!
  @brief    Runs the update task and releases it when finished.
  @param    parameter           Pointer to the update manager
*/
/******************************************************************************/
void UpdateManager::_dispatchUpdateSystem(void* parameter) {
    UpdateManager* manager = static_cast<UpdateManager*>(parameter);
    manager->_taskUpdateSystem();
    manager->_isUpdating = false;
    vTaskDelete(nullptr);
}

/******************************************************************************/
/*!
  @brief    Retries failed downloads and restarts after a successful update.
*/
/******************************************************************************/
void UpdateManager::_taskUpdateSystem() {
    const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
    String version = _updateToVersion.getVersionDottedString();
    bool isReady = false;

    if (target && version.length() && _nvMemory.begin(NV_MEM_CONFIG)) {
        isReady = _nvMemory.putUShort("otaState", OTA_STATE_DOWNLOADING_FIRMWARE) == sizeof(uint16_t) &&
                  _nvMemory.putString("updateToVer", version) == version.length() &&
                  _nvMemory.putUInt("otaTarget", target->address) == sizeof(uint32_t);
        _nvMemory.end();
    }

    if (isReady) {
        // The master does not allow a transition from installing back to downloading.
        _state = OTA_STATE_DOWNLOADING_FIRMWARE;
        _sendState();

        for (uint8_t attempt = 0; attempt < OTA_MAX_ATTEMPTS; attempt++) {
            if (attempt) {
                vTaskDelay(pdMS_TO_TICKS(1000U << (attempt - 1)));
            }

            if (_downloadFirmware()) {
                ESP.restart();
                return;
            }

            _l.logw("OTA attempt failed");
        }
    }

    _state = OTA_STATE_FAILED;
    _l.loge("OTA aborted");
    _saveState(OTA_STATE_FAILED);

    if (_sendState()) {
        _saveState(OTA_STATE_IDLE);
    }

    _state = OTA_STATE_IDLE;
}

/******************************************************************************/
/*!
  @brief    Downloads and validates the firmware before selecting the new boot
            partition.
  @returns  bool                True if the firmware is ready to boot
*/
/******************************************************************************/
bool UpdateManager::_downloadFirmware() {
    WiFiClientSecure client;
#ifdef OTA_CA_CERT
    client.setCACert(OTA_CA_CERT);
#else
    client.setInsecure();
#endif
    client.setHandshakeTimeout(OTA_TIMEOUT_MS / 1000);

    HTTPClient http;
    http.useHTTP10(true);
    http.setConnectTimeout(OTA_TIMEOUT_MS);
    http.setTimeout(OTA_TIMEOUT_MS);

    String url = String(MASTER_SERVER_ADDRESS) + MASTER_CMD_DOWNLOAD_OTA_FILE;
    url += "?version=" + _updateToVersion.getVersionDottedString();

    if (!http.begin(client, url)) {
        return false;
    }

    const char* headers[] = {"Content-Encoding", "Transfer-Encoding"};
    http.collectHeaders(headers, 2);
    http.addHeader("Accept-Encoding", "identity");
    int code = http.GET();
    int size = http.getSize();
    const esp_partition_t* slot = esp_ota_get_next_update_partition(nullptr);

    bool isValid = code == HTTP_CODE_OK && size > 0 && slot &&
                   static_cast<size_t>(size) >= sizeof(esp_image_header_t) &&
                   static_cast<size_t>(size) <= slot->size &&
                   !http.hasHeader("Transfer-Encoding") &&
                   (!http.hasHeader("Content-Encoding") || http.header("Content-Encoding") == "identity");

    WiFiClient* stream = isValid ? http.getStreamPtr() : nullptr;
    bool isComplete = stream && _streamFirmware(*stream, size);
    http.end();

    if (!isComplete) {
        if (Update.isRunning()) {
            Update.abort();
        }

        _l.logw(String("OTA response code ") + code + ", length " + size);

        return false;
    }

    _state = OTA_STATE_INSTALLING_FIRMWARE;

    if (!_saveState(OTA_STATE_INSTALLING_FIRMWARE)) {
        Update.abort();
        return false;
    }

    _sendState();
    // Update.end validates the image and selects the boot slot only on success.

    if (!Update.end()) {
        _l.loge(String("OTA validation failed: ") + Update.errorString());

        if (Update.isRunning()) {
            Update.abort();
        }

        return false;
    }

    return true;
}

/******************************************************************************/
/*!
  @brief    Writes the firmware stream to the inactive OTA partition.
  @param    stream              HTTPS response stream
  @param    size                Expected firmware size in bytes
  @returns  bool                True if the entire firmware was written
*/
/******************************************************************************/
bool UpdateManager::_streamFirmware(WiFiClient &stream, size_t size) {
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[OTA_BUFFER_SIZE]);

    if (!buffer || !Update.begin(size, U_FLASH)) {
        _l.loge(String("Cannot start OTA: ") + Update.errorString());
        return false;
    }

    uint32_t start = millis();
    uint32_t lastData = start;
    size_t remaining = size;
    size_t buffered = 0;
    static_assert(OTA_BUFFER_SIZE >= sizeof(esp_image_header_t), "Firmware buffer too small");

    while (remaining) {
        uint32_t now = millis();
        if (now - lastData >= OTA_TIMEOUT_MS || now - start >= OTA_DOWNLOAD_LIMIT_MS) {
            _l.logw("OTA stream timed out");
            return false;
        }

        int available = stream.available();
        if (available < 0 || (!available && !stream.connected())) {
            return false;
        }

        if (!available) {
            vTaskDelay(pdMS_TO_TICKS(10) + 1);
            continue;
        }

        size_t length = std::min<size_t>(remaining, std::min<size_t>(available, OTA_BUFFER_SIZE - buffered));
        int received = stream.read(buffer.get() + buffered, length);

        if (received <= 0 || static_cast<size_t>(received) > length) {
            return false;
        }
        remaining -= received;
        buffered += received;
        lastData = millis();

        if (buffered == OTA_BUFFER_SIZE || !remaining) {
            if (remaining + buffered == size) {
                esp_image_header_t header;
                memcpy(&header, buffer.get(), sizeof(header));

                if (header.magic != ESP_IMAGE_HEADER_MAGIC || header.chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID) {
                    _l.loge("Invalid firmware or incompatible chip");
                    return false;
                }
            }

            if (Update.write(buffer.get(), buffered) != buffered || Update.hasError()) {
                return false;
            }

            buffered = 0;
            vTaskDelay(1);
        }
    }
    
    return Update.progress() == size && millis() - start < OTA_DOWNLOAD_LIMIT_MS;
}
