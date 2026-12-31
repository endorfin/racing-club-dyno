#pragma once
#include <Arduino.h>

#define SETUP_ADDRESS "192.168.4.1"

typedef void (*NetworkSaved)(const String &ssid, const String &password);

void networkBegin(const String &ssid, const String &password, const char *hostname, NetworkSaved onSaved);
// While `watched`, somebody has the page open and must not lose the setup WLAN.
void networkLoop(bool watched);
bool networkCommand(const char *line);
bool networkConnected();
const char *networkIp();
// The WLAN the board opens itself to be set up, empty while there is none.
const char *networkSetupName();
const char *networkSetupPassword();
// Whether a phone has joined it.
bool networkGuest();
String networkScan();
