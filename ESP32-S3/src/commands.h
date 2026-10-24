#ifndef COMMANDS_H
#define COMMANDS_H

#include <Arduino.h>

// Runs one command and returns its reply. UART communication stays in main.cpp.
const char *commands_handle(const String &command);

#endif
