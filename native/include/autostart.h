#ifndef SNIPCLIP_AUTOSTART_H
#define SNIPCLIP_AUTOSTART_H

#include <stdbool.h>
#include <stddef.h>

bool sc_autostart_resolve_path_custom(
    const char *xdg_config_home,
    const char *home,
    char *out,
    size_t out_size
);
bool sc_autostart_default_path(char *out, size_t out_size);
bool sc_autostart_is_enabled(const char *desktop_file_path);
bool sc_autostart_set_enabled(const char *desktop_file_path, bool enabled);

#endif /* SNIPCLIP_AUTOSTART_H */
