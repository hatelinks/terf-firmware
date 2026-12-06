#include "wardriving_gps.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void wardrive_gps_reset(WardriveGps* gps) {
    memset(gps, 0, sizeof(*gps));
}

static int wardrive_gps_hex(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* ddmm.mmmm (or dddmm.mmmm) plus hemisphere to signed microdegrees. */
static bool wardrive_gps_coord(const char* field, char hemi, uint8_t deg_digits, int32_t* out) {
    if(!field || strlen(field) < (size_t)deg_digits + 3U) return false;
    int32_t degrees = 0;
    for(uint8_t i = 0; i < deg_digits; i++) {
        if(!isdigit((unsigned char)field[i])) return false;
        degrees = degrees * 10 + (field[i] - '0');
    }
    const char* minutes = field + deg_digits;
    if(!isdigit((unsigned char)minutes[0]) || !isdigit((unsigned char)minutes[1])) return false;
    int32_t whole = (minutes[0] - '0') * 10 + (minutes[1] - '0');
    if(minutes[2] != '.' && minutes[2] != '\0') return false;
    /* Fractional minutes to a millionth: up to six digits kept. */
    int32_t frac = 0;
    int32_t scale = 1000000;
    if(minutes[2] == '.') {
        for(const char* p = minutes + 3; *p && scale > 1; p++) {
            if(!isdigit((unsigned char)*p)) return false;
            scale /= 10;
            frac += (*p - '0') * scale;
        }
    }
    /* minutes * 1e6 / 60 */
    int64_t micro_minutes = (int64_t)whole * 1000000 + frac;
    int64_t value = (int64_t)degrees * 1000000 + micro_minutes / 60;
    if(hemi == 'S' || hemi == 'W') value = -value;
    else if(hemi != 'N' && hemi != 'E') return false;
    *out = (int32_t)value;
    return true;
}

bool wardrive_gps_parse_sentence(WardriveGps* gps, const char* sentence) {
    if(!gps || !sentence || sentence[0] != '$') return false;
    const char* star = strchr(sentence, '*');
    if(!star || strlen(star) < 3) return false;

    uint8_t sum = 0;
    for(const char* p = sentence + 1; p < star; p++) sum ^= (uint8_t)*p;
    const int hi = wardrive_gps_hex(star[1]);
    const int lo = wardrive_gps_hex(star[2]);
    if(hi < 0 || lo < 0 || sum != (uint8_t)((hi << 4) | lo)) return false;

    char body[WARD_GPS_LINE_MAX];
    const size_t len = (size_t)(star - sentence - 1);
    if(len == 0 || len >= sizeof(body)) return false;
    memcpy(body, sentence + 1, len);
    body[len] = '\0';

    char* fields[16];
    size_t count = 0;
    char* p = body;
    fields[count++] = p;
    while(*p && count < 16) {
        if(*p == ',') {
            *p = '\0';
            fields[count++] = p + 1;
        }
        p++;
    }
    if(strlen(fields[0]) != 5) return false;
    const char* type = fields[0] + 2;

    if(strcmp(type, "RMC") == 0 && count >= 7) {
        /* time, status, lat, N/S, lon, E/W */
        if(fields[2][0] != 'A') {
            gps->valid = false;
            return true;
        }
        int32_t lat, lon;
        if(!wardrive_gps_coord(fields[3], fields[4][0], 2, &lat) ||
           !wardrive_gps_coord(fields[5], fields[6][0], 3, &lon)) {
            gps->valid = false;
            return true;
        }
        gps->lat_e6 = lat;
        gps->lon_e6 = lon;
        gps->valid = true;
        return true;
    }
    if(strcmp(type, "GGA") == 0 && count >= 7) {
        /* time, lat, N/S, lon, E/W, quality */
        if(fields[6][0] == '0' || fields[6][0] == '\0') {
            gps->valid = false;
            return true;
        }
        int32_t lat, lon;
        if(!wardrive_gps_coord(fields[2], fields[3][0], 2, &lat) ||
           !wardrive_gps_coord(fields[4], fields[5][0], 3, &lon)) {
            gps->valid = false;
            return true;
        }
        gps->lat_e6 = lat;
        gps->lon_e6 = lon;
        gps->valid = true;
        return true;
    }
    return false;
}

bool wardrive_gps_feed(WardriveGps* gps, char c) {
    if(c == '$') {
        gps->length = 0;
        gps->overflow = false;
    }
    if(c == '\r' || c == '\n') {
        bool updated = false;
        if(gps->length > 0 && !gps->overflow) {
            gps->line[gps->length] = '\0';
            updated = wardrive_gps_parse_sentence(gps, gps->line);
        }
        gps->length = 0;
        gps->overflow = false;
        return updated;
    }
    if(gps->length + 1U < WARD_GPS_LINE_MAX) {
        gps->line[gps->length++] = c;
    } else {
        gps->overflow = true;
    }
    return false;
}
