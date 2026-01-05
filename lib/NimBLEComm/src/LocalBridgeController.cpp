#include "LocalBridgeController.h"
#include <Arduino.h>
#include <ArduinoJson.h>

// Global instances
LocalClientBridge localClient;
LocalServerBridge localServer;

// =============================================================================
// LocalClientBridge Implementation (Display-side, replaces NimBLEClientController)
// =============================================================================

LocalClientBridge::LocalClientBridge() {
    infoMutex = xSemaphoreCreateMutex();
}

LocalClientBridge::~LocalClientBridge() {
    if (infoMutex) {
        vSemaphoreDelete(infoMutex);
    }
}

void LocalClientBridge::initClient() {
    ESP_LOGI(LOG_TAG, "Initializing local client bridge");
    // Link happens in main setup
}

bool LocalClientBridge::connectToServer() {
    if (serverBridge == nullptr) {
        ESP_LOGE(LOG_TAG, "Server bridge not linked!");
        return false;
    }
    connected = true;
    ESP_LOGI(LOG_TAG, "Connected to local server bridge");
    return true;
}

bool LocalClientBridge::isReadyForConnection() const {
    return serverBridge != nullptr && !connected;
}

bool LocalClientBridge::isConnected() {
    return connected;
}

void LocalClientBridge::scan() {
    // No-op for local bridge
}

void LocalClientBridge::linkToServer(LocalServerBridge *server) {
    serverBridge = server;
    ESP_LOGI(LOG_TAG, "Linked to server bridge");
}

// Send commands to hardware controller
void LocalClientBridge::sendAdvancedOutputControl(bool valve, float boilerSetpoint, bool pressureTarget, float pressure, float flow) {
    if (serverBridge) {
        serverBridge->deliverAdvancedOutputControl(valve, boilerSetpoint, pressureTarget, pressure, flow);
    }
}

void LocalClientBridge::sendOutputControl(bool valve, float pumpSetpoint, float boilerSetpoint) {
    if (serverBridge) {
        serverBridge->deliverOutputControl(valve, pumpSetpoint, boilerSetpoint);
    }
}

void LocalClientBridge::sendAltControl(bool pinState) {
    if (serverBridge) {
        serverBridge->deliverAltControl(pinState);
    }
}

void LocalClientBridge::sendPing() {
    if (serverBridge) {
        serverBridge->deliverPing();
    }
}

void LocalClientBridge::sendAutotune(int testTime, int samples) {
    if (serverBridge) {
        serverBridge->deliverAutotune(testTime, samples);
    }
}

void LocalClientBridge::sendPidSettings(const String &pid) {
    if (!serverBridge) return;
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, pid);
    if (error) {
        ESP_LOGE(LOG_TAG, "Failed to parse PID settings: %s", error.c_str());
        return;
    }
    
    float Kp = doc["Kp"].as<float>();
    float Ki = doc["Ki"].as<float>();
    float Kd = doc["Kd"].as<float>();
    float Kf = doc["Kf"] | 0.0f; // Default to 0 if not present
    
    serverBridge->deliverPidSettings(Kp, Ki, Kd, Kf);
}

void LocalClientBridge::sendPumpModelCoeffs(const String &pumpModelCoeffs) {
    if (!serverBridge) return;
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, pumpModelCoeffs);
    if (error) {
        ESP_LOGE(LOG_TAG, "Failed to parse pump model coeffs: %s", error.c_str());
        return;
    }
    
    float a = doc["a"].as<float>();
    float b = doc["b"].as<float>();
    float c = doc["c"] | NAN;
    float d = doc["d"] | NAN;
    
    serverBridge->deliverPumpModelCoeffs(a, b, c, d);
}

void LocalClientBridge::setPressureScale(float scale) {
    if (serverBridge) {
        serverBridge->deliverPressureScale(scale);
    }
}

void LocalClientBridge::sendLedControl(uint8_t channel, uint8_t brightness) {
    if (serverBridge) {
        serverBridge->deliverLedControl(channel, brightness);
    }
}

void LocalClientBridge::tare() {
    if (serverBridge) {
        serverBridge->deliverTare();
    }
}

