#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Minimal NMEA 0183 reader: RMC and GGA sentences, any talker (GP, GN, GL...).
 * Positions are signed microdegrees so no floating point is involved. */

#define WARD_GPS_LINE_MAX 96U

typedef struct {
    char line[WARD_GPS_LINE_MAX];
    uint8_t length;
    bool overflow;
    bool valid;
    int32_t lat_e6;
    int32_t lon_e6;
} WardriveGps;

void wardrive_gps_reset(WardriveGps* gps);

/* Feed one received byte. Returns true when a sentence completed and the fix
 * state (valid, lat_e6, lon_e6) was updated. */
bool wardrive_gps_feed(WardriveGps* gps, char c);

/* Parse one complete sentence without the trailing line ending. */
bool wardrive_gps_parse_sentence(WardriveGps* gps, const char* sentence);
