/* Built-in screens used by dialog.*, keyboard.keyboard() and the runtime:
 * notices, message boxes, menus, the wheel keyboard, the file picker and the
 * text viewer. Everything is drawn on the script screen surface. */
#include "bjs_i.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CW BJS_FONT_CELL_W
#define CH BJS_FONT_CELL_H

#define COL_TEXT 0xFFFF
#define COL_DIM 0x8410
#define COL_INFO 0x041F
#define COL_SUCCESS 0x07E0
#define COL_WARNING 0xFFE0
#define COL_ERROR 0xF800

static BjsSurface* scr(void) {
    if(!bjs_rt.gui || !bjs_rt.screen.px) return NULL;
    return &bjs_rt.screen;
}

static void serial_line(const char* prefix, const char* text) {
    if(prefix) bjs_port_serial_write(prefix, strlen(prefix));
    if(text) bjs_port_serial_write(text, strlen(text));
    bjs_port_serial_write("\r\n", 2);
}

/* ---- text wrapping ---- */

static int utf8_len(const char* s, int bytes) {
    int n = 0;
    for(int i = 0; i < bytes; i++) {
        if(((unsigned char)s[i] & 0xC0) != 0x80) n++;
    }
    return n;
}

/* Finds the next wrapped line starting at text[pos]. Breaks at '\n', else at
 * the last space that fits, else hard. Returns the line length in bytes and
 * sets *next to the start of the following line. */
static int wrap_line(const char* text, int pos, int max_chars, int* next) {
    int i = pos;
    int chars = 0;
    int last_space = -1;
    if(max_chars < 1) max_chars = 1;
    while(text[i] && text[i] != '\n') {
        if(((unsigned char)text[i] & 0xC0) != 0x80) {
            if(chars == max_chars) break;
            chars++;
        }
        if(text[i] == ' ') last_space = i;
        i++;
    }
    if(!text[i] || text[i] == '\n') {
        *next = text[i] ? i + 1 : i;
        int end = i;
        if(end > pos && text[end - 1] == '\r') end--;
        return end - pos;
    }
    if(last_space > pos) {
        *next = last_space + 1;
        return last_space - pos;
    }
    *next = i;
    return i - pos;
}

static void draw_span(BjsSurface* s, int x, int y, const char* text, int len, int size, uint16_t fg, int32_t bg) {
    char buf[128];
    if(len >= (int)sizeof(buf)) len = sizeof(buf) - 1;
    memcpy(buf, text, len);
    buf[len] = '\0';
    bjs_gfx_text_at(s, x, y, buf, size, fg, bg);
}

static void draw_centered(BjsSurface* s, int y, const char* text, int size, uint16_t fg, int32_t bg) {
    int w = utf8_len(text, strlen(text)) * CW * size;
    int x = (s->w - w) / 2;
    if(x < 0) x = 0;
    bjs_gfx_text_at(s, x, y, text, size, fg, bg);
}

/* Draws wrapped text inside a box, returns the number of lines drawn. */
static int draw_wrapped(
    BjsSurface* s,
    const char* text,
    int x,
    int y,
    int w,
    int max_lines,
    int size,
    uint16_t fg,
    bool center) {
    int max_chars = w / (CW * size);
    int pos = 0, line = 0;
    int len = strlen(text);
    while(pos < len && line < max_lines) {
        int next;
        int n = wrap_line(text, pos, max_chars, &next);
        int lx = x;
        if(center) lx = x + (w - utf8_len(text + pos, n) * CW * size) / 2;
        draw_span(s, lx, y + line * CH * size, text + pos, n, size, fg, -1);
        line++;
        pos = next;
    }
    return line;
}

static int count_lines(const char* text, int max_chars) {
    int pos = 0, lines = 0;
    int len = strlen(text);
    while(pos < len) {
        int next;
        wrap_line(text, pos, max_chars, &next);
        lines++;
        pos = next;
    }
    return lines;
}

/* ---- notices ---- */

static uint16_t notice_color(BjsNoticeKind kind) {
    switch(kind) {
    case BjsNoticeSuccess:
        return COL_SUCCESS;
    case BjsNoticeWarning:
        return COL_WARNING;
    case BjsNoticeError:
        return COL_ERROR;
    default:
        return COL_INFO;
    }
}

