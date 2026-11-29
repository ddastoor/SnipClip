#include "ocr_redact.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool parse_int_field(const char *s, int *out) {
    if (!s || !*s) return false;
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') return false;
    if (v < -1000000L || v > 1000000L) return false;
    *out = (int)v;
    return true;
}

static void trim_token_punct(const char *src, char *dst, size_t dst_sz) {
    if (!dst || dst_sz == 0) return;
    dst[0] = '\0';
    if (!src) return;

    while (*src && (isspace((unsigned char)*src) ||
                    *src == ',' || *src == ';' || *src == '(' || *src == '[' ||
                    *src == '{' || *src == '<' || *src == '"' || *src == '\'')) {
        src++;
    }

    size_t len = strlen(src);
    while (len > 0) {
        char c = src[len - 1];
        if (isspace((unsigned char)c) || c == ',' || c == ';' || c == ':' ||
            c == '.' || c == '!' || c == '?' || c == ')' || c == ']' ||
            c == '}' || c == '>' || c == '"' || c == '\'') {
            len--;
        } else {
            break;
        }
    }

    if (len >= dst_sz) len = dst_sz - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

size_t sc_ocr_parse_tsv(const char *tsv, ScOcrWord *out_words, size_t max_words) {
    if (!tsv || !out_words || max_words == 0) return 0;

    size_t count = 0;
    const char *p = tsv;
    while (*p != '\0' && count < max_words) {
        const char *eol = strchr(p, '\n');
        size_t line_len = eol ? (size_t)(eol - p) : strlen(p);
        while (line_len > 0 && p[line_len - 1] == '\r') {
            line_len--;
        }

        if (line_len > 0 && line_len < 1024) {
            char line[1024];
            memcpy(line, p, line_len);
            line[line_len] = '\0';

            char *cols[12];
            size_t ncol = 0;
            char *cur = line;
            cols[ncol++] = cur;
            for (char *q = line; *q != '\0' && ncol < 12; ++q) {
                if (*q == '\t') {
                    *q = '\0';
                    cols[ncol++] = q + 1;
                }
            }

            if (ncol == 12 && strcmp(cols[0], "level") != 0) {
                int level = 0, page_num = 0, block_num = 0, par_num = 0;
                int line_num = 0, word_num = 0, left = 0, top = 0;
                int width = 0, height = 0, conf = -1;
                if (parse_int_field(cols[0], &level) && level == 5 &&
                    parse_int_field(cols[1], &page_num) &&
                    parse_int_field(cols[2], &block_num) &&
                    parse_int_field(cols[3], &par_num) &&
                    parse_int_field(cols[4], &line_num) &&
                    parse_int_field(cols[5], &word_num) &&
                    parse_int_field(cols[6], &left) &&
                    parse_int_field(cols[7], &top) &&
                    parse_int_field(cols[8], &width) &&
                    parse_int_field(cols[9], &height) &&
                    parse_int_field(cols[10], &conf) &&
                    conf >= 0 && width > 0 && height > 0) {
                    const char *txt = cols[11];
                    while (*txt && isspace((unsigned char)*txt)) txt++;
                    size_t tlen = strlen(txt);
                    while (tlen > 0 && isspace((unsigned char)txt[tlen - 1])) tlen--;
                    if (tlen > 0) {
                        ScOcrWord *w = &out_words[count++];
                        w->page_num = page_num;
                        w->block_num = block_num;
                        w->par_num = par_num;
                        w->line_num = line_num;
                        w->word_num = word_num;
                        w->conf = conf;
                        w->bounds.x = left;
                        w->bounds.y = top;
                        w->bounds.width = width;
                        w->bounds.height = height;
                        if (tlen >= sizeof(w->text)) tlen = sizeof(w->text) - 1;
                        memcpy(w->text, txt, tlen);
                        w->text[tlen] = '\0';
                    }
                }
            }
        }

        if (!eol) break;
        p = eol + 1;
    }

    return count;
}

static bool same_line(const ScOcrWord *a, const ScOcrWord *b) {
    return a->page_num == b->page_num &&
           a->block_num == b->block_num &&
           a->par_num == b->par_num &&
           a->line_num == b->line_num;
}

size_t sc_ocr_join_text(const ScOcrWord *words, size_t word_count, char *out_buf, size_t buf_size) {
    if (!out_buf || buf_size == 0) return 0;
    out_buf[0] = '\0';
    if (!words || word_count == 0) return 0;

    size_t pos = 0;
    for (size_t i = 0; i < word_count; ++i) {
        if (i > 0) {
            char sep = same_line(&words[i - 1], &words[i]) ? ' ' : '\n';
            if (pos + 1 < buf_size) {
                out_buf[pos++] = sep;
            } else {
                break;
            }
        }
        size_t wlen = strlen(words[i].text);
        if (pos + wlen >= buf_size) {
            size_t avail = (buf_size - 1) > pos ? (buf_size - 1 - pos) : 0;
            if (avail > 0) {
                memcpy(out_buf + pos, words[i].text, avail);
                pos += avail;
            }
            break;
        }
        memcpy(out_buf + pos, words[i].text, wlen);
        pos += wlen;
    }
    out_buf[pos] = '\0';
    return pos;
}

bool sc_ocr_is_email(const char *s) {
    if (!s || !*s) return false;
    char tok[SC_OCR_WORD_MAX];
    trim_token_punct(s, tok, sizeof(tok));
    if (tok[0] == '\0') return false;

    const char *at = strchr(tok, '@');
    if (!at || at == tok || strchr(at + 1, '@') != NULL) return false;

    for (const char *p = tok; p < at; ++p) {
        unsigned char c = (unsigned char)*p;
        if (!(isalnum(c) || c == '.' || c == '_' || c == '%' || c == '+' || c == '-')) {
            return false;
        }
    }

    const char *dom = at + 1;
    const char *dot = strrchr(dom, '.');
    if (!dot || dot == dom || dot[1] == '\0') return false;

    size_t tld_len = strlen(dot + 1);
    if (tld_len < 2 || tld_len > 12) return false;
    for (size_t i = 0; i < tld_len; ++i) {
        if (!isalpha((unsigned char)dot[1 + i])) return false;
    }
    for (const char *p = dom; p < dot; ++p) {
        unsigned char c = (unsigned char)*p;
        if (!(isalnum(c) || c == '.' || c == '-')) return false;
    }
    return true;
}

bool sc_ocr_is_phone(const char *s) {
    if (!s || !*s) return false;
    char tok[SC_OCR_WORD_MAX];
    trim_token_punct(s, tok, sizeof(tok));
    if (tok[0] == '\0') return false;

    int digits = 0;
    bool has_sep_or_plus = false;
    for (size_t i = 0; tok[i] != '\0'; ++i) {
        unsigned char c = (unsigned char)tok[i];
        if (isdigit(c)) {
            digits++;
        } else if (c == '+' && i == 0) {
            has_sep_or_plus = true;
        } else if (c == '-' || c == '.' || c == '(' || c == ')' || c == ' ') {
            has_sep_or_plus = true;
        } else {
            return false;
        }
    }
    if (digits < 7 || digits > 15) return false;
    if (!has_sep_or_plus && digits < 10) return false;
    /* Exclude plain IPv4-looking strings with 3 dots */
    int dots = 0;
    for (size_t i = 0; tok[i] != '\0'; ++i) {
        if (tok[i] == '.') dots++;
    }
    if (dots == 3 && sc_ocr_is_ipv4(tok)) return false;
    return true;
}

bool sc_ocr_is_ipv4(const char *s) {
    if (!s || !*s) return false;
    char tok[SC_OCR_WORD_MAX];
    trim_token_punct(s, tok, sizeof(tok));
    if (tok[0] == '\0') return false;

    int octets = 0;
    const char *p = tok;
    while (*p != '\0') {
        if (!isdigit((unsigned char)*p)) return false;
        int val = 0;
        int dcount = 0;
        while (isdigit((unsigned char)*p)) {
            val = val * 10 + (*p - '0');
            dcount++;
            if (dcount > 3 || val > 255) return false;
            p++;
        }
        octets++;
        if (*p == '.') {
            p++;
            if (*p == '\0' || octets >= 4) return false;
        } else if (*p != '\0') {
            return false;
        }
    }
    return octets == 4;
}

static bool has_prefix(const char *s, const char *prefix) {
    size_t plen = strlen(prefix);
    return strncmp(s, prefix, plen) == 0;
}

static bool is_jwt_like(const char *s) {
    if (!has_prefix(s, "eyJ")) return false;
    int dots = 0;
    size_t len = strlen(s);
    if (len < 20) return false;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '.') {
            dots++;
        } else if (!(isalnum(c) || c == '-' || c == '_')) {
            return false;
        }
    }
    return dots == 2;
}

