// First-run / fallback setup: the device opens a hotspot, the owner joins it from a phone,
// and a captive web page asks for their home Wi-Fi.
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "portal.h"
#include "settings.h"

static WebServer server(80);
static DNSServer dns;
static String networkOptions;
static bool saved = false;

static const char PAGE_HEAD[] PROGMEM = R"html(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Duck-Dive setup</title>
<style>
body{font-family:system-ui,sans-serif;margin:0;background:#f4f1e6;color:#222}
header{background:linear-gradient(90deg,#2e7d4f,#2a52a0);color:#f2d23c;padding:18px 20px;font-weight:700;font-size:22px}
main{padding:20px;max-width:420px;margin:auto}
label{display:block;margin:14px 0 6px;font-weight:600}
select,input{width:100%;box-sizing:border-box;padding:12px;font-size:16px;border:2px solid #2a52a0;border-radius:8px;background:#fff}
button{margin-top:22px;width:100%;padding:14px;font-size:18px;font-weight:700;border:0;border-radius:8px;background:#2a52a0;color:#fff}
.note{font-size:14px;color:#555}
</style></head><body><header>Duck-Dive setup</header><main>
)html";

static void handleRoot() {
  String html = FPSTR(PAGE_HEAD);
  html += F("<p>Connect your surf display to your home Wi-Fi.</p><form method='POST' action='/save'>"
            "<label>Wi-Fi network</label><select name='ssid_pick' onchange=\"document.getElementById('o').style.display=this.value==''?'block':'none'\">");
  html += networkOptions;
  html += F("<option value=''>Other network...</option></select>"
            "<div id='o' style='display:none'><label>Network name</label><input name='ssid_other' autocapitalize='none'></div>"
            "<label>Password</label><input name='pass' type='password' autocapitalize='none'>"
            "<button type='submit'>Connect</button></form>"
            "<p class='note'>Device ID: ");
  html += deviceId();
  html += F("</p></main></body></html>");
  server.send(200, "text/html", html);
}

static void handleSave() {
  String ssid = server.arg("ssid_pick");
  if (ssid.isEmpty()) ssid = server.arg("ssid_other");
  String pass = server.arg("pass");
  String html = FPSTR(PAGE_HEAD);
  if (ssid.isEmpty()) {
    html += F("<p>Please pick a network.</p><p><a href='/'>Back</a></p></main></body></html>");
    server.send(200, "text/html", html);
    return;
  }
  WiFi.begin(ssid.c_str(), pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(200);
  if (WiFi.status() == WL_CONNECTED) {
    strlcpy(settings.ssid, ssid.c_str(), sizeof(settings.ssid));
    strlcpy(settings.pass, pass.c_str(), sizeof(settings.pass));
    saveSettings();
    saved = true;
    html += F("<h2>Connected!</h2><p>Your Duck-Dive will show the surf forecast in about a minute.</p>"
              "<h2>Next: pick your spots</h2>"
              "<p>1. Close this page. Your phone goes back to your home Wi-Fi.</p>"
              "<p>2. Find the code like <b>SURF-1234</b> in the top-right corner of the display.</p>"
              "<p>3. Open <b>" SITE_URL "</b> on your phone or computer, enter the code and pick up to 3 spots.</p>"
              "<p><a href='https://" SITE_URL "/#pair'>" SITE_URL "</a></p></main></body></html>");
  } else {
    WiFi.disconnect();
    html += F("<h2>That didn't work</h2><p>Check the password and try again.</p>"
              "<p><a href='/'>Try again</a></p></main></body></html>");
  }
  server.send(200, "text/html", html);
}

static void redirectHome() {
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

static String htmlEscape(const String& s) {
  String o;
  for (char c : s) {
    if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;";
    else if (c == '\'') o += "&#39;"; else if (c == '"') o += "&quot;"; else o += c;
  }
  return o;
}

bool runSetupPortal(const String& apName) {
  WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();
  networkOptions = "";
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (s.isEmpty() || networkOptions.indexOf("'" + htmlEscape(s) + "'") >= 0) continue;
    networkOptions += "<option value='" + htmlEscape(s) + "'>" + htmlEscape(s) + "</option>";
  }
  WiFi.softAP(apName.c_str());
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(redirectHome);  // captive-portal checks land here and get sent to the form
  server.begin();

  saved = false;
  uint32_t t0 = millis();
  while (!saved && millis() - t0 < PORTAL_TIMEOUT_MS) {
    dns.processNextRequest();
    server.handleClient();
    delay(5);
  }
  if (saved) {  // let the phone receive the success page
    uint32_t t1 = millis();
    while (millis() - t1 < 3000) { server.handleClient(); delay(5); }
  }
  server.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  return saved;
}
