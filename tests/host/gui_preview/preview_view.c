// Host side of the view API: enough to build list modules and draw them.
#include "preview_view.h"

#include <stdlib.h>
#include <string.h>

struct View {
    ViewDrawCallback draw_callback;
    ViewInputCallback input_callback;
    void* context;
    void* model;
    bool native;
};

View* view_alloc(void) {
    return calloc(1, sizeof(View));
}

void view_free(View* view) {
    free(view->model);
    free(view);
}

void view_set_draw_callback(View* view, ViewDrawCallback callback) {
    view->draw_callback = callback;
}

void view_set_input_callback(View* view, ViewInputCallback callback) {
    view->input_callback = callback;
}

void view_set_enter_callback(View* view, ViewCallback callback) {
    (void)view;
    (void)callback;
}

void view_set_exit_callback(View* view, ViewCallback callback) {
    (void)view;
    (void)callback;
}

void view_set_context(View* view, void* context) {
    view->context = context;
}

void view_set_orientation(View* view, ViewOrientation orientation) {
    (void)view;
    (void)orientation;
}

void view_set_native(View* view, bool native) {
    view->native = native;
}

void view_allocate_model(View* view, ViewModelType type, size_t size) {
    (void)type;
    view->model = calloc(1, size);
}

void* view_get_model(View* view) {
    return view->model;
}

void view_commit_model(View* view, bool update) {
    (void)view;
    (void)update;
}

void preview_view_draw(Canvas* canvas, View* view) {
    preview_begin(canvas, view->native);
    view->draw_callback(canvas, view->model);
    canvas_commit(canvas);
}

void preview_view_key(View* view, InputKey key) {
    InputEvent event = {.key = key, .type = InputTypePress};
    view->input_callback(&event, view->context);
    event.type = InputTypeShort;
    view->input_callback(&event, view->context);
    event.type = InputTypeRelease;
    view->input_callback(&event, view->context);
}

void view_set_input_mode(View* view, ViewInputMode input_mode) {
    (void)view;
    (void)input_mode;
}
