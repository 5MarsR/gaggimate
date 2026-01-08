#include "main.h"

#ifndef GAGGIMATE_HEADLESS
#include <lvgl.h>
#endif

Controller controller;

#ifdef GAGGIMATE_USE_LOCAL_BRIDGE
GaggiMateController hardwareController(BUILD_GIT_VERSION);
uint8_t hardwareController_timing = 0;
#endif

void setup() {
    Serial.begin(115200);
    delay(1000);  // Let serial stabilize

    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    ESP_LOGI("MAIN", "Starting unified GaggiMate controller");
    
    // Link bridges first
    localServer.linkToClient(&localClient);
    localClient.linkToServer(&localServer);
    
    // CRITICAL: Initialize hardware controller FIRST
    // This creates the server that display will connect to
    hardwareController.setup();
    ESP_LOGI("MAIN", "Hardware controller ready");
    
    // Then initialize display controller
    // This will connect to the already-initialized server
    controller.setup();
    ESP_LOGI("MAIN", "Display controller ready");
    #else
    // BLE mode - display only
    controller.setup();
    #endif
}

void loop() {
    controller.loop();
    hardwareController.loop();
    #ifdef GAGGIMATE_USE_LOCAL_BRIDGE
    if (hardwareController_timing >= 125){  // 250ms
        hardwareController.loop();
        hardwareController_timing = 0;
    }
    else
        hardwareController_timing++;
    #endif
    delay(2);
}
