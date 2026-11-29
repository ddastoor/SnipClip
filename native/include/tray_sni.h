#ifndef SNIPCLIP_TRAY_SNI_H
#define SNIPCLIP_TRAY_SNI_H

#include <stdbool.h>

typedef struct ScTraySni ScTraySni;

typedef struct {
    void (*on_new_snip)(void *user_data);
    void (*on_open_window)(void *user_data);
    void (*on_quit)(void *user_data);
} ScTrayCallbacks;

ScTraySni *sc_tray_sni_new(const ScTrayCallbacks *cbs, void *user_data);
bool sc_tray_sni_is_registered(const ScTraySni *tray);
void sc_tray_sni_free(ScTraySni *tray);

#endif /* SNIPCLIP_TRAY_SNI_H */
