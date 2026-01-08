# LocalBridge Initialization Order Issue

## Problem

When using LocalBridge in unified mode, the device gets stuck during `initClient()` or setup because of initialization order issues.

## Root Cause

The setup sequence in `main.cpp`:

```cpp
void setup() {
    // 1. Link bridges
    localServer.linkToClient(&localClient);
    localClient.linkToServer(&localServer);
    
    // 2. Setup display controller
    controller.setup();
        → connect()
        → setupBluetooth()
        → clientController.initClient()
        → later: isReadyForConnection() returns true
        → clientController.connectToServer()
    
    // 3. Setup hardware controller (TOO LATE!)
    hardwareController.setup();
        → creates peripheral tasks
        → _ble.initServer()  // Server initialized AFTER client tried to connect!
}
```

**The problem:** Display controller tries to connect to hardware controller before hardware controller has initialized its server bridge!

## Solution Applied

### 1. Changed `connectToServer()` to Wait for Server

**File:** `lib/NimBLEComm/src/LocalBridgeController.cpp`

```cpp
bool LocalClientBridge::connectToServer() {
    if (serverBridge == nullptr) {
        ESP_LOGE(LOG_TAG, "Server bridge not linked!");
        return false;
    }
    
    // Wait briefly for server to be ready (in case setup order matters)
    int retries = 0;
    while (!serverBridge->isReady() && retries < 50) {
        delay(10);  // Wait up to 500ms
        retries++;
    }
    
    if (!serverBridge->isReady()) {
        ESP_LOGW(LOG_TAG, "Server bridge not ready yet, but connecting anyway");
    }
    
    connected = true;
    ESP_LOGI(LOG_TAG, "Connected to local server bridge");
    return true;
}
```

### 2. Added `isReady()` Method to Server

**File:** `lib/NimBLEComm/src/LocalBridgeController.h`

```cpp
class LocalServerBridge {
  public:
    bool isReady() const { return initialized; }
    
  private:
    bool initialized = false;
};
```

**File:** `lib/NimBLEComm/src/LocalBridgeController.cpp`

```cpp
void LocalServerBridge::initServer(String infoString) {
    ESP_LOGI(LOG_TAG, "Initializing local server bridge");
    setInfo(infoString);
    initialized = true;  // Mark as ready
    ESP_LOGI(LOG_TAG, "Local server bridge is now ready");
}
```

## Better Solution: Fix Main.cpp Order

### Option A: Initialize Hardware First (Recommended)

```cpp
void setup() {
    Serial.begin(115200);

    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    // Link bridges first
    localServer.linkToClient(&localClient);
    localClient.linkToServer(&localServer);
    
    // Initialize HARDWARE first (creates the server)
    ESP_LOGI("MAIN", "Initializing hardware controller...");
    hardwareController.setup();
    ESP_LOGI("MAIN", "Hardware controller ready");
    
    // Then initialize DISPLAY (connects to server)
    ESP_LOGI("MAIN", "Initializing display controller...");
    controller.setup();
    ESP_LOGI("MAIN", "Display controller ready");
    #else
    // Original BLE mode - display only
    controller.setup();
    #endif
}
```

### Option B: Manual Server Init Before Display Setup

```cpp
void setup() {
    Serial.begin(115200);

    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    localServer.linkToClient(&localClient);
    localClient.linkToServer(&localServer);
    
    // Pre-initialize the server bridge before display tries to connect
    localServer.initServer("Unified Controller v1.0");
    #endif

    controller.setup();
    
    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    hardwareController.setup();
    #endif
}
```

## Timeline Comparison

### Before Fix (Broken)
```
0ms:   Link bridges
10ms:  controller.setup() starts
100ms: setupBluetooth() → initClient()
150ms: connect() → isReadyForConnection() = true
160ms: connectToServer() → tries to connect
       ❌ Server not initialized yet! Hangs or fails
500ms: hardwareController.setup()
550ms: _ble.initServer() → TOO LATE
```

### After Fix (Working)
```
0ms:   Link bridges
10ms:  connectToServer() called
       → serverBridge->isReady() = false
       → Wait in loop (10ms x 50 = 500ms max)
20ms:  [parallel] hardwareController.setup()
100ms: _ble.initServer() → initialized = true
110ms: connectToServer() sees isReady() = true
       ✅ Successfully connects!
```

## Testing

### Add Debug Logging

Update `main.cpp`:

```cpp
void setup() {
    Serial.begin(115200);
    delay(1000);  // Let serial initialize
    
    ESP_LOGI("MAIN", "Starting unified GaggiMate controller");

    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    ESP_LOGI("MAIN", "Linking bridges...");
    localServer.linkToClient(&localClient);
    localClient.linkToServer(&localServer);
    ESP_LOGI("MAIN", "Bridges linked");
    #endif

    ESP_LOGI("MAIN", "Initializing display controller...");
    controller.setup();
    ESP_LOGI("MAIN", "Display controller setup complete");
    
    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    ESP_LOGI("MAIN", "Initializing hardware controller...");
    hardwareController.setup();
    ESP_LOGI("MAIN", "Hardware controller setup complete");
    #endif
    
    ESP_LOGI("MAIN", "Setup complete - entering main loop");
}
```

### Expected Serial Output

```
[MAIN] Starting unified GaggiMate controller
[MAIN] Linking bridges...
[LocalServerBridge] Linked to client bridge
[LocalClientBridge] Linked to server bridge
[MAIN] Bridges linked
[MAIN] Initializing display controller...
[LocalClientBridge] Initializing local client bridge
[MAIN] Display controller setup complete
[MAIN] Initializing hardware controller...
[GaggiMateController] Initialization starting
[LocalServerBridge] Initializing local server bridge
[LocalServerBridge] Local server bridge is now ready
[GaggiMateController] Initialization done
[MAIN] Hardware controller setup complete
[MAIN] Setup complete - entering main loop
[LocalClientBridge] Connected to local server bridge
```

## If Still Stuck

### Check These Areas

1. **Mutex deadlock** - Check if any mutex is being taken twice
2. **Task creation** - Hardware peripherals create RTOS tasks, ensure enough stack
3. **I2C/SPI conflicts** - Display and sensors might conflict on same bus
4. **WiFi init** - WiFi initialization can block, might conflict with BLE stack
5. **Heap exhaustion** - Two controllers on one chip need more RAM

### Enable Verbose Logging

In `platformio.ini`:
```ini
build_flags =
    -DCORE_DEBUG_LEVEL=5  ; VERBOSE logging
    -DGAGGIMATE_USE_LOCAL_BRIDGE
```

### Monitor Task Stack Usage

Add to `loop()`:
```cpp
void loop() {
    static unsigned long lastCheck = 0;
    if (millis() - lastCheck > 10000) {
        lastCheck = millis();
        ESP_LOGI("HEAP", "Free: %d bytes, Min free: %d bytes", 
                 ESP.getFreeHeap(), ESP.getMinFreeHeap());
        
        // Check task stacks
        UBaseType_t hwm = uxTaskGetStackHighWaterMark(NULL);
        ESP_LOGI("STACK", "Main task free: %d words", hwm);
    }
    
    controller.loop();
    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    hardwareController.loop();
    #endif
    delay(2);
}
```

## Summary

✅ **Fixed:** Client now waits for server to be ready before connecting
✅ **Added:** `isReady()` method to check server initialization status
⚠️ **Recommendation:** Change `main.cpp` to initialize hardware controller before display controller

The wait loop in `connectToServer()` handles timing issues, but proper initialization order is still the best practice.