static void draw_frame(BjsSurface* s, uint16_t color) {
    bjs_gfx_fill_rect(s, 0, 0, s->w, s->h, BJS_BG_COLOR);
    bjs_gfx_round_rect(s, 4, 4, s->w - 8, s->h - 8, 6, color);
}

void bjs_ui_notice(BjsNoticeKind kind, const char* text, bool wait) {
    static const char* const prefix[] = {"[info] ", "[ok] ", "[warning] ", "[error] "};
    BjsSurface* s = scr();
    if(!s) {
        serial_line(prefix[kind], text);
        return;
    }
    uint16_t color = notice_color(kind);
    /* Bruce draws a colored stripe across the middle of the screen. */
    int size = 2;
    int max_chars = (s->w - 20) / (CW * size);
    int lines = count_lines(text, max_chars);
    if(lines > 3) {
        size = 1;
        max_chars = (s->w - 20) / CW;
        lines = count_lines(text, max_chars);
    }
    int max_lines = (s->h - 20) / (CH * size);
    if(lines > max_lines) lines = max_lines;
    int box_h = lines * CH * size + 16;
    int box_y = (s->h - box_h) / 2;
    bjs_gfx_fill_round_rect(s, 4, box_y, s->w - 8, box_h, 6, color);
    uint16_t fg = (kind == BjsNoticeWarning || kind == BjsNoticeSuccess) ? 0x0000 : COL_TEXT;
    draw_wrapped(s, text, 10, box_y + 8, s->w - 20, lines, size, fg, true);
    bjs_present(true);
    if(wait) {
        bjs_clear_keys();
        bjs_wait_key();
    }
}

void bjs_ui_error_screen(const char* title, const char* text) {
    BjsSurface* s = scr();
    if(!s) {
        serial_line(title, NULL);
        serial_line(NULL, text);
        return;
    }
    draw_frame(s, COL_ERROR);
    draw_centered(s, 10, title, 2, COL_ERROR, -1);
    draw_wrapped(s, text, 10, 32, s->w - 20, (s->h - 50) / CH, 1, COL_TEXT, false);
    draw_centered(s, s->h - 14, "Press any key", 1, COL_DIM, -1);
    bjs_present(true);
    bjs_clear_keys();
    bjs_wait_key();
}

/* ---- message box ---- */

int bjs_ui_message(const char* text, const char* left, const char* center, const char* right) {
    BjsSurface* s = scr();
    if(!s) {
        serial_line(NULL, text);
        return -1;
    }
    const char* labels[3] = {left, center, right};
    int ids[3];
    int count = 0;
    for(int i = 0; i < 3; i++) {
        if(labels[i] && labels[i][0]) ids[count++] = i;
    }
    int sel = 0;
    bjs_clear_keys();
    for(;;) {
        draw_frame(s, BJS_PRI_COLOR);
        int text_bottom = count ? s->h - 36 : s->h - 12;
        int size = 2;
        if(count_lines(text, (s->w - 24) / (CW * 2)) > (text_bottom - 14) / (CH * 2)) size = 1;
        draw_wrapped(s, text, 12, 14, s->w - 24, (text_bottom - 14) / (CH * size), size, COL_TEXT, true);
        if(count) {
            int bw = (s->w - 16) / count;
            for(int i = 0; i < count; i++) {
                int bx = 8 + i * bw;
                const char* label = labels[ids[i]];
                bool active = i == sel;
                bjs_gfx_fill_round_rect(s, bx + 2, s->h - 32, bw - 4, 22, 4, active ? BJS_PRI_COLOR : BJS_BG_COLOR);
                bjs_gfx_round_rect(s, bx + 2, s->h - 32, bw - 4, 22, 4, BJS_PRI_COLOR);
                int tw = utf8_len(label, strlen(label)) * CW;
                bjs_gfx_text_at(s, bx + (bw - tw) / 2, s->h - 25, label, 1, COL_TEXT, -1);
            }
        }
        BjsKey k = bjs_wait_key();
        if(k == BjsKeyNone) return -1;
        if(!count) return -1;
        if(k == BjsKeyEsc) return -1;
        if(k == BjsKeySel) return ids[sel];
        if(k == BjsKeyPrev) sel = (sel + count - 1) % count;
        if(k == BjsKeyNext) sel = (sel + 1) % count;
    }
}

