// Minimal Furi surface for building the canvas on the host.
#pragma once

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <core/common_defines.h>

#define furi_check(x)  assert(x)
#define furi_assert(x) assert(x)
#define furi_crash()   abort()

typedef struct FuriMutex FuriMutex;
typedef struct FuriTimer FuriTimer;
typedef enum { FuriMutexTypeNormal, FuriMutexTypeRecursive } FuriMutexType;
typedef enum { FuriStatusOk } FuriStatus;
#define FuriWaitForever 0xFFFFFFFFu

static inline FuriMutex* furi_mutex_alloc(FuriMutexType type) {
    (void)type;
    return (FuriMutex*)calloc(1, 1);
}
static inline void furi_mutex_free(FuriMutex* mutex) {
    free(mutex);
}
static inline FuriStatus furi_mutex_acquire(FuriMutex* mutex, uint32_t timeout) {
    (void)mutex;
    (void)timeout;
    return FuriStatusOk;
}
static inline FuriStatus furi_mutex_release(FuriMutex* mutex) {
    (void)mutex;
    return FuriStatusOk;
}

/* The firmware allocator returns zeroed memory. */
#define malloc(size) calloc(1, (size))

/* Time stands still on the host; the preview sets it by hand. */
extern uint32_t preview_tick;
static inline uint32_t furi_get_tick(void) {
    return preview_tick;
}
static inline uint32_t furi_kernel_get_tick_frequency(void) {
    return 1000;
}
static inline void furi_delay_ms(uint32_t ms) {
    preview_tick += ms;
}
