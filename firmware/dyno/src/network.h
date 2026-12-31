#pragma once
#include <Arduino.h>

#define SETUP_ADDRESS "192.168.4.1"

typedef void (*NetworkSaved)(const String &ssid, const String &password);

void networkBegin(const String &ssid, const String &password, const char *hostname, NetworkSaved onSaved);
// While `watched`, somebody has the page open and must not lose the setup WLAN. It takes the antenna away from
// Bluetooth, so without being `wanted` it does not open.
void networkLoop(bool watched, bool wanted);
bool networkCommand(const char *line);
bool networkConnected();
// Whether this host answers. Unlike a secure connection this takes hardly any memory.
bool networkReaches(const char *host);
const char *networkIp();
// The WLAN the board opens itself to be set up, empty while there is none.
const char *networkSetupName();
const char *networkSetupPassword();
// Whether a phone has joined it.
bool networkGuest();
String networkScan();