bool sc_ocr_is_api_token(const char *s) {
    if (!s || !*s) return false;
    char tok[SC_OCR_WORD_MAX];
    trim_token_punct(s, tok, sizeof(tok));
    const char *eq = strchr(tok, '=');
    const char *candidate = eq && eq[1] != '\0' ? eq + 1 : tok;
    size_t len = strlen(candidate);
    if (len < 12) return false;

    if (is_jwt_like(candidate)) return true;

    const char *prefixes[] = {
        "sk-", "pk_", "sk_live_", "sk_test_", "rk_live_",
        "ghp_", "gho_", "ghu_", "ghs_", "github_pat_",
        "AKIA", "ASIA", "xoxb-", "xoxp-", "xoxa-", "AIza",
        "Bearer_", "glpat-"
    };
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        if (has_prefix(candidate, prefixes[i]) && len >= strlen(prefixes[i]) + 8) {
            return true;
        }
    }

    if (len >= 20) {
        int letters = 0, digits = 0;
        for (size_t i = 0; i < len; ++i) {
            unsigned char c = (unsigned char)candidate[i];
            if (isalpha(c)) letters++;
            else if (isdigit(c)) digits++;
            else if (!(c == '_' || c == '-' || c == '.')) return false;
        }
        if (letters >= 4 && digits >= 4) return true;
    }
    return false;
}