/* ---- menu ---- */

int bjs_ui_menu(const char* title, const char* const* items, int count, int selected) {
    BjsSurface* s = scr();
    if(!s || count <= 0) return -1;
    int top = (title && title[0]) ? 26 : 8;
    int row_h = CH * 2 + 4;
    int rows = (s->h - top - 6) / row_h;
    if(rows < 1) rows = 1;
    int sel = (selected >= 0 && selected < count) ? selected : 0;
    int first = 0;
    int max_chars = (s->w - 28) / (CW * 2);
    bjs_clear_keys();
    for(;;) {
        if(sel < first) first = sel;
        if(sel >= first + rows) first = sel - rows + 1;
        draw_frame(s, BJS_PRI_COLOR);
        if(top > 8) draw_centered(s, 8, title, 1, BJS_PRI_COLOR, -1);
        for(int r = 0; r < rows && first + r < count; r++) {
            int i = first + r;
            int y = top + r * row_h;
            bool active = i == sel;
            if(active) bjs_gfx_fill_round_rect(s, 10, y, s->w - 20, row_h - 2, 4, BJS_PRI_COLOR);
            const char* item = items[i] ? items[i] : "";
            int len = strlen(item);
            int next;
            int n = wrap_line(item, 0, max_chars, &next);
            if(n > len) n = len;
            draw_span(s, 16, y + 2, item, n, 2, COL_TEXT, -1);
        }
        if(count > rows) {
            int bar_h = (s->h - top - 6) * rows / count;
            if(bar_h < 4) bar_h = 4;
            int bar_y = top + (s->h - top - 6 - bar_h) * sel / (count - 1);
            bjs_gfx_fill_rect(s, s->w - 8, bar_y, 2, bar_h, BJS_PRI_COLOR);
        }
        BjsKey k = bjs_wait_key();
        if(k == BjsKeyNone || k == BjsKeyEsc) return -1;
        if(k == BjsKeySel) return sel;
        if(k == BjsKeyPrev) sel = (sel + count - 1) % count;
        if(k == BjsKeyNext) sel = (sel + 1) % count;
    }
}

/* ---- wheel keyboard ---- */

enum {
    KbOk = -1,
    KbDel = -2,
    KbSpace = -3,
    KbShift = -4,
    KbCancel = -5,
};

static const char kb_text[] = "abcdefghijklmnopqrstuvwxyz0123456789-_.,:;!?@#/\\()[]{}+=*&%$'\"<>~^|`";
static const char kb_num[] = "0123456789.-+";
static const char kb_hex[] = "0123456789ABCDEF";

static const char* kb_special_label(int code) {
    switch(code) {
    case KbOk:
        return "OK";
    case KbDel:
        return "DEL";
    case KbSpace:
        return "SPC";
    case KbShift:
        return "Aa";
    default:
        return "ESC";
    }
}

