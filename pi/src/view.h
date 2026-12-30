// The picture, sent over the network to one viewer at a time: tools/dosbox shows it in DOSBox's window. For trying things without a monitor.
#pragma once
#include <stdbool.h>
bool view_start(int port);
void view_frame(void);                   // GL thread, after each picture. Skips it when the last one is still on its way
