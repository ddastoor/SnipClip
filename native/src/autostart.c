#define _XOPEN_SOURCE 700

#include "autostart.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

bool sc_autostart_resolve_path_custom(
    const char *xdg_config_home,
    const char *home,
    char *out,
    size_t out_size
) {
    if (!out || out_size == 0) return false;
    out[0] = '\0';

    int n = -1;
    if (xdg_config_home && xdg_config_home[0] == '/') {
        n = snprintf(out, out_size, "%s/autostart/snipclip.desktop", xdg_config_home);
    } else if (home && home[0] == '/') {
        n = snprintf(out, out_size, "%s/.config/autostart/snipclip.desktop", home);
    }
    if (n < 0 || (size_t)n >= out_size) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool sc_autostart_default_path(char *out, size_t out_size) {
    return sc_autostart_resolve_path_custom(getenv("XDG_CONFIG_HOME"), getenv("HOME"), out, out_size);
}

bool sc_autostart_is_enabled(const char *desktop_file_path) {
    if (!desktop_file_path || !*desktop_file_path) return false;
    struct stat st;
    if (stat(desktop_file_path, &st) != 0 || !S_ISREG(st.st_mode)) {
        return false;
    }
    FILE *fp = fopen(desktop_file_path, "r");
    if (!fp) return false;

    char line[512];
    bool enabled = true;
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (strstr(line, "Hidden=true") != NULL ||
            strstr(line, "X-GNOME-Autostart-enabled=false") != NULL) {
            enabled = false;
            break;
        }
    }
    fclose(fp);
    return enabled;
}

static bool ensure_parent_dirs(const char *file_path) {
    char buf[4096];
    int n = snprintf(buf, sizeof(buf), "%s", file_path);
    if (n < 0 || (size_t)n >= sizeof(buf)) return false;

    char *last_slash = strrchr(buf, '/');
    if (!last_slash || last_slash == buf) return true;
    *last_slash = '\0';

    for (char *p = buf + 1; ; ++p) {
        bool at_end = (*p == '\0');
        if (*p == '/' || at_end) {
            char saved = *p;
            *p = '\0';
            if (mkdir(buf, 0700) != 0 && errno != EEXIST) {
                return false;
            }
            struct stat st;
            if (stat(buf, &st) != 0 || !S_ISDIR(st.st_mode)) {
                return false;
            }
            *p = saved;
            if (at_end) break;
        }
    }
    return true;
}

bool sc_autostart_set_enabled(const char *desktop_file_path, bool enabled) {
    if (!desktop_file_path || !*desktop_file_path) return false;

    if (!enabled) {
        if (unlink(desktop_file_path) == 0 || errno == ENOENT) {
            return true;
        }
        return false;
    }

    if (!ensure_parent_dirs(desktop_file_path)) return false;

    char tmp_path[4200];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", desktop_file_path, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof(tmp_path)) return false;

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;

    FILE *fp = fdopen(fd, "w");
    if (!fp) {
        close(fd);
        unlink(tmp_path);
        return false;
    }

    int written = fprintf(
        fp,
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Version=1.0\n"
        "Name=SnipClip\n"
        "GenericName=Screenshot & Screen Recording Tool\n"
        "Comment=Run SnipClip in background mode for global screenshot shortcuts\n"
        "Exec=snipclip --background\n"
        "Icon=snipclip\n"
        "Terminal=false\n"
        "Categories=Utility;Graphics;\n"
        "X-GNOME-Autostart-enabled=true\n"
    );

    bool ok = written > 0;
    if (fflush(fp) != 0) ok = false;
    if (ok && fsync(fileno(fp)) != 0) ok = false;
    if (fclose(fp) != 0) ok = false;

    if (!ok || rename(tmp_path, desktop_file_path) != 0) {
        unlink(tmp_path);
        return false;
    }
    return true;
}
