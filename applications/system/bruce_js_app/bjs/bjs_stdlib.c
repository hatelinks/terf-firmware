/* Instantiates the generated standard library table. */

/* mquickjs math helpers share names with the mJS math module linked into the
 * same firmware; components/mquickjs renames them the same way. */
#define js_math_sign mquickjs_js_math_sign
#define js_math_clz32 mquickjs_js_math_clz32
#define js_math_atan2 mquickjs_js_math_atan2
#define js_math_pow mquickjs_js_math_pow
#define js_math_random mquickjs_js_math_random

#include "bjs_i.h"

#include <bjs_stdlib.h>