static ScRect union_rect(ScRect a, ScRect b) {
    int x1 = a.x < b.x ? a.x : b.x;
    int y1 = a.y < b.y ? a.y : b.y;
    int ax2 = a.x + a.width;
    int bx2 = b.x + b.width;
    int ay2 = a.y + a.height;
    int by2 = b.y + b.height;
    int x2 = ax2 > bx2 ? ax2 : bx2;
    int y2 = ay2 > by2 ? ay2 : by2;
    ScRect r = { x1, y1, x2 - x1, y2 - y1 };
    return r;
}

static ScRect clamp_bounds(ScRect r, int image_w, int image_h) {
    return sc_normalize_rect(
        (double)r.x,
        (double)r.y,
        (double)r.x + r.width,
        (double)r.y + r.height,
        image_w,
        image_h
    );
}

static bool ci_equals(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

size_t sc_ocr_find_sensitive_matches(
    const ScOcrWord *words,
    size_t word_count,
    int image_w,
    int image_h,
    ScOcrSensitiveMatch *out_matches,
    size_t max_matches
) {
    if (!words || word_count == 0 || !out_matches || max_matches == 0) return 0;

    size_t found = 0;
    for (size_t i = 0; i < word_count && found < max_matches; ++i) {
        char clean[SC_OCR_WORD_MAX];
        trim_token_punct(words[i].text, clean, sizeof(clean));

        /* Check "Bearer <token>" adjacency on the same line */
        if (ci_equals(clean, "bearer") && i + 1 < word_count && same_line(&words[i], &words[i + 1])) {
            char next_clean[SC_OCR_WORD_MAX];
            trim_token_punct(words[i + 1].text, next_clean, sizeof(next_clean));
            if (strlen(next_clean) >= 8) {
                ScRect u = clamp_bounds(union_rect(words[i].bounds, words[i + 1].bounds), image_w, image_h);
                if (u.width > 0 && u.height > 0) {
                    ScOcrSensitiveMatch *m = &out_matches[found++];
                    m->kind = SC_SENSITIVE_TOKEN;
                    m->bounds = u;
                    snprintf(m->token, sizeof(m->token), "%s", next_clean);
                    i++; /* skip consumed token word */
                    continue;
                }
            }
        }

        /* Check 2- or 3-word phone numbers on the same line, e.g. "(415)" "555-0199" or "+1" "415" "555-0199" */
        bool matched_multi_phone = false;
        if (i + 1 < word_count && same_line(&words[i], &words[i + 1])) {
            char combo[SC_OCR_WORD_MAX];
            if (i + 2 < word_count && same_line(&words[i], &words[i + 2])) {
                int n = snprintf(combo, sizeof(combo), "%s %s %s", words[i].text, words[i + 1].text, words[i + 2].text);
                if (n > 0 && (size_t)n < sizeof(combo) && sc_ocr_is_phone(combo) &&
                    !sc_ocr_is_phone(words[i].text)) {
                    ScRect u = union_rect(words[i].bounds, words[i + 1].bounds);
                    u = clamp_bounds(union_rect(u, words[i + 2].bounds), image_w, image_h);
                    if (u.width > 0 && u.height > 0) {
                        ScOcrSensitiveMatch *m = &out_matches[found++];
                        m->kind = SC_SENSITIVE_PHONE;
                        m->bounds = u;
                        snprintf(m->token, sizeof(m->token), "%s", combo);
                        i += 2;
                        matched_multi_phone = true;
                    }
                }
            }
            if (!matched_multi_phone) {
                int n = snprintf(combo, sizeof(combo), "%s %s", words[i].text, words[i + 1].text);
                if (n > 0 && (size_t)n < sizeof(combo) && sc_ocr_is_phone(combo) &&
                    !sc_ocr_is_phone(words[i].text)) {
                    ScRect u = clamp_bounds(union_rect(words[i].bounds, words[i + 1].bounds), image_w, image_h);
                    if (u.width > 0 && u.height > 0) {
                        ScOcrSensitiveMatch *m = &out_matches[found++];
                        m->kind = SC_SENSITIVE_PHONE;
                        m->bounds = u;
                        snprintf(m->token, sizeof(m->token), "%s", combo);
                        i += 1;
                        matched_multi_phone = true;
                    }
                }
            }
        }
        if (matched_multi_phone) continue;

        ScOcrSensitiveKind kind;
        bool matched = false;
        if (sc_ocr_is_email(words[i].text)) {
            kind = SC_SENSITIVE_EMAIL;
            matched = true;
        } else if (sc_ocr_is_ipv4(words[i].text)) {
            kind = SC_SENSITIVE_IPV4;
            matched = true;
        } else if (sc_ocr_is_api_token(words[i].text)) {
            kind = SC_SENSITIVE_TOKEN;
            matched = true;
        } else if (sc_ocr_is_phone(words[i].text)) {
            kind = SC_SENSITIVE_PHONE;
            matched = true;
        }

        if (matched) {
            ScRect r = clamp_bounds(words[i].bounds, image_w, image_h);
            if (r.width > 0 && r.height > 0) {
                ScOcrSensitiveMatch *m = &out_matches[found++];
                m->kind = kind;
                m->bounds = r;
                snprintf(m->token, sizeof(m->token), "%s", clean[0] ? clean : words[i].text);
            }
        }
    }
    return found;
}

static bool ci_has_prefix(const char *s, const char *prefix) {
    while (*prefix) {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
        s++;
        prefix++;
    }
    return true;
}

bool sc_qr_parse_raw_output(const char *raw_stdout, char *out_payload, size_t out_size, bool *out_is_url) {
    if (out_is_url) *out_is_url = false;
    if (!out_payload || out_size == 0) return false;
    out_payload[0] = '\0';
    if (!raw_stdout || !*raw_stdout) return false;

    size_t pos = 0;
    const char *p = raw_stdout;
    while (*p != '\0') {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        while (len > 0 && isspace((unsigned char)p[len - 1])) len--;
        const char *start = p;
        while (len > 0 && isspace((unsigned char)*start)) {
            start++;
            len--;
        }
        if (len > 0) {
            if (pos > 0 && pos + 1 < out_size) {
                out_payload[pos++] = '\n';
            }
            size_t avail = (out_size - 1) > pos ? (out_size - 1 - pos) : 0;
            size_t cp = len < avail ? len : avail;
            memcpy(out_payload + pos, start, cp);
            pos += cp;
        }
        if (!eol) break;
        p = eol + 1;
    }
    out_payload[pos] = '\0';
    if (pos == 0) return false;

    if (out_is_url) {
        *out_is_url = ci_has_prefix(out_payload, "http://") || ci_has_prefix(out_payload, "https://");
    }
    return true;
}