bool bjs_ui_keyboard(const char* title, char* buf, size_t size, int max_len, bool mask, int mode) {
    BjsSurface* s = scr();
    if(!s || size == 0) return false;
    if(max_len <= 0 || max_len >= (int)size) max_len = size - 1;
    const char* chars = mode == 1 ? kb_num : (mode == 2 ? kb_hex : kb_text);
    int nchars = strlen(chars);
    /* Specials first so OK and DEL are one wheel step away. */
    int specials[5];
    int nspecial = 0;
    specials[nspecial++] = KbOk;
    specials[nspecial++] = KbDel;
    if(mode == 0) {
        specials[nspecial++] = KbSpace;
        specials[nspecial++] = KbShift;
    }
    specials[nspecial++] = KbCancel;
    int total = nspecial + nchars;
    int sel = nspecial; /* first character */
    bool upper = false;
    size_t len = strlen(buf);
    if((int)len > max_len) {
        len = max_len;
        buf[len] = '\0';
    }
    const int key_w = 18, key_h = 17;
    const int cols = (s->w - 16) / key_w;
    bjs_clear_keys();
    for(;;) {
        draw_frame(s, BJS_PRI_COLOR);
        if(title && title[0]) {
            int n;
            int tl = wrap_line(title, 0, (s->w - 16) / CW, &n);
            draw_span(s, 8, 8, title, tl, 1, BJS_PRI_COLOR, -1);
        }
        /* input line, showing the tail if it is long */
        bjs_gfx_rect(s, 8, 18, s->w - 16, 20, COL_DIM);
        char shown[64];
        int vis = (s->w - 24) / (CW * 2) - 1;
        if(vis > (int)sizeof(shown) - 2) vis = sizeof(shown) - 2;
        int start = (int)len > vis ? (int)len - vis : 0;
        int k = 0;
        for(int i = start; i < (int)len; i++) shown[k++] = mask ? '*' : buf[i];
        shown[k++] = '_';
        shown[k] = '\0';
        bjs_gfx_text_at(s, 12, 21, shown, 2, COL_TEXT, -1);
        char counter[16];
        snprintf(counter, sizeof(counter), "%d/%d", (int)len, max_len);
        bjs_gfx_text_at(s, s->w - 8 - (int)strlen(counter) * CW, 8, counter, 1, COL_DIM, -1);
        /* special keys row */
        int y = 44;
        int sx = 8;
        for(int i = 0; i < nspecial; i++) {
            const char* label = kb_special_label(specials[i]);
            int w = (s->w - 16) / nspecial;
            bool active = sel == i;
            bjs_gfx_fill_round_rect(s, sx + 1, y, w - 2, key_h, 3, active ? BJS_PRI_COLOR : BJS_BG_COLOR);
            bjs_gfx_round_rect(s, sx + 1, y, w - 2, key_h, 3, BJS_SEC_COLOR);
            const char* l = (specials[i] == KbShift && upper) ? "aA" : label;
            bjs_gfx_text_at(s, sx + (w - (int)strlen(l) * CW) / 2, y + 5, l, 1, COL_TEXT, -1);
            sx += w;
        }
        /* character grid */
        int gy = y + key_h + 4;
        int gx = (s->w - cols * key_w) / 2;
        for(int i = 0; i < nchars; i++) {
            int col = i % cols, row = i / cols;
            int x0 = gx + col * key_w, y0 = gy + row * key_h;
            bool active = sel == nspecial + i;
            if(active) bjs_gfx_fill_round_rect(s, x0 + 1, y0, key_w - 2, key_h - 2, 3, BJS_PRI_COLOR);
            char c[2] = {chars[i], 0};
            if(upper && c[0] >= 'a' && c[0] <= 'z') c[0] -= 32;
            bjs_gfx_text_at(s, x0 + (key_w - CW * 2) / 2 + 1, y0 + 1, c, 2, COL_TEXT, -1);
        }
        BjsKey key = bjs_wait_key();
        if(key == BjsKeyNone) return false;
        if(key == BjsKeyEsc) return false;
        if(key == BjsKeyPrev) sel = (sel + total - 1) % total;
        if(key == BjsKeyNext) sel = (sel + 1) % total;
        if(key != BjsKeySel) continue;
        if(sel < nspecial) {
            switch(specials[sel]) {
            case KbOk:
                return true;
            case KbDel:
                if(len > 0) buf[--len] = '\0';
                break;
            case KbSpace:
                if((int)len < max_len) {
                    buf[len++] = ' ';
                    buf[len] = '\0';
                }
                break;
            case KbShift:
                upper = !upper;
                break;
            default:
                return false;
            }
        } else if((int)len < max_len) {
            char c = chars[sel - nspecial];
            if(upper && c >= 'a' && c <= 'z') c -= 32;
            buf[len++] = c;
            buf[len] = '\0';
        }
    }
}

/* ---- file picker ---- */

typedef struct {
    char** names; /* directories end with '/' */
    int count;
    int cap;
    const char* ext;
} PickList;

