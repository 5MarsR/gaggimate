// Example unified main.cpp that runs both controllers on one ESP32-S3
#include <Arduino.h>

// Define this before including any controller headers
#define GAGGIMATE_USE_LOCAL_BRIDGE
#define GAGGIMATE_UNIFIED

#include <GaggiMateController.h>
#include <display/core/Controller.h>
#include <LocalBridgeController.h>

// Global controller instances
GaggiMateController hardwareController("1.0.0-unified");
Controller displayController;

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("=== GaggiMate Unified Controller ===");
    Serial.println("Initializing local bridge communication...");
    
    // CRITICAL: Link the bridges together BEFORE calling setup()
    // This creates the direct communication channel between controllers
    localServer.linkToClient(&localClient);
    localClient.linkToServer(&localServer);
    
    Serial.println("Bridges linked successfully");
    
    // Initialize hardware controller first (creates all peripheral tasks)
    Serial.println("Initializing hardware controller...");
    hardwareController.setup();
    Serial.println("Hardware controller ready");
    
    // Then initialize display controller (WiFi, UI, plugins)
    Serial.println("Initializing display controller...");
    displayController.setup();
    Serial.println("Display controller ready");
    
    Serial.println("=== System Ready ===");
    Serial.printf("Free heap: %d bytes\n", ESP.getFreeHeap());
    Serial.printf("Free PSRAM: %d bytes\n", ESP.getPsramSize() - ESP.getFreePsram());
}

void loop() {
    // Both controllers run their main logic in RTOS tasks
    // Hardware controller: 7-8 tasks (heater, pump, pressure, thermocouple, etc.)
    // Display controller: 1-2 tasks (UI updates, WiFi)
    
    // Main loop can be used for monitoring or low-priority tasks
    static unsigned long lastPrint = 0;
    if (millis() - lastPrint > 10000) {
        lastPrint = millis();
        Serial.printf("Uptime: %lu seconds, Free heap: %d bytes\n", 
                      millis() / 1000, ESP.getFreeHeap());
    }
    
    delay(100);
}
