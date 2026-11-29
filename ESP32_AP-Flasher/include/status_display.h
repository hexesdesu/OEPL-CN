#pragma once

#include <Arduino.h>

#ifdef HAS_STATUS_DISPLAY

// Start the direct status panel: ILI9488 over SPI, CH32V003 IO expander for
// LCD reset/backlight, GPIO buttons and TF card logging. Called once at the
// end of setup(), after WiFi/NTP/tagDB have been initialised.
void statusDisplayBegin();

#endif