static bool ext_match(const char* name, const char* ext) {
    if(!ext || !ext[0] || strcmp(ext, "*") == 0) return true;
    const char* dot = strrchr(name, '.');
    if(!dot) return false;
    dot++;
    /* "js|bjs" or "js,bjs" */
    const char* p = ext;
    while(*p) {
        const char* end = p;
        while(*end && *end != '|' && *end != ',') end++;
        size_t n = end - p;
        if(n && *p == '.') {
            p++;
            n--;
        }
        if(n == strlen(dot) && strncasecmp(dot, p, n) == 0) return true;
        p = *end ? end + 1 : end;
    }
    return false;
}

static void pick_add(void* ctx, const char* name, bool is_dir, uint32_t size) {
    (void)size;
    PickList* l = ctx;
    if(name[0] == '.') return;
    if(!is_dir && !ext_match(name, l->ext)) return;
    if(l->count >= 512) return;
    if(l->count == l->cap) {
        int cap = l->cap ? l->cap * 2 : 32;
        char** n = realloc(l->names, cap * sizeof(char*));
        if(!n) return;
        l->names = n;
        l->cap = cap;
    }
    size_t len = strlen(name);
    char* copy = malloc(len + 2);
    if(!copy) return;
    memcpy(copy, name, len);
    if(is_dir) copy[len++] = '/';
    copy[len] = '\0';
    l->names[l->count++] = copy;
}

static int pick_cmp(const void* a, const void* b) {
    const char* x = *(const char* const*)a;
    const char* y = *(const char* const*)b;
    bool dx = x[strlen(x) - 1] == '/', dy = y[strlen(y) - 1] == '/';
    if(dx != dy) return dx ? -1 : 1;
    return strcasecmp(x, y);
}

static void pick_free(PickList* l) {
    for(int i = 0; i < l->count; i++) free(l->names[i]);
    free(l->names);
    l->names = NULL;
    l->count = l->cap = 0;
}

bool bjs_ui_pick_file(const char* dir, const char* ext, char* out, size_t size) {
    if(!scr()) return false;
    char cur[BJS_PATH_MAX];
    snprintf(cur, sizeof(cur), "%s", dir && dir[0] ? dir : "/ext");
    BjsStat st;
    if(!bjs_port_fs_stat(cur, &st) || !st.is_dir) {
        /* A file path: start in its directory. */
        char* slash = strrchr(cur, '/');
        if(slash && slash != cur) *slash = '\0';
    }
    for(;;) {
        PickList list = {.ext = ext};
        bjs_port_fs_list(cur, pick_add, &list);
        if(list.count > 1) qsort(list.names, list.count, sizeof(char*), pick_cmp);
        bool root = strcmp(cur, "/ext") == 0 || strcmp(cur, "/int") == 0 || strcmp(cur, "/") == 0;
        int extra = root ? 0 : 1;
        int total = list.count + extra;
        const char** items = malloc((total ? total : 1) * sizeof(char*));
        if(!items) {
            pick_free(&list);
            return false;
        }
        if(extra) items[0] = "..";
        for(int i = 0; i < list.count; i++) items[i + extra] = list.names[i];
        int choice = total ? bjs_ui_menu(cur, items, total, 0) : -1;
        if(!total) {
            bjs_ui_notice(BjsNoticeInfo, "Empty folder", true);
        }
        free(items);
        if(choice < 0) {
            pick_free(&list);
            if(!root && !bjs_rt.abort && total == 0) {
                char* slash = strrchr(cur, '/');
                if(slash && slash != cur) {
                    *slash = '\0';
                    continue;
                }
            }
            return false;
        }
        if(extra && choice == 0) {
            pick_free(&list);
            char* slash = strrchr(cur, '/');
            if(slash && slash != cur) *slash = '\0';
            continue;
        }
        const char* name = list.names[choice - extra];
        size_t n = strlen(name);
        if(name[n - 1] == '/') {
            size_t len = strlen(cur);
            if(len + n < sizeof(cur)) {
                cur[len] = '/';
                memcpy(cur + len + 1, name, n - 1);
                cur[len + n] = '\0';
            }
            pick_free(&list);
            continue;
        }
        snprintf(out, size, "%s/%s", cur, name);
        pick_free(&list);
        return true;
    }
}

/* ---- text view ---- */