std::string LocalClientBridge::readInfo() const {
    if (xSemaphoreTake(infoMutex, portMAX_DELAY) == pdTRUE) {
        std::string result = systemInfo.c_str();
        xSemaphoreGive(infoMutex);
        return result;
    }
    return "";
}

// Register callbacks for receiving data
void LocalClientBridge::registerRemoteErrorCallback(const remote_err_callback_t &callback) {
    remoteErrorCallback = callback;
}

void LocalClientBridge::registerBrewBtnCallback(const brew_callback_t &callback) {
    brewBtnCallback = callback;
}

void LocalClientBridge::registerSteamBtnCallback(const steam_callback_t &callback) {
    steamBtnCallback = callback;
}

void LocalClientBridge::registerSensorCallback(const sensor_read_callback_t &callback) {
    sensorCallback = callback;
}

void LocalClientBridge::registerAutotuneResultCallback(const pid_control_callback_t &callback) {
    autotuneResultCallback = callback;
}

void LocalClientBridge::registerVolumetricMeasurementCallback(const float_callback_t &callback) {
    volumetricMeasurementCallback = callback;
}

void LocalClientBridge::registerTofMeasurementCallback(const int_callback_t &callback) {
    tofMeasurementCallback = callback;
}

// Delivery methods (called by server to push data to display)
void LocalClientBridge::deliverSensorData(float temperature, float pressure, float puckFlow, float pumpFlow, float puckResistance) {
    if (sensorCallback) {
        sensorCallback(temperature, pressure, puckFlow, pumpFlow, puckResistance);
    }
}

void LocalClientBridge::deliverError(int errorCode) {
    if (remoteErrorCallback) {
        remoteErrorCallback(errorCode);
    }
}

void LocalClientBridge::deliverBrewBtnState(bool state) {
    if (brewBtnCallback) {
        brewBtnCallback(state ? 1 : 0);
    }
}

void LocalClientBridge::deliverSteamBtnState(bool state) {
    if (steamBtnCallback) {
        steamBtnCallback(state ? 1 : 0);
    }
}

void LocalClientBridge::deliverAutotuneResult(float Kp, float Ki, float Kd, float Kf) {
    if (autotuneResultCallback) {
        autotuneResultCallback(Kp, Ki, Kd, Kf);
    }
}

void LocalClientBridge::deliverVolumetricMeasurement(float value) {
    if (volumetricMeasurementCallback) {
        volumetricMeasurementCallback(value);
    }
}

void LocalClientBridge::deliverTofMeasurement(int value) {
    if (tofMeasurementCallback) {
        tofMeasurementCallback(value);
    }
}

// =============================================================================
// LocalServerBridge Implementation (Hardware-side, replaces NimBLEServerController)
// =============================================================================

LocalServerBridge::LocalServerBridge() {
    infoMutex = xSemaphoreCreateMutex();
}

LocalServerBridge::~LocalServerBridge() {
    if (infoMutex) {
        vSemaphoreDelete(infoMutex);
    }
}

void LocalServerBridge::initServer(String infoString) {
    ESP_LOGI(LOG_TAG, "Initializing local server bridge");
    setInfo(infoString);
}

void LocalServerBridge::linkToClient(LocalClientBridge *client) {
    clientBridge = client;
    ESP_LOGI(LOG_TAG, "Linked to client bridge");
}

void LocalServerBridge::setInfo(String info) {
    if (xSemaphoreTake(infoMutex, portMAX_DELAY) == pdTRUE) {
        infoString = info;
        
        // Also update client's info
        if (clientBridge && xSemaphoreTake(clientBridge->infoMutex, portMAX_DELAY) == pdTRUE) {
            clientBridge->systemInfo = info;
            xSemaphoreGive(clientBridge->infoMutex);
        }
        
        xSemaphoreGive(infoMutex);
    }
}

String LocalServerBridge::getInfo() const {
    if (xSemaphoreTake(infoMutex, portMAX_DELAY) == pdTRUE) {
        String result = infoString;
        xSemaphoreGive(infoMutex);
        return result;
    }
    return "";
}

// Send data to display controller
void LocalServerBridge::sendSensorData(float temperature, float pressure, float puckFlow, float pumpFlow, float puckResistance) {
    if (clientBridge) {
        clientBridge->deliverSensorData(temperature, pressure, puckFlow, pumpFlow, puckResistance);
    }
}

