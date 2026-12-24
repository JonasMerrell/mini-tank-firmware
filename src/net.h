// Wi-Fi (AP or home network), web page, WebSocket control link.
// Incoming WebSocket messages are queued and handled in the main loop
// (net::poll), so all drive/settings state is touched from one task only.
#pragma once
#include <Arduino.h>

namespace net {

void begin();               // blocking up to STA_CONNECT_MS if a home network is set
void poll(uint32_t now);    // handle queued messages, push status, housekeeping
int clients();
String summary();           // "AP MiniTank-1A2B 192.168.4.1" etc.

// Shared command handler (WebSocket and serial console use the same JSON).
// Returns false if the message was not understood.
bool handle(const char *json, size_t len);

bool updating();  // a Wi-Fi firmware update is coming in: don't drive
void requestReboot(uint32_t delayMs = 800);

}  // namespace net
