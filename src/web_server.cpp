
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "esp_camera.h"

#include "web_server.h"

WebServer server(80);

// =====================================
// MAIN WEBPAGE
// =====================================

void handleRoot()
{
    Serial.println("HTTP REQUEST: ROOT PAGE");

    String page =
        "<html><body style='font-family:Arial;text-align:center;'>"
        "<h1>AI Companion Robot</h1>"
        "<h2>Camera Photograph Test</h2>"
        "<p><a href='/capture'>Take Photograph</a></p>"
        "</body></html>";

    server.send(200, "text/html", page);
}

// =====================================
// SINGLE IMAGE CAPTURE
// =====================================

void handleCapture()
{
    Serial.println("Capturing image...");

    camera_fb_t *fb = esp_camera_fb_get();

    if (!fb)
    {
        server.send(500, "text/plain", "Capture failed");
        return;
    }

    WiFiClient client = server.client();

    client.printf(
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: image/jpeg\r\n"
        "Content-Length: %u\r\n"
        "Connection: close\r\n\r\n",
        (unsigned int)fb->len);

    client.write(fb->buf, fb->len);

    esp_camera_fb_return(fb);

    Serial.println("Image sent!");
}
// =====================================
// SERVER INITIALIZATION
// =====================================

void startWebServer()
{
    server.on("/", HTTP_GET, handleRoot);
    server.on("/capture", HTTP_GET, handleCapture);

    server.begin();

    Serial.println("\nWeb server started!");
    Serial.println("Open: http://192.168.137.9");
}

// =====================================
// SERVER LOOP
// =====================================

void handleWebServer()
{
    server.handleClient();
}
