// A web page on the Pi: change the picture from a phone while a game runs. One small thread, no libraries.
#pragma once
#include <stdbool.h>
#include <stdint.h>
bool web_start(int port);
void web_frame(void);                 // call from the render thread after each finished frame: applies changes and takes the picture
bool web_set(const char *name, const char *value);      // one setting, by the names of GLIDEISA.CFG and --lab. False: not known
