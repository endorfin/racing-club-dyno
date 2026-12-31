#pragma once
#include <Arduino.h>

#define COMMAND_MAX 64
#define MESSAGE_MAX 244

void bluetoothStart();
void bluetoothStop();
bool bluetoothConnected();
bool bluetoothTake(char (&command)[COMMAND_MAX + 1]);
// Characters that fit into one message right now.
size_t bluetoothRoom();
// False if the message did not go out, for example because too many are waiting.
bool bluetoothSend(const char *message);
