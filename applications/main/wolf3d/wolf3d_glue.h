/* wolf3d_glue.h — interface between wolf3d_app.c (C) and the
 * SDL shim / display and input pipeline (C++). */

#ifndef WOLF3D_GLUE_H
#define WOLF3D_GLUE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

struct Gui;
typedef struct Gui Gui;
struct FuriPubSub;
typedef struct FuriPubSub FuriPubSub;

/* Lifecycle */
void  wolf3d_glue_setup(Gui* gui, FuriPubSub* input_events);
void  wolf3d_glue_teardown(void);
void  wolf3d_glue_show_splash(void);

/* Wolf4SDL's Quit() longjmps back here instead of calling exit(). */
int   wolf3d_glue_set_quit_jmp(void);
void  wolf3d_glue_do_quit(void) __attribute__((noreturn));

/* Called by the renderer: push the 8-bit indexed framebuffer (320x200)
 * to the panel. The palette is kept internally. */
void  wolf3d_glue_present_indexed(const uint8_t* pixels,
                                  int width, int height, int pitch);
void  wolf3d_glue_set_palette(const uint8_t* rgb_triplets, int first, int count);

/* Time / mutex helpers used by sdl_glue.cpp */
uint32_t wolf3d_glue_ticks_ms(void);
void     wolf3d_glue_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif
