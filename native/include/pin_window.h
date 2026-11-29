#ifndef SNIPCLIP_PIN_WINDOW_H
#define SNIPCLIP_PIN_WINDOW_H

#include <gtk/gtk.h>

#include "display_detect.h"

typedef struct ScPinWindow ScPinWindow;
typedef void (*ScPinClosedFn)(ScPinWindow *pin, void *user_data);

ScPinWindow *sc_pin_window_new(
    GdkPixbuf *pixbuf,
    const ScDisplaySession *session,
    ScPinClosedFn on_closed,
    void *user_data
);
void sc_pin_window_destroy(ScPinWindow *pin);

#endif /* SNIPCLIP_PIN_WINDOW_H */
