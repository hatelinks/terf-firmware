#pragma once

#ifndef UNUSED
#define UNUSED(x) (void)(x)
#endif

#ifndef FURI_SWAP
#define FURI_SWAP(x, y)      \
    do {                     \
        __typeof__(x) t = x; \
        x = y;               \
        y = t;               \
    } while(0)
#endif

#ifndef FURI_DEPRECATED
#define FURI_DEPRECATED
#endif

#ifndef COUNT_OF
#define COUNT_OF(x) (sizeof(x) / sizeof(x[0]))
#endif

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef CLAMP
#define CLAMP(x, upper, lower) (MIN(upper, MAX(x, lower)))
#endif
