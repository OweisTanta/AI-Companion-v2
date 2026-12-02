
#include <Arduino.h>
#include <WiFi.h>
#include "robot_wifi.h"

const char *ssid = "oweis";
const char *password = "12345678";

bool connectWiFi()
{
    Serial.println("\nConnecting to laptop hotspot...");

    WiFi.mode(WIFI_STA);

    IPAddress local_IP(192, 168, 137, 9);
    IPAddress gateway(192, 168, 137, 1);
    IPAddress subnet(255, 255, 255, 0);
    IPAddress primaryDNS(192, 168, 137, 1);

    if (!WiFi.config(local_IP, gateway, subnet, primaryDNS))
    {
        Serial.println("Static IP configuration failed!");
        return false;
    }

    WiFi.begin(ssid, password);

    int attempts = 0;

    while (WiFi.status() != WL_CONNECTED && attempts < 40)
    {
        delay(500);
        Serial.print(".");
        attempts++;
    }

    if (WiFi.status() == WL_CONNECTED)
    {
        Serial.println("\nWiFi connected!");

        Serial.print("ESP32 IP: ");
        Serial.println(WiFi.localIP());

        Serial.printf("WiFi RSSI: %d dBm\n", WiFi.RSSI());

        return true;
    }

    Serial.println("\nWiFi connection FAILED!");

    Serial.print("WiFi status code: ");
    Serial.println((int)WiFi.status());

    Serial.print("WiFi mode: ");
    Serial.println((int)WiFi.getMode());

    return false;
}
