/* Runs a Bruce JS script on the host with the real engine and bindings.
 *
 *   bjs_host [--root DIR] [--input SPEC] [--limit MS] [--ppm FILE]
 *            [--log FILE] [--serial-in TEXT] [--no-sd] [--wifi] script.js
 *   bjs_host --eval EXPR
 *
 * Prints one RESULT line. Exit code 0 when the script finished or was
 * stopped by a key press, 1 on an uncaught error. */
#include "port_host.h"

#include <bjs.h>

#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    const char* script = NULL;
    const char* input = NULL;
    const char* ppm = NULL;
    const char* eval = NULL;
    const char* log_path = NULL;
    bool wifi = false;
    host.root = "/tmp/bjs_root";
    host.time_limit_ms = 120000;
    for(int i = 1; i < argc; i++) {
        const char* a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : NULL;
        if(!strcmp(a, "--root") && v) {
            host.root = v;
            i++;
        } else if(!strcmp(a, "--input") && v) {
            input = v;
            i++;
        } else if(!strcmp(a, "--limit") && v) {
            host.time_limit_ms = (uint32_t)strtoul(v, NULL, 10);
            i++;
        } else if(!strcmp(a, "--ppm") && v) {
            ppm = v;
            i++;
        } else if(!strcmp(a, "--log") && v) {
            log_path = v;
            i++;
        } else if(!strcmp(a, "--serial-in") && v) {
            host.serial_input = v;
            i++;
        } else if(!strcmp(a, "--eval") && v) {
            eval = v;
            i++;
        } else if(!strcmp(a, "--wifi")) {
            wifi = true;
        } else if(!strcmp(a, "--no-sd")) {
            host.no_sd = true;
        } else {
            script = a;
        }
    }
    if(!script && !eval) {
        fprintf(stderr, "usage: bjs_host [options] script.js | --eval EXPR\n");
        return 2;
    }
    if(log_path) host.log = !strcmp(log_path, "-") ? stderr : fopen(log_path, "w");

    host_reset();
    host.wifi_connected = wifi;
    if(!host_set_input(input)) return 2;

    BjsResult r;
    bool ok;
    if(eval) {
        BjsRunOptions opt = {.gui = false, .return_value = true};
        ok = bjs_run(eval, strlen(eval), NULL, &opt, &r);
        printf("%s\n", r.message);
        return ok ? 0 : 1;
    }
    BjsRunOptions opt = {.gui = true, .return_value = false};
    ok = bjs_run_file(script, &opt, &r);
    if(ppm) host_write_ppm(ppm);
    fflush(stdout);
    fprintf(
        stderr,
        "RESULT ok=%d aborted=%d timed_out=%d start_ms=%u run_ms=%u tx=%d presents=%d message=%s\n",
        r.ok,
        r.aborted,
        host.timed_out,
        r.start_ms,
        r.run_ms,
        host.tx_count,
        host.presents,
        r.message);
    if(host.log && host.log != stderr) fclose(host.log);
    return ok ? 0 : 1;
}