void LocalServerBridge::sendError(int errorCode) {
    if (clientBridge) {
        clientBridge->deliverError(errorCode);
    }
}

void LocalServerBridge::sendBrewBtnState(bool brewButtonStatus) {
    if (clientBridge) {
        clientBridge->deliverBrewBtnState(brewButtonStatus);
    }
}

void LocalServerBridge::sendSteamBtnState(bool steamButtonStatus) {
    if (clientBridge) {
        clientBridge->deliverSteamBtnState(steamButtonStatus);
    }
}

void LocalServerBridge::sendAutotuneResult(float Kp, float Ki, float Kd) {
    if (clientBridge) {
        clientBridge->deliverAutotuneResult(Kp, Ki, Kd, 0.0f);
    }
}

void LocalServerBridge::sendVolumetricMeasurement(float value) {
    if (clientBridge) {
        clientBridge->deliverVolumetricMeasurement(value);
    }
}

void LocalServerBridge::sendTofMeasurement(int value) {
    if (clientBridge) {
        clientBridge->deliverTofMeasurement(value);
    }
}

// Register callbacks for receiving commands
void LocalServerBridge::registerOutputControlCallback(const simple_output_callback_t &callback) {
    outputControlCallback = callback;
}

void LocalServerBridge::registerAdvancedOutputControlCallback(const advanced_output_callback_t &callback) {
    advancedControlCallback = callback;
}

void LocalServerBridge::registerAltControlCallback(const pin_control_callback_t &callback) {
    altControlCallback = callback;
}

void LocalServerBridge::registerPidControlCallback(const pid_control_callback_t &callback) {
    pidControlCallback = callback;
}

void LocalServerBridge::registerPumpModelCoeffsCallback(const pump_model_coeffs_callback_t &callback) {
    pumpModelCoeffsCallback = callback;
}

void LocalServerBridge::registerPingCallback(const ping_callback_t &callback) {
    pingCallback = callback;
}

void LocalServerBridge::registerAutotuneCallback(const autotune_callback_t &callback) {
    autotuneCallback = callback;
}

void LocalServerBridge::registerPressureScaleCallback(const float_callback_t &callback) {
    pressureScaleCallback = callback;
}

void LocalServerBridge::registerTareCallback(const void_callback_t &callback) {
    tareCallback = callback;
}

void LocalServerBridge::registerLedControlCallback(const led_control_callback_t &callback) {
    ledControlCallback = callback;
}

// Delivery methods (called by client to send commands to hardware)
void LocalServerBridge::deliverOutputControl(bool valve, float pumpSetpoint, float boilerSetpoint) {
    if (outputControlCallback) {
        outputControlCallback(valve, pumpSetpoint, boilerSetpoint);
    }
}

void LocalServerBridge::deliverAdvancedOutputControl(bool valve, float boilerSetpoint, bool pressureTarget, float pressure, float flow) {
    if (advancedControlCallback) {
        advancedControlCallback(valve, boilerSetpoint, pressureTarget, pressure, flow);
    }
}

void LocalServerBridge::deliverAltControl(bool pinState) {
    if (altControlCallback) {
        altControlCallback(pinState);
    }
}

void LocalServerBridge::deliverPing() {
    if (pingCallback) {
        pingCallback();
    }
}

void LocalServerBridge::deliverAutotune(int testTime, int samples) {
    if (autotuneCallback) {
        autotuneCallback(testTime, samples);
    }
}

void LocalServerBridge::deliverPidSettings(float Kp, float Ki, float Kd, float Kf) {
    if (pidControlCallback) {
        pidControlCallback(Kp, Ki, Kd, Kf);
    }
}

void LocalServerBridge::deliverPumpModelCoeffs(float a, float b, float c, float d) {
    if (pumpModelCoeffsCallback) {
        pumpModelCoeffsCallback(a, b, c, d);
    }
}

void LocalServerBridge::deliverPressureScale(float scale) {
    if (pressureScaleCallback) {
        pressureScaleCallback(scale);
    }
}

void LocalServerBridge::deliverTare() {
    if (tareCallback) {
        tareCallback();
    }
}

void LocalServerBridge::deliverLedControl(uint8_t channel, uint8_t brightness) {
    if (ledControlCallback) {
        ledControlCallback(channel, brightness);
    }
}
