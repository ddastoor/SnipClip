#ifndef SNIPCLIP_OCR_REDACT_H
#define SNIPCLIP_OCR_REDACT_H

#include <stdbool.h>
#include <stddef.h>

#include "geometry.h"

#define SC_OCR_WORD_MAX 128

typedef struct {
    int page_num;
    int block_num;
    int par_num;
    int line_num;
    int word_num;
    int conf;
    ScRect bounds;
    char text[SC_OCR_WORD_MAX];
} ScOcrWord;

typedef enum {
    SC_SENSITIVE_EMAIL = 0,
    SC_SENSITIVE_PHONE = 1,
    SC_SENSITIVE_IPV4 = 2,
    SC_SENSITIVE_TOKEN = 3
} ScOcrSensitiveKind;

typedef struct {
    ScOcrSensitiveKind kind;
    ScRect bounds;
    char token[SC_OCR_WORD_MAX];
} ScOcrSensitiveMatch;

size_t sc_ocr_parse_tsv(const char *tsv, ScOcrWord *out_words, size_t max_words);
size_t sc_ocr_join_text(const ScOcrWord *words, size_t word_count, char *out_buf, size_t buf_size);
size_t sc_ocr_find_sensitive_matches(
    const ScOcrWord *words,
    size_t word_count,
    int image_w,
    int image_h,
    ScOcrSensitiveMatch *out_matches,
    size_t max_matches
);
bool sc_ocr_is_email(const char *s);
bool sc_ocr_is_phone(const char *s);
bool sc_ocr_is_ipv4(const char *s);
bool sc_ocr_is_api_token(const char *s);
bool sc_qr_parse_raw_output(const char *raw_stdout, char *out_payload, size_t out_size, bool *out_is_url);

#endif /* SNIPCLIP_OCR_REDACT_H */
