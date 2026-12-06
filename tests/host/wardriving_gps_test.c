#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../applications/main/wardriving/wardriving_gps.h"

static void feed(WardriveGps* gps, const char* text, bool* updated) {
    for(const char* p = text; *p; p++) {
        if(wardrive_gps_feed(gps, *p)) *updated = true;
    }
}

int main(void) {
    WardriveGps gps;
    bool updated;

    /* Standard RMC example: 48 07.038 N, 011 31.000 E. */
    wardrive_gps_reset(&gps);
    updated = false;
    feed(&gps, "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n", &updated);
    assert(updated && gps.valid);
    assert(gps.lat_e6 == 48117300);
    assert(gps.lon_e6 == 11516666);

    /* GGA with a fix, southern and western hemispheres. */
    wardrive_gps_reset(&gps);
    updated = false;
    feed(&gps, "$GNGGA,092750.000,5321.6802,S,00630.3372,W,1,8,1.03,61.7,M,55.2,M,,*75\r\n", &updated);
    assert(updated && gps.valid);
    assert(gps.lat_e6 == -53361336);
    assert(gps.lon_e6 == -6505620);

    /* Bad checksum is rejected. */
    wardrive_gps_reset(&gps);
    updated = false;
    feed(&gps, "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*00\r\n", &updated);
    assert(!updated && !gps.valid);

    /* Void status clears the fix. */
    wardrive_gps_reset(&gps);
    gps.valid = true;
    updated = false;
    {
        const char* s = "$GPRMC,123519,V,,,,,,,230394,,*";
        char buf[96];
        unsigned char sum = 0;
        for(const char* p = s + 1; *p != '*'; p++) sum ^= (unsigned char)*p;
        snprintf(buf, sizeof(buf), "%s%02X\r\n", s, sum);
        feed(&gps, buf, &updated);
    }
    assert(updated && !gps.valid);

    puts("wardriving_gps_test ok");
    return 0;
}
