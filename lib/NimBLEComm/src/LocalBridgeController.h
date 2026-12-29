#ifndef LOCALBRIDGECONTROLLER_H
#define LOCALBRIDGECONTROLLER_H

#include "NimBLEComm.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <NimBLEDevice.h>

// Forward declaration for the server-side interface
class LocalServerBridge;

/**
 * LocalClientBridge - Drop-in replacement for NimBLEClientController
 * Communicates with LocalServerBridge via FreeRTOS queues instead of BLE
 * 
 * This maintains the same API as NimBLEClientController so display code
 * doesn't need to change.
 */
class LocalClientBridge {
  public:
    LocalClientBridge();
    ~LocalClientBridge();

    // Connect to the local server bridge (replaces BLE connection)
    void initClient();
    bool connectToServer();
    bool isReadyForConnection() const;
    bool isConnected();
    void scan(); // No-op for local bridge

    // Output control methods (send commands to hardware controller)
    void sendAdvancedOutputControl(bool valve, float boilerSetpoint, bool pressureTarget, float pressure, float flow);
    void sendOutputControl(bool valve, float pumpSetpoint, float boilerSetpoint);
    void sendAltControl(bool pinState);
    void sendPing();
    void sendAutotune(int testTime, int samples);
    void sendPidSettings(const String &pid);
    void sendPumpModelCoeffs(const String &pumpModelCoeffs);
    void setPressureScale(float scale);
    void sendLedControl(uint8_t channel, uint8_t brightness);
    void tare();

    // Read system info
    std::string readInfo() const;

    // BLE client compatibility - returns nullptr in local mode (no BLE needed)
    NimBLEClient* getClient() const { return nullptr; }

    // Register callbacks for receiving data from hardware controller
    void registerRemoteErrorCallback(const remote_err_callback_t &callback);
    void registerBrewBtnCallback(const brew_callback_t &callback);
    void registerSteamBtnCallback(const steam_callback_t &callback);
    void registerWaterBtnCallback(const water_callback_t &callback);
    void registerSensorCallback(const sensor_read_callback_t &callback);
    void registerAutotuneResultCallback(const pid_control_callback_t &callback);
    void registerVolumetricMeasurementCallback(const float_callback_t &callback);
    void registerTofMeasurementCallback(const int_callback_t &callback);
    void registerDisconnectCallback(const void_callback_t &callback);

    // Link to server bridge (called during initialization)
    void linkToServer(LocalServerBridge *server);

  private:
    friend class LocalServerBridge;

    LocalServerBridge *serverBridge = nullptr;
    bool connected = false;
    String systemInfo = "";
    SemaphoreHandle_t infoMutex = nullptr;

    // Callbacks (same as BLE client)
    remote_err_callback_t remoteErrorCallback = nullptr;
    brew_callback_t brewBtnCallback = nullptr;
    steam_callback_t steamBtnCallback = nullptr;
    water_callback_t waterBtnCallback = nullptr;
    pid_control_callback_t autotuneResultCallback = nullptr;
    sensor_read_callback_t sensorCallback = nullptr;
    float_callback_t volumetricMeasurementCallback = nullptr;
    int_callback_t tofMeasurementCallback = nullptr;
    void_callback_t disconnectCallback = nullptr;

    // Methods called by server bridge to deliver data
    void deliverSensorData(float temperature, float pressure, float puckFlow, float pumpFlow, float puckResistance);
    void deliverError(int errorCode);
    void deliverBrewBtnState(bool state);
    void deliverSteamBtnState(bool state);
    void deliverWaterBtnState(bool state);
    void deliverAutotuneResult(float Kp, float Ki, float Kd, float Kf);
    void deliverVolumetricMeasurement(float value);
    void deliverTofMeasurement(int value);

    const char *LOG_TAG = "LocalClientBridge";
};

/**
 * LocalServerBridge - Drop-in replacement for NimBLEServerController
 * Receives commands from LocalClientBridge and forwards to hardware controller
 * 
 * This maintains the same API as NimBLEServerController so GaggiMateController
 * doesn't need to change.
 */
class LocalServerBridge {
  public:
    LocalServerBridge();
    ~LocalServerBridge();

    void initServer(String infoString);
    
    // Check if server is ready to accept connections
    bool isReady() const { return initialized; }

    // Send data to display controller
    void sendSensorData(float temperature, float pressure, float puckFlow, float pumpFlow, float puckResistance);
    void sendError(int errorCode);
    void sendBrewBtnState(bool brewButtonStatus);
    void sendSteamBtnState(bool steamButtonStatus);
    void sendWaterBtnState(bool waterButtonStatus);
    void sendAutotuneResult(float Kp, float Ki, float Kd);
    void sendVolumetricMeasurement(float value);
    void sendTofMeasurement(int value);
    void setInfo(String infoString);

    // Register callbacks for receiving commands from display controller
    void registerOutputControlCallback(const simple_output_callback_t &callback);
    void registerAdvancedOutputControlCallback(const advanced_output_callback_t &callback);
    void registerAltControlCallback(const pin_control_callback_t &callback);
    void registerPidControlCallback(const pid_control_callback_t &callback);
    void registerPumpModelCoeffsCallback(const pump_model_coeffs_callback_t &callback);
    void registerPingCallback(const ping_callback_t &callback);
    void registerAutotuneCallback(const autotune_callback_t &callback);
    void registerPressureScaleCallback(const float_callback_t &callback);
    void registerTareCallback(const void_callback_t &callback);
    void registerLedControlCallback(const led_control_callback_t &callback);

    // Link to client bridge
    void linkToClient(LocalClientBridge *client);

  private:
    friend class LocalClientBridge;

    LocalClientBridge *clientBridge = nullptr;
    String infoString = "";
    SemaphoreHandle_t infoMutex = nullptr;
    bool initialized = false;

    // Callbacks (same as BLE server)
    simple_output_callback_t outputControlCallback = nullptr;
    advanced_output_callback_t advancedControlCallback = nullptr;
    pin_control_callback_t altControlCallback = nullptr;
    pid_control_callback_t pidControlCallback = nullptr;
    pump_model_coeffs_callback_t pumpModelCoeffsCallback = nullptr;
    ping_callback_t pingCallback = nullptr;
    autotune_callback_t autotuneCallback = nullptr;
    float_callback_t pressureScaleCallback = nullptr;
    void_callback_t tareCallback = nullptr;
    led_control_callback_t ledControlCallback = nullptr;

    // Methods called by client bridge to deliver commands
    void deliverOutputControl(bool valve, float pumpSetpoint, float boilerSetpoint);
    void deliverAdvancedOutputControl(bool valve, float boilerSetpoint, bool pressureTarget, float pressure, float flow);
    void deliverAltControl(bool pinState);
    void deliverPing();
    void deliverAutotune(int testTime, int samples);
    void deliverPidSettings(float Kp, float Ki, float Kd, float Kf);
    void deliverPumpModelCoeffs(float a, float b, float c, float d);
    void deliverPressureScale(float scale);
    void deliverTare();
    void deliverLedControl(uint8_t channel, uint8_t brightness);
    String getInfo() const;

    const char *LOG_TAG = "LocalServerBridge";
};

// Global instances for easy linking
extern LocalClientBridge localClient;
extern LocalServerBridge localServer;

#endif // LOCALBRIDGECONTROLLER_H
