#include <WiFi.h>
#include "server_task.h"
#include "imu.h"
#include <WebServer.h>

WebServer server(80);

namespace{

//IPAddress broadcastIP(192,168,4,255);





void handleRoot()
{
    String html = R"rawliteral(
    <html>
    <head>
    <title>Smart Charger Control Panel</title>
    <script>
    async function fetchData() {
        imu_data = await(await fetch('/imu')).text();
        accel_data = imu_data.split(',');
        document.getElementById('accel_x').innerText = "AX: " + accel_data[0];
        document.getElementById('accel_y').innerText = "AY: " + accel_data[1];
        document.getElementById('accel_z').innerText = "AZ: " + accel_data[2];
    }
    setInterval(fetchData, 200);
    </script>
    </head>
    <body onload = fetchData()>

    <div id="accel_x">AX: ...</div>
    <div id="accel_y">AY: ...</div>
    <div id="accel_z">AZ: ...</div>
    </body>
    </html>

    )rawliteral";
    server.send(200, "text/html", html);
}
void defineServerRequestHandling()
{
    server.on("/", handleRoot);
    server.on("/imu", [](){
        server.send(200, "text/plain", imu_dane().accelToString());
    });
    server.begin();
}
/*
void handleRoot()
{
    String html = R"rawliteral(
    <!DOCTYPE html>
    <html lang="pl">
    <head>
        <meta charset="utf-8">
        <title>Hello World</title>
    </head>
    <body>
        <h1>Hello World!</h1>
    </body>
    </html>
    )rawliteral";
    server.send(200, "text/html", html);
}
    */
}



void serverTask(void* param)
{
    for (;;)
    {
        server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

bool startServer()
{
    defineServerRequestHandling();
    xTaskCreate(serverTask, "server", 4096, nullptr, 10, nullptr);
    return true;
}