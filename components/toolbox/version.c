#include "version.h"
#include "fw_version.h"
#include <stdlib.h>
#include <string.h>

#ifndef TERF_GIT_HASH
#define TERF_GIT_HASH "unknown"
#endif
#ifndef TERF_GIT_BRANCH
#define TERF_GIT_BRANCH "unknown"
#endif
#ifndef TERF_GIT_DIRTY
#define TERF_GIT_DIRTY 0
#endif

struct Version {
    const char* git_hash;
    const char* git_branch;
    const char* git_branch_num;
    const char* build_date;
    const char* version;
    const char* custom_name;
    const char* firmware_origin;
    const char* git_origin;
    uint8_t target;
    bool dirty_flag;
};

static Version firmware_version = {
    .git_hash = TERF_GIT_HASH,
    .git_branch = TERF_GIT_BRANCH,
    .git_branch_num = "0",
    .build_date = __DATE__,
    .version = FURI_ESP32_VERSION,
    .custom_name = NULL,
    .firmware_origin = "TERF",
    .git_origin = "local",
    .target = 32,
    .dirty_flag = TERF_GIT_DIRTY,
};

const Version* version_get(void) {
    return &firmware_version;
}

const char* version_get_githash(const Version* v) {
    if(!v) v = version_get();
    return v->git_hash;
}

const char* version_get_gitbranch(const Version* v) {
    if(!v) v = version_get();
    return v->git_branch;
}

const char* version_get_gitbranchnum(const Version* v) {
    if(!v) v = version_get();
    return v->git_branch_num;
}

const char* version_get_builddate(const Version* v) {
    if(!v) v = version_get();
    return v->build_date;
}

const char* version_get_version(const Version* v) {
    if(!v) v = version_get();
    return v->version;
}

const char* version_get_custom_name(const Version* v) {
    if(!v) v = version_get();
    return v->custom_name;
}

void version_set_custom_name(Version* v, const char* name) {
    /* NULL means "the global Version", exactly as it does in
     * version_get_custom_name() above. This used to return instead, so the two
     * disagreed: namechanger set the name with NULL (silently discarded), then
     * read it back with NULL (which DID resolve to the global one) and applied
     * that -- re-applying the MAC-derived default it was trying to replace. The
     * custom device name could therefore never survive a reboot. */
    if(!v) v = (Version*)version_get();
    v->custom_name = name;
}

uint8_t version_get_target(const Version* v) {
    if(!v) v = version_get();
    return v->target;
}

bool version_get_dirty_flag(const Version* v) {
    if(!v) v = version_get();
    return v->dirty_flag;
}

const char* version_get_firmware_origin(const Version* v) {
    if(!v) v = version_get();
    return v->firmware_origin;
}

const char* version_get_git_origin(const Version* v) {
    if(!v) v = version_get();
    return v->git_origin;
}