BjsTextView* bjs_textview_alloc(int x, int y, int w, int h, int size) {
    BjsTextView* tv = calloc(1, sizeof(BjsTextView));
    if(!tv) return NULL;
    tv->x = x;
    tv->y = y;
    tv->w = w > CW ? w : CW;
    tv->h = h > CH ? h : CH;
    tv->size = size < 1 ? 1 : (size > 4 ? 4 : size);
    return tv;
}

void bjs_textview_free(BjsTextView* tv) {
    if(!tv) return;
    if(tv->text) bjs_port_free_large(tv->text);
    free(tv->lines);
    free(tv->lengths);
    free(tv);
}

void bjs_textview_set_text(BjsTextView* tv, const char* text) {
    if(tv->text) bjs_port_free_large(tv->text);
    free(tv->lines);
    free(tv->lengths);
    tv->text = NULL;
    tv->lines = tv->lengths = NULL;
    tv->line_count = 0;
    tv->first = 0;
    if(!text) return;
    size_t len = strlen(text);
    tv->text = bjs_port_malloc_large(len + 1);
    if(!tv->text) return;
    memcpy(tv->text, text, len + 1);
    int max_chars = (tv->w - 4) / (CW * tv->size);
    int count = count_lines(tv->text, max_chars);
    if(!count) return;
    tv->lines = malloc(count * sizeof(int));
    tv->lengths = malloc(count * sizeof(int));
    if(!tv->lines || !tv->lengths) {
        free(tv->lines);
        free(tv->lengths);
        tv->lines = tv->lengths = NULL;
        return;
    }
    int pos = 0;
    for(int i = 0; i < count; i++) {
        int next;
        tv->lines[i] = pos;
        tv->lengths[i] = wrap_line(tv->text, pos, max_chars, &next);
        pos = next;
    }
    tv->line_count = count;
}

int bjs_textview_visible_lines(const BjsTextView* tv) {
    int n = tv->h / (CH * tv->size);
    return n < 1 ? 1 : n;
}

void bjs_textview_draw(BjsTextView* tv) {
    BjsSurface* s = scr();
    if(!s) return;
    bjs_gfx_fill_rect(s, tv->x, tv->y, tv->w, tv->h, BJS_BG_COLOR);
    int vis = bjs_textview_visible_lines(tv);
    for(int i = 0; i < vis && tv->first + i < tv->line_count; i++) {
        int l = tv->first + i;
        draw_span(s, tv->x + 2, tv->y + i * CH * tv->size, tv->text + tv->lines[l], tv->lengths[l], tv->size, COL_TEXT, -1);
    }
    if(tv->line_count > vis) {
        int bar_h = tv->h * vis / tv->line_count;
        if(bar_h < 4) bar_h = 4;
        int max_first = tv->line_count - vis;
        int bar_y = tv->y + (tv->h - bar_h) * tv->first / max_first;
        bjs_gfx_fill_rect(s, tv->x + tv->w - 2, bar_y, 2, bar_h, BJS_PRI_COLOR);
    }
    bjs_present(true);
}

void bjs_ui_view_text(const char* title, const char* text) {
    BjsSurface* s = scr();
    if(!s) {
        serial_line(NULL, text);
        return;
    }
    draw_frame(s, BJS_PRI_COLOR);
    int top = 10;
    if(title && title[0]) {
        draw_centered(s, 10, title, 2, BJS_PRI_COLOR, -1);
        top = 30;
    }
    BjsTextView* tv = bjs_textview_alloc(10, top, s->w - 20, s->h - top - 8, 1);
    if(!tv) return;
    bjs_textview_set_text(tv, text);
    int vis = bjs_textview_visible_lines(tv);
    bjs_clear_keys();
    for(;;) {
        bjs_textview_draw(tv);
        BjsKey k = bjs_wait_key();
        if(k == BjsKeyNone || k == BjsKeyEsc || k == BjsKeySel) break;
        if(k == BjsKeyPrev && tv->first > 0) tv->first--;
        if(k == BjsKeyNext && tv->first + vis < tv->line_count) tv->first++;
    }
    bjs_textview_free(tv);
}

/* ---- status bar ---- */

