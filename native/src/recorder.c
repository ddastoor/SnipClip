#include "recorder.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

const char *sc_record_format_to_string(ScRecordFormat fmt) {
    switch (fmt) {
        case SC_RECORD_WEBM: return "webm";
        case SC_RECORD_GIF: return "gif";
        case SC_RECORD_MP4:
        default: return "mp4";
    }
}

const char *sc_record_format_ext(ScRecordFormat fmt) {
    switch (fmt) {
        case SC_RECORD_WEBM: return ".webm";
        case SC_RECORD_GIF: return ".gif";
        case SC_RECORD_MP4:
        default: return ".mp4";
    }
}

static bool ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

bool sc_record_format_from_string(const char *str, ScRecordFormat *out_fmt) {
    if (!str || !out_fmt) return false;
    if (ci_eq(str, "mp4")) {
        *out_fmt = SC_RECORD_MP4;
        return true;
    }
    if (ci_eq(str, "webm")) {
        *out_fmt = SC_RECORD_WEBM;
        return true;
    }
    if (ci_eq(str, "gif")) {
        *out_fmt = SC_RECORD_GIF;
        return true;
    }
    return false;
}

ScRecorderBackend sc_recorder_select_backend(
    ScDisplayProtocol proto,
    ScHasBinaryFn has_bin_fn,
    void *user_data
) {
    if (!has_bin_fn) return SC_REC_NONE;
    if (proto == SC_PROTO_WAYLAND) {
        if (has_bin_fn("wf-recorder", user_data)) return SC_REC_WF_RECORDER;
        return SC_REC_NONE;
    }
    if (proto == SC_PROTO_X11) {
        if (has_bin_fn("ffmpeg", user_data)) return SC_REC_FFMPEG;
        return SC_REC_NONE;
    }
    return SC_REC_NONE;
}

ScRect sc_recorder_even_rect(ScRect r, int max_w, int max_h) {
    ScRect norm = sc_normalize_rect(
        (double)r.x,
        (double)r.y,
        (double)r.x + r.width,
        (double)r.y + r.height,
        max_w,
        max_h
    );
    if (norm.width >= 2) norm.width &= ~1;
    if (norm.height >= 2) norm.height &= ~1;
    return norm;
}

static bool push_arg(const char **out_argv, size_t max_args, size_t *argc, const char *arg) {
    if (!out_argv || !argc || *argc + 1 >= max_args) return false;
    out_argv[(*argc)++] = arg;
    out_argv[*argc] = NULL;
    return true;
}

size_t sc_recorder_build_argv(
    ScRecorderBackend backend,
    ScRecordFormat fmt,
    const ScRect *region,
    const char *x11_display,
    const char *output_path,
    const char **out_argv,
    size_t max_args,
    char *scratch,
    size_t scratch_sz
) {
    if (!out_argv || max_args < 2 || !output_path || !*output_path || !scratch || scratch_sz < 64) {
        return 0;
    }

    size_t argc = 0;
    out_argv[0] = NULL;
    size_t spos = 0;

    if (backend == SC_REC_WF_RECORDER) {
        if (!push_arg(out_argv, max_args, &argc, "wf-recorder")) return 0;
        if (region && region->width >= 2 && region->height >= 2) {
            char *geom = scratch + spos;
            int n = snprintf(
                geom,
                scratch_sz - spos,
                "%d,%d %dx%d",
                region->x,
                region->y,
                region->width,
                region->height
            );
            if (n < 0 || (size_t)n >= scratch_sz - spos) return 0;
            spos += (size_t)n + 1;
            if (!push_arg(out_argv, max_args, &argc, "-g") ||
                !push_arg(out_argv, max_args, &argc, geom)) {
                return 0;
            }
        }
        if (fmt == SC_RECORD_WEBM) {
            if (!push_arg(out_argv, max_args, &argc, "-c") ||
                !push_arg(out_argv, max_args, &argc, "libvpx")) {
                return 0;
            }
        } else if (fmt == SC_RECORD_GIF) {
            if (!push_arg(out_argv, max_args, &argc, "-c") ||
                !push_arg(out_argv, max_args, &argc, "gif")) {
                return 0;
            }
        }
        if (!push_arg(out_argv, max_args, &argc, "-y") ||
            !push_arg(out_argv, max_args, &argc, "-f") ||
            !push_arg(out_argv, max_args, &argc, output_path)) {
            return 0;
        }
        return argc;
    }

    if (backend == SC_REC_FFMPEG) {
        const char *disp = (x11_display && *x11_display) ? x11_display : ":0";
        if (!push_arg(out_argv, max_args, &argc, "ffmpeg") ||
            !push_arg(out_argv, max_args, &argc, "-y") ||
            !push_arg(out_argv, max_args, &argc, "-f") ||
            !push_arg(out_argv, max_args, &argc, "x11grab") ||
            !push_arg(out_argv, max_args, &argc, "-framerate") ||
            !push_arg(out_argv, max_args, &argc, "30")) {
            return 0;
        }

        if (region && region->width >= 2 && region->height >= 2) {
            char *vsize = scratch + spos;
            int n1 = snprintf(vsize, scratch_sz - spos, "%dx%d", region->width, region->height);
            if (n1 < 0 || (size_t)n1 >= scratch_sz - spos) return 0;
            spos += (size_t)n1 + 1;

            char *input = scratch + spos;
            int n2 = snprintf(input, scratch_sz - spos, "%s+%d,%d", disp, region->x, region->y);
            if (n2 < 0 || (size_t)n2 >= scratch_sz - spos) return 0;
            spos += (size_t)n2 + 1;

            if (!push_arg(out_argv, max_args, &argc, "-video_size") ||
                !push_arg(out_argv, max_args, &argc, vsize) ||
                !push_arg(out_argv, max_args, &argc, "-i") ||
                !push_arg(out_argv, max_args, &argc, input)) {
                return 0;
            }
        } else {
            if (!push_arg(out_argv, max_args, &argc, "-i") ||
                !push_arg(out_argv, max_args, &argc, disp)) {
                return 0;
            }
        }

        if (fmt == SC_RECORD_MP4) {
            if (!push_arg(out_argv, max_args, &argc, "-c:v") ||
                !push_arg(out_argv, max_args, &argc, "libx264") ||
                !push_arg(out_argv, max_args, &argc, "-pix_fmt") ||
                !push_arg(out_argv, max_args, &argc, "yuv420p") ||
                !push_arg(out_argv, max_args, &argc, "-preset") ||
                !push_arg(out_argv, max_args, &argc, "ultrafast")) {
                return 0;
            }
        } else if (fmt == SC_RECORD_WEBM) {
            if (!push_arg(out_argv, max_args, &argc, "-c:v") ||
                !push_arg(out_argv, max_args, &argc, "libvpx-vp9") ||
                !push_arg(out_argv, max_args, &argc, "-pix_fmt") ||
                !push_arg(out_argv, max_args, &argc, "yuv420p") ||
                !push_arg(out_argv, max_args, &argc, "-deadline") ||
                !push_arg(out_argv, max_args, &argc, "realtime")) {
                return 0;
            }
        } else {
            if (!push_arg(out_argv, max_args, &argc, "-vf") ||
                !push_arg(out_argv, max_args, &argc, "fps=12,scale=iw:-1:flags=lanczos")) {
                return 0;
            }
        }

        if (!push_arg(out_argv, max_args, &argc, output_path)) return 0;
        return argc;
    }

    return 0;
}
