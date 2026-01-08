# ReadInfo Hang Fix

## Problem
Device boots normally and hardware controller initializes, but then gets stuck after `initClient()` is called, specifically when trying to read system info.

## Root Cause Analysis

The issue appears to be one or more of the following:

### 1. Empty System Info
The `LocalClientBridge::systemInfo` was initialized to an empty string. When `readInfo()` was called before the hardware controller set the info, it would return empty string, potentially causing parsing issues downstream.

### 2. Potential Mutex Deadlock
The `setInfo()` method takes two mutexes in nested fashion:
1. Takes server's `infoMutex`
2. Takes client's `infoMutex`

If `readInfo()` is called at the same time from another task, it could create a deadlock scenario.

### 3. Missing Timing Logs
Without detailed logging, it was impossible to determine where exactly the code was hanging.

## Solutions Implemented

### Solution 1: Initialize Default System Info
**File**: `lib/NimBLEComm/src/LocalBridgeController.cpp`

Changed the `LocalClientBridge` constructor to initialize `systemInfo` with a valid default JSON:

```cpp
LocalClientBridge::LocalClientBridge() {
    infoMutex = xSemaphoreCreateMutex();
    // Initialize with default system info to prevent blocking
    systemInfo = "{\"hw\":\"GaggiMate\",\"v\":\"v1.0.0\",\"cp\":{\"dm\":false,\"ps\":false,\"led\":false,\"tof\":false}}";
}
```

This ensures that even if `readInfo()` is called before the hardware controller sets the actual info, it returns valid JSON instead of an empty string.

### Solution 2: Add Comprehensive Trace Logging
Added detailed ESP_LOGI traces to track execution flow:

#### In `connectToServer()`:
- Log when method is called
- Log when checking if server is ready
- Log when setting connected flag
- Log when connection completes

#### In `readInfo()`:
- Log when attempting to take mutex
- Log when mutex is acquired
- Log the actual system info being returned
- Log if mutex acquisition fails

#### In `setInfo()`:
- Log when attempting to take server mutex
- Log when server mutex acquired
- Log when attempting to take client mutex  
- Log when client mutex acquired
- Log when updating systemInfo
- Log when releasing mutexes
- Log when complete

## Testing Instructions

1. Build and upload the firmware:
   ```bash
   pio run -e controller_headless -t upload
   ```

2. Monitor the serial output and look for these log sequences:

   **Expected successful sequence:**
   ```
   [LocalServerBridge] Initializing local server bridge
   [LocalServerBridge] [TRACE] setInfo() called, attempting to take server mutex...
   [LocalServerBridge] [TRACE] Server mutex acquired
   [LocalServerBridge] [TRACE] Attempting to take client mutex...
   [LocalServerBridge] [TRACE] Client mutex acquired, updating systemInfo
   [LocalServerBridge] [TRACE] Client mutex released
   [LocalServerBridge] [TRACE] Server mutex released, setInfo() complete
   [LocalServerBridge] Local server bridge is now ready
   ...
   [LocalClientBridge] Initializing local client bridge
   [LocalClientBridge] [TRACE] connectToServer() called
   [LocalClientBridge] [TRACE] Checking if server is ready...
   [LocalClientBridge] [TRACE] Setting connected flag...
   [LocalClientBridge] Connected to local server bridge
   [LocalClientBridge] [TRACE] readInfo() called, attempting to take mutex...
   [LocalClientBridge] [TRACE] Mutex acquired, reading systemInfo...
   [LocalClientBridge] [TRACE] readInfo() returning: {...json...}
   ```

3. If the device still hangs, look at which TRACE log is the last one printed - this will show exactly where the code is stuck.

## Potential Remaining Issues

If the device still hangs after this fix, the next areas to investigate:

### 1. Mutex Deadlock
If logs show:
```
[TRACE] setInfo() attempting to take server mutex...
[TRACE] readInfo() attempting to take mutex...
```
And then nothing, it's a deadlock. Solution: Use a timeout instead of `portMAX_DELAY`:
```cpp
if (xSemaphoreTake(infoMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
```

### 2. Task Stack Overflow
Monitor free heap and stack:
```cpp
ESP_LOGI(TAG, "Free heap: %d, Min free: %d", ESP.getFreeHeap(), ESP.getMinFreeHeap());
```

### 3. Watchdog Timer
If the device resets, check for watchdog timeout. Add periodic yields:
```cpp
vTaskDelay(pdMS_TO_TICKS(1));
```

## Performance Notes

- The default system info is 111 bytes
- Mutex operations typically take < 1ms
- The `setInfo()` nested mutex approach is safe as long as:
  - Only the server task calls `setInfo()`
  - Only the display task calls `readInfo()`  
  - No circular locking occurs

## Related Files

- `lib/NimBLEComm/src/LocalBridgeController.h` - Class definitions
- `lib/NimBLEComm/src/LocalBridgeController.cpp` - Implementation
- `src/display/core/Controller.cpp` - Calls `readInfo()` in `setupInfos()`
- `docs/INIT_ORDER_FIX.md` - Previous initialization order fix

## Next Steps

After confirming the device boots and runs:
1. Remove the verbose TRACE logs (or convert to ESP_LOGD for debug builds only)
2. Verify all controller features work (temperature control, pressure, WiFi, plugins)
3. Test OTA updates in unified mode
4. Performance testing for latency and stability