void bjs_ui_status_bar(void) {
    BjsSurface* s = scr();
    if(!s) return;
    bjs_gfx_fill_rect(s, 0, 0, s->w, 20, BJS_BG_COLOR);
    const char* name = bjs_port_device_name();
    bjs_gfx_text_at(s, 6, 3, name ? name : "Bruce", 2, BJS_PRI_COLOR, -1);
    BjsBattery bat;
    bjs_port_battery(&bat);
    char text[16];
    snprintf(text, sizeof(text), "%d%%", bat.percent < 0 ? 0 : bat.percent);
    int tw = strlen(text) * CW * 2;
    int bx = s->w - tw - 34;
    bjs_gfx_text_at(s, bx + 30, 3, text, 2, BJS_PRI_COLOR, -1);
    bjs_gfx_rect(s, bx, 4, 24, 12, BJS_PRI_COLOR);
    bjs_gfx_fill_rect(s, bx + 24, 7, 2, 6, BJS_PRI_COLOR);
    int fill = bat.percent < 0 ? 0 : (bat.percent > 100 ? 100 : bat.percent);
    bjs_gfx_fill_rect(s, bx + 2, 6, 20 * fill / 100, 8, bat.charging ? COL_SUCCESS : BJS_PRI_COLOR);
    if(bjs_port_wifi_connected()) {
        bjs_gfx_text_at(s, bx - 36, 3, "WiFi", 1, BJS_PRI_COLOR, -1);
    }
    bjs_gfx_hline(s, 4, 21, s->w - 8, BJS_PRI_COLOR);
}

/* ---- yellow zone confirmation ---- */

bool bjs_ui_confirm_transmit(const char* what) {
    if(bjs_rt.tx_confirmed) return true;
    if(bjs_rt.tx_refused) return false;
    if(!scr()) {
        /* Console runs are started by the user typing the command. */
        serial_line("[warning] transmitting: ", what);
        bjs_rt.tx_confirmed = true;
        return true;
    }
    char text[192];
    snprintf(
        text,
        sizeof(text),
        "Script wants to transmit %s. Only on your own devices or with written permission.",
        what);
    int r = bjs_ui_message(text, "Cancel", NULL, "Allow");
    if(r == 2) {
        bjs_rt.tx_confirmed = true;
        return true;
    }
    bjs_rt.tx_refused = true;
    return false;
}

/* ---- Wi-Fi connect ---- */

#define WIFI_MAX 24

bool bjs_ui_wifi_connect(void) {
    if(!scr()) return bjs_port_wifi_connected();
    bjs_ui_notice(BjsNoticeInfo, "Scanning Wi-Fi...", false);
    BjsWifiNetwork* nets = malloc(WIFI_MAX * sizeof(BjsWifiNetwork));
    if(!nets) return false;
    int n = bjs_port_wifi_scan(nets, WIFI_MAX);
    if(n <= 0) {
        free(nets);
        bjs_ui_notice(BjsNoticeError, "No networks found", true);
        return false;
    }
    char labels[WIFI_MAX][48];
    const char* items[WIFI_MAX];
    for(int i = 0; i < n; i++) {
        snprintf(labels[i], sizeof(labels[i]), "%s (%d)", nets[i].ssid[0] ? nets[i].ssid : "<hidden>", nets[i].rssi);
        items[i] = labels[i];
    }
    int choice = bjs_ui_menu("Wi-Fi", items, n, 0);
    if(choice < 0) {
        free(nets);
        return false;
    }
    char ssid[33];
    snprintf(ssid, sizeof(ssid), "%s", nets[choice].ssid);
    bool open = nets[choice].encryption && strcmp(nets[choice].encryption, "OPEN") == 0;
    free(nets);
    bjs_ui_notice(BjsNoticeInfo, "Connecting...", false);
    if(bjs_port_wifi_connect_saved(ssid, 10)) return true;
    char pwd[65] = "";
    if(!open && !bjs_ui_keyboard("Password", pwd, sizeof(pwd), 64, true, 0)) return false;
    bjs_ui_notice(BjsNoticeInfo, "Connecting...", false);
    if(bjs_port_wifi_connect(ssid, pwd, 10)) {
        bjs_ui_notice(BjsNoticeSuccess, "Connected", false);
        return true;
    }
    bjs_ui_notice(BjsNoticeError, "Connection failed", true);
    return false;
}
