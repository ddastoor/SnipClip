#ifndef SNIPCLIP_RECORDER_H
#define SNIPCLIP_RECORDER_H

#include <stdbool.h>
#include <stddef.h>

#include "display_detect.h"
#include "geometry.h"

typedef enum {
    SC_RECORD_MP4 = 0,
    SC_RECORD_WEBM = 1,
    SC_RECORD_GIF = 2
} ScRecordFormat;

typedef enum {
    SC_REC_NONE = 0,
    SC_REC_WF_RECORDER = 1,
    SC_REC_FFMPEG = 2
} ScRecorderBackend;

const char *sc_record_format_to_string(ScRecordFormat fmt);
const char *sc_record_format_ext(ScRecordFormat fmt);
bool sc_record_format_from_string(const char *str, ScRecordFormat *out_fmt);
ScRecorderBackend sc_recorder_select_backend(
    ScDisplayProtocol proto,
    ScHasBinaryFn has_bin_fn,
    void *user_data
);
ScRect sc_recorder_even_rect(ScRect r, int max_w, int max_h);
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
);

#endif /* SNIPCLIP_RECORDER_H */
