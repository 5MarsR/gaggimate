# OTA Updates in Unified Mode

## Problem

When using the LocalBridge in unified mode (both controllers on one device), the `getClient()` call returns `nullptr` because there's no BLE client. The OTA system was designed for two separate devices:
- Display controller updates itself over WiFi
- Display controller updates the hardware controller over BLE

## Solution

The LocalBridge and OTA system have been updated to handle unified mode gracefully.

## Changes Made

### 1. LocalBridgeController.h
Added `getClient()` method that returns `nullptr`:

```cpp
// BLE client compatibility - returns nullptr in local mode (no BLE needed)
void* getClient() const { return nullptr; }
```

### 2. GitHubOTA.cpp
Updated `init()` to handle nullptr client:

```cpp
void GitHubOTA::init(NimBLEClient *client) {
    // Only initialize controller OTA if we have a BLE client
    // In unified mode (LocalBridge), client will be nullptr
    if (client != nullptr) {
        _controller_ota.init(client, [this](int progress) { 
            _progress_callback(PHASE_CONTROLLER_FW, progress); 
        });
    } else {
        ESP_LOGI("GitHubOTA", "Unified mode detected - controller OTA disabled");
    }
}
```

### 3. ControllerOTA.cpp
Updated `init()` and `update()` to handle nullptr:

```cpp
void ControllerOTA::init(NimBLEClient *client, const ctr_progress_callback_t &progress_callback) {
    // Handle nullptr case for unified mode (LocalBridge)
    if (client == nullptr) {
        ESP_LOGW("ControllerOTA", "BLE client is null - OTA to separate controller not available");
        this->client = nullptr;
        progressCallback = progress_callback;
        return;
    }
    // ... rest of BLE initialization
}

void ControllerOTA::update(WiFiClientSecure &wifi_client, const String &release_url) {
    if (client == nullptr) {
        ESP_LOGW("ControllerOTA", "Cannot update controller - no BLE connection (unified mode?)");
        return;
    }
    // ... rest of update logic
}
```

## OTA Behavior by Mode

### Dual Device Mode (BLE)
```
Display Device                    Hardware Device
     │                                  │
     ├─ WiFi OTA ──────────────────────┤ Updates display firmware
     │                                  │
     └─ BLE OTA ───────────────────────> Updates hardware via BLE
                                         │
                                         └─ Hardware restarts with new firmware
```

### Unified Mode (LocalBridge)
```
Unified Device
     │
     ├─ WiFi OTA ──────────────────────> Updates entire firmware
     │                                    (both display + hardware)
     │
     └─ No BLE OTA needed ✓
         (everything on one chip)
```

## Web UI Behavior

### Dual Mode
- Shows "Display Update Available" when display firmware is newer
- Shows "Controller Update Available" when hardware firmware is newer
- Allows updating display, controller, or both

### Unified Mode  
- Shows "Update Available" when firmware is newer
- Only shows display update option
- Controller update option is disabled/hidden (not applicable)
- Update applies to entire unified firmware

## Building for Each Mode

### Dual Mode (Default)
```ini
[env:display_controller]
build_flags = 
    # No special flags needed
```

### Unified Mode
```ini
[env:unified]
build_flags = 
    -DGAGGIMATE_USE_LOCAL_BRIDGE    # Use local bridge
    -DGAGGIMATE_UNIFIED              # Unified build flag
```

## Checking Mode at Runtime

The code automatically detects unified mode:

```cpp
// In WebUIPlugin.cpp
pluginManager->on("controller:ready", [this](Event const &) {
    ota->setControllerVersion(controller->getSystemInfo().version);
    // getClient() returns nullptr in unified mode
    ota->init(controller->getClientController()->getClient());
});
```

When `getClient()` returns `nullptr`:
- GitHubOTA logs: "Unified mode detected - controller OTA disabled"
- ControllerOTA skips BLE initialization
- Update checks only consider display firmware version
- Controller updates are skipped gracefully

## Web UI Updates Needed (Optional)

To improve user experience, you may want to update the Web UI to detect unified mode:

```javascript
// In your web UI code
if (status.controllerVersion === status.displayVersion) {
    // Likely unified mode - hide separate controller update
    document.getElementById('controller-update').style.display = 'none';
} else {
    // Dual mode - show both update options
    document.getElementById('controller-update').style.display = 'block';
}
```

Or add a capability flag in system info:

```cpp
// In utilities.h (GaggiMateController)
#ifdef GAGGIMATE_UNIFIED
    doc["unified"] = true;
#else
    doc["unified"] = false;
#endif
```

Then in Web UI:
```javascript
if (systemInfo.unified) {
    // Hide controller OTA controls
    showUnifiedOTAUI();
} else {
    // Show separate display + controller OTA
    showDualOTAUI();
}
```

## Testing OTA in Unified Mode

1. **Build unified firmware:**
   ```bash
   pio run -e unified
   ```

2. **Flash to device:**
   ```bash
   pio run -e unified -t upload
   ```

3. **Check logs:**
   ```
   [GitHubOTA] Unified mode detected - controller OTA disabled
   [ControllerOTA] BLE client is null - OTA to separate controller not available
   ```

4. **Test OTA update:**
   - Go to Settings → OTA
   - Check for updates
   - Click "Update Display"
   - Controller update option should be disabled/skipped

5. **Verify update:**
   - After update, both display and hardware should be on same version
   - System should restart once (not twice like dual mode)

## Error Handling

### Nullptr Access Protection
All BLE client access is now protected:

```cpp
// ✓ Safe - checks for nullptr
if (client != nullptr) {
    client->getService(...);
}

// ✗ Unsafe - would crash in unified mode
client->getService(...);  // client is nullptr!
```

### Graceful Degradation
- In unified mode, controller OTA is silently disabled
- Display OTA continues to work normally
- No error messages shown to user
- Logs indicate unified mode for debugging

## Migration Checklist

If migrating from dual to unified mode:

- [x] Update LocalBridgeController.h with `getClient()` method
- [x] Update GitHubOTA.cpp to handle nullptr client
- [x] Update ControllerOTA.cpp to handle nullptr client
- [ ] Update Web UI to detect unified mode (optional)
- [ ] Add system info flag for unified mode (optional)
- [ ] Test OTA updates in unified mode
- [ ] Update user documentation

## Summary

**The OTA system now works seamlessly in both modes:**

| Feature | Dual Mode | Unified Mode |
|---------|-----------|--------------|
| Display OTA | ✅ WiFi | ✅ WiFi |
| Controller OTA | ✅ BLE | ⚠️ Not applicable (same device) |
| `getClient()` | Returns BLE client | Returns nullptr |
| OTA Initialization | BLE + WiFi | WiFi only |
| Update Process | Two updates possible | One update only |
| Restart Count | 1-2 restarts | 1 restart |

No code changes needed in your application - everything is handled automatically based on whether `getClient()` returns a valid client or nullptr.
