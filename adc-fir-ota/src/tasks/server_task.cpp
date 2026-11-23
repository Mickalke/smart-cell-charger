#include <WiFi.h>
#include "server_task.h"
#include "imu.h"
#include <WebServer.h>

namespace{

//IPAddress broadcastIP(192,168,4,255);
WebServer server(80);

const char* ssid = "smart_charger";
const char* password = "1234";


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

}



bool startServer()
{
    defineServerRequestHandling();
    return true;
};