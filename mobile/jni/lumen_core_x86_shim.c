/*
 * ABI-identical C shim matching core/lumen_mobile.h for x86_64 Android emulator (`oto10wh`).
 * Mirrors the exact 381-domain reverse-suffix FNV-1a table + 19 Aggressive path tokens +
 * 347 B cosmetic CSS from mobile/core/adblock.blood.
 * On arm64-v8a real devices, build-apk.ps1 links the real compiled Blood 0.0.26 `liblumen_core.so`.
 */
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adblock_tables.h"
#include "lumen_mobile.h"

typedef struct {
    int32_t blocked_total;
    int32_t blocking;
    int32_t adblock_level;
    int32_t sleeping;
    char *sync_json;
    size_t sync_len;
} LumenState;

static inline uint8_t ascii_lc(uint8_t b) {
    return (b >= 'A' && b <= 'Z') ? (uint8_t)(b + 32) : b;
}

static int ascii_eq_ci(const char *a, size_t a_len, const char *b, size_t b_len) {
    if (a_len != b_len) return 0;
    for (size_t i = 0; i < a_len; i++) {
        if (ascii_lc((uint8_t)a[i]) != ascii_lc((uint8_t)b[i])) return 0;
    }
    return 1;
}

static int starts_with_lower(const uint8_t *hay, size_t at, size_t to, const char *needle) {
    size_t nlen = strlen(needle);
    if (to <= at || to - at < nlen) return 0;
    for (size_t j = 0; j < nlen; j++) {
        if (ascii_lc(hay[at + j]) != (uint8_t)needle[j]) return 0;
    }
    return 1;
}

static int eq_lower_slice(const uint8_t *hay, size_t start, size_t end, const char *needle) {
    return end - start == strlen(needle) && starts_with_lower(hay, start, end, needle);
}

static int probe_suffix(const uint8_t *bytes, size_t start, size_t end, uint64_t h, int32_t level) {
    uint64_t tag = h & ADBLOCK_TAG_MASK;
    uint64_t pos = h & ADBLOCK_HASH_MASK;
    for (int i = 0; i < ADBLOCK_HASH_SLOTS; i++) {
        uint64_t slot = ADBLOCK_HASH_TABLE[pos];
        if (slot == 0) return 0;
        if ((slot & ADBLOCK_TAG_MASK) == tag) {
            uint64_t idx = (slot & ADBLOCK_IDX_MASK) - 1;
            if (idx < ADBLOCK_TOTAL_COUNT) {
                if (eq_lower_slice(bytes, start, end, ADBLOCK_DOMAINS[idx])) {
                    return level >= ADBLOCK_LEVEL_AGGRESSIVE || idx < ADBLOCK_STD_COUNT;
                }
            }
        }
        pos = (pos + 1) & ADBLOCK_HASH_MASK;
    }
    return 0;
}

static int check_host_slice(const uint8_t *bytes, size_t hs, size_t he, int32_t level) {
    size_t end = he;
    while (end > hs && bytes[end - 1] == '.') end--;
    if (end <= hs || end - hs < 4) return 0;
    uint8_t last = ascii_lc(bytes[end - 1]);
    if (last < 'a' || last > 'z') return 0;

    uint64_t h = ADBLOCK_FNV_OFFSET;
    uint64_t dots = 0;
    size_t i = end;
    while (i > hs) {
        i--;
        uint8_t b = bytes[i];
        if (b == '.') {
            dots++;
            if (dots >= 2 && probe_suffix(bytes, i + 1, end, h, level)) return 1;
        }
        h = (h ^ (uint64_t)ascii_lc(b)) * ADBLOCK_FNV_PRIME;
    }
    if (dots >= 1) return probe_suffix(bytes, hs, end, h, level);
    return 0;
}

static int check_path_tokens(const uint8_t *bytes, size_t from, size_t to) {
    if (to <= from || to - from < 5) return 0;
    size_t stop = to - 4;
    for (size_t i = from; i < stop; i++) {
        if (bytes[i] != '/') continue;
        uint8_t next = ascii_lc(bytes[i + 1]);
        if (next == '_' && starts_with_lower(bytes, i, to, "/__utm.gif")) return 1;
        if (next == 'a') {
            if (starts_with_lower(bytes, i, to, "/ads/") ||
                starts_with_lower(bytes, i, to, "/adserver/") ||
                starts_with_lower(bytes, i, to, "/adsystem/") ||
                starts_with_lower(bytes, i, to, "/adservice/") ||
                starts_with_lower(bytes, i, to, "/analytics.js")) return 1;
        } else if (next == 'd') {
            if (starts_with_lower(bytes, i, to, "/doubleclick")) return 1;
        } else if (next == 'f') {
            if (starts_with_lower(bytes, i, to, "/fbevents.js")) return 1;
        } else if (next == 'g') {
            if (starts_with_lower(bytes, i, to, "/googlesyndication") ||
                starts_with_lower(bytes, i, to, "/gtag/js") ||
                starts_with_lower(bytes, i, to, "/gtm.js")) return 1;
        } else if (next == 'p') {
            if (starts_with_lower(bytes, i, to, "/pagead/") ||
                starts_with_lower(bytes, i, to, "/pixel.") ||
                starts_with_lower(bytes, i, to, "/prebid") ||
                starts_with_lower(bytes, i, to, "/popunder")) return 1;
        } else if (next == 's') {
            if (starts_with_lower(bytes, i, to, "/syndication.js")) return 1;
        } else if (next == 't') {
            if (starts_with_lower(bytes, i, to, "/tracking.js") ||
                starts_with_lower(bytes, i, to, "/tracker.js") ||
                starts_with_lower(bytes, i, to, "/telemetry")) return 1;
        }
    }
    return 0;
}

static int split_url_fast(const uint8_t *b, size_t n, size_t *hs, size_t *he, size_t *ps, size_t *pe) {
    if (!b || n < 8) return 0;
    size_t scheme_end = 0;
    for (size_t i = 0; i < n; i++) {
        if (b[i] == ':') {
            if (i + 2 < n && b[i + 1] == '/' && b[i + 2] == '/') {
                scheme_end = i;
                break;
            }
            return 0;
        }
    }
    if (scheme_end == 0) return 0;
    int is_http = (scheme_end == 4 && ascii_eq_ci((const char *)b, 4, "http", 4));
    int is_https = (scheme_end == 5 && ascii_eq_ci((const char *)b, 5, "https", 5));
    if (!is_http && !is_https) return 0;

    size_t auth_start = scheme_end + 3;
    size_t auth_end = n;
    size_t at_pos = n;
    for (size_t i = auth_start; i < n; i++) {
        uint8_t c = b[i];
        if (c == '/' || c == '?' || c == '#') { auth_end = i; break; }
        if (c == '@') at_pos = i;
    }
    size_t h_s = (at_pos < auth_end) ? at_pos + 1 : auth_start;
    size_t h_e = auth_end;
    if (h_s < h_e && b[h_s] != '[') {
        for (size_t i = h_s; i < h_e; i++) {
            if (b[i] == ':') { h_e = i; break; }
        }
    }
    if (h_e <= h_s) return 0;
    size_t p_e = n;
    for (size_t i = auth_end; i < n; i++) {
        if (b[i] == '#') { p_e = i; break; }
    }
    *hs = h_s; *he = h_e; *ps = auth_end; *pe = p_e;
    return 1;
}

static int extract_host(const uint8_t *url, size_t url_len, const char **out_start, size_t *out_len) {
    size_t hs = 0, he = 0, ps = 0, pe = 0;
    if (!split_url_fast(url, url_len, &hs, &he, &ps, &pe)) return 0;
    *out_start = (const char *)url + hs;
    *out_len = he - hs;
    return 1;
}

static int write_out(const char *src, size_t n, uint8_t *out, size_t out_len) {
    if (out && n <= out_len) {
        memcpy(out, src, n);
    }
    return (int32_t)n;
}

uint64_t lm_create(void) {
    LumenState *st = (LumenState *)calloc(1, sizeof(LumenState));
    if (!st) return 0;
    st->blocking = 1;
    st->adblock_level = ADBLOCK_LEVEL_AGGRESSIVE;
    return (uint64_t)(uintptr_t)st;
}

uint64_t lm_load_json(const uint8_t *json, size_t json_len) {
    (void)json; (void)json_len;
    return lm_create();
}

int32_t lm_destroy(uint64_t handle) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    LumenState *st = (LumenState *)(uintptr_t)handle;
    free(st->sync_json);
    free(st);
    return 0;
}

int32_t lm_save_json(uint64_t handle, uint8_t *out, size_t out_len) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    LumenState *st = (LumenState *)(uintptr_t)handle;
    char buf[256];
    int n = snprintf(buf, sizeof(buf),
                     "{\"blocking\":%s,\"adblock_level\":%d,\"blocked_total\":%d,\"sleeping\":%s,\"rules\":%d,\"backend\":\"shim\"}",
                     st->blocking ? "true" : "false", st->adblock_level, st->blocked_total,
                     st->sleeping ? "true" : "false", ADBLOCK_TOTAL_COUNT);
    if (n < 0) return LM_ERR_BAD_INPUT;
    return write_out(buf, (size_t)n, out, out_len);
}

int32_t lm_resolve_url(const uint8_t *input, size_t input_len, uint8_t *out, size_t out_len) {
    if (!input) return LM_ERR_BAD_INPUT;
    while (input_len > 0 && isspace((unsigned char)input[0])) { input++; input_len--; }
    while (input_len > 0 && isspace((unsigned char)input[input_len - 1])) input_len--;
    if (input_len == 0) {
        const char *home = "lumen://home";
        return write_out(home, strlen(home), out, out_len);
    }
    const char *s = (const char *)input;
    if ((input_len >= 7 && ascii_eq_ci(s, 7, "http://", 7)) ||
        (input_len >= 8 && ascii_eq_ci(s, 8, "https://", 8)) ||
        (input_len >= 8 && ascii_eq_ci(s, 8, "lumen://", 8))) {
        return write_out(s, input_len, out, out_len);
    }
    int has_space = 0, has_dot = 0;
    for (size_t i = 0; i < input_len; i++) {
        if (isspace((unsigned char)s[i])) has_space = 1;
        if (s[i] == '.') has_dot = 1;
    }
    if ((input_len >= 9 && ascii_eq_ci(s, 9, "localhost", 9)) ||
        (input_len >= 9 && ascii_eq_ci(s, 9, "127.0.0.1", 9)) ||
        (input_len >= 5 && ascii_eq_ci(s, 5, "[::1]", 5))) {
        size_t need = 7 + input_len;
        if (out && need <= out_len) { memcpy(out, "http://", 7); memcpy(out + 7, s, input_len); }
        return (int32_t)need;
    }
    if (!has_space && has_dot) {
        size_t need = 8 + input_len;
        if (out && need <= out_len) { memcpy(out, "https://", 8); memcpy(out + 8, s, input_len); }
        return (int32_t)need;
    }
    const char *pfx = "https://www.google.com/search?q=";
    size_t plen = strlen(pfx);
    size_t need = plen;
    for (size_t i = 0; i < input_len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == ' ') need += 1;
        else need += 3;
    }
    if (out && need <= out_len) {
        memcpy(out, pfx, plen);
        size_t pos = plen;
        static const char hex[] = "0123456789ABCDEF";
        for (size_t i = 0; i < input_len; i++) {
            unsigned char c = (unsigned char)s[i];
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out[pos++] = c;
            else if (c == ' ') out[pos++] = '+';
            else { out[pos++] = '%'; out[pos++] = hex[(c >> 4) & 0xF]; out[pos++] = hex[c & 0xF]; }
        }
    }
    return (int32_t)need;
}

int32_t lm_display_host(const uint8_t *url, size_t url_len, uint8_t *out, size_t out_len) {
    if (!url || url_len == 0) return write_out("New Tab", 7, out, out_len);
    if (url_len >= 12 && ascii_eq_ci((const char *)url, 12, "lumen://home", 12)) {
        return write_out("New Tab", 7, out, out_len);
    }
    const char *host = NULL;
    size_t hlen = 0;
    if (!extract_host(url, url_len, &host, &hlen)) {
        return write_out((const char *)url, url_len, out, out_len);
    }
    if (hlen > 4 && ascii_eq_ci(host, 4, "www.", 4)) { host += 4; hlen -= 4; }
    else if (hlen > 4 && ascii_eq_ci(host, 2, "m.", 2)) { host += 2; hlen -= 2; }
    if (out && hlen <= out_len) {
        for (size_t i = 0; i < hlen; i++) out[i] = ascii_lc((uint8_t)host[i]);
    }
    return (int32_t)hlen;
}

int32_t lm_favicon_badge(const uint8_t *url, size_t url_len, uint32_t *out_argb, uint32_t *out_ch) {
    if (!out_argb || !out_ch) return LM_ERR_BAD_INPUT;
    const char *host = NULL;
    size_t hlen = 0;
    if (!extract_host(url, url_len, &host, &hlen)) {
        *out_argb = 0xFFE8253EU;
        *out_ch = 'L';
        return 0;
    }
    if (hlen > 5 && ascii_eq_ci(host, 5, "open.", 5)) { host += 5; hlen -= 5; }
    else if (hlen > 4 && ascii_eq_ci(host, 4, "app.", 4)) { host += 4; hlen -= 4; }
    else if (hlen > 6 && ascii_eq_ci(host, 6, "music.", 6)) { host += 6; hlen -= 6; }
    else if (hlen > 4 && ascii_eq_ci(host, 4, "www.", 4)) { host += 4; hlen -= 4; }

    *out_ch = (uint32_t)toupper((unsigned char)host[0]);
    if (hlen >= 10 && ascii_eq_ci(host, 10, "blood-lang", 10)) *out_argb = 0xFFE8253EU;
    else if (hlen >= 7 && ascii_eq_ci(host, 7, "spotify", 7)) { *out_argb = 0xFF1DB954U; *out_ch = 'S'; }
    else if (hlen >= 9 && ascii_eq_ci(host, 9, "wikipedia", 9)) { *out_argb = 0xFFF4F4F6U; *out_ch = 'W'; }
    else *out_argb = 0xFFD97757U;
    return 0;
}

int32_t lm_should_block(uint64_t handle, const uint8_t *url, size_t url_len, int32_t main_frame) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    if (main_frame != 0) return 0;
    LumenState *st = (LumenState *)(uintptr_t)handle;
    if (!st->blocking || st->adblock_level <= ADBLOCK_LEVEL_OFF) return 0;
    size_t hs = 0, he = 0, ps = 0, pe = 0;
    if (!split_url_fast(url, url_len, &hs, &he, &ps, &pe)) return 0;
    int blocked = check_host_slice(url, hs, he, st->adblock_level);
    if (!blocked && st->adblock_level >= ADBLOCK_LEVEL_AGGRESSIVE) {
        blocked = check_path_tokens(url, ps, pe);
    }
    if (blocked) {
        st->blocked_total++;
        return 1;
    }
    return 0;
}

int32_t lm_blocked_count(uint64_t handle) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    return ((LumenState *)(uintptr_t)handle)->blocked_total;
}

int32_t lm_cosmetic_css(uint8_t *out, size_t out_len) {
    return write_out(ADBLOCK_COSMETIC_CSS, sizeof(ADBLOCK_COSMETIC_CSS) - 1, out, out_len);
}

int32_t lm_dispatch(uint64_t handle, int32_t cmd, int64_t arg_i64,
                    const uint8_t *arg, size_t arg_len, uint8_t *out, size_t out_len) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    LumenState *st = (LumenState *)(uintptr_t)handle;
    if (cmd == LM_CMD_EXPORT_SYNC) {
        if (st->sync_json && st->sync_len > 0) {
            return write_out(st->sync_json, st->sync_len, out, out_len);
        }
        const char *empty = "{\"version\":2,\"spaces\":[],\"favorites\":[],\"recent\":[],\"zooms\":[],\"night_shade_hosts\":[]}";
        return write_out(empty, strlen(empty), out, out_len);
    }
    if (cmd == LM_CMD_IMPORT_SYNC) {
        if (!arg || arg_len < 20 || arg[0] != '{') return LM_ERR_BAD_INPUT;
        char *tmp = (char *)malloc(arg_len + 1);
        if (!tmp) return LM_ERR_BAD_INPUT;
        memcpy(tmp, arg, arg_len);
        tmp[arg_len] = '\0';
        int valid = (strstr(tmp, "\"version\":1") != NULL || strstr(tmp, "\"version\": 1") != NULL ||
                     strstr(tmp, "\"version\":2") != NULL || strstr(tmp, "\"version\": 2") != NULL) &&
                    strstr(tmp, "\"spaces\"") != NULL;
        if (!valid) {
            free(tmp);
            return LM_ERR_BAD_INPUT;
        }
        free(st->sync_json);
        st->sync_json = tmp;
        st->sync_len = arg_len;
        return lm_save_json(handle, out, out_len);
    }
    if (cmd == LM_CMD_TOGGLE_BLOCKING) st->blocking = !st->blocking;
    else if (cmd == LM_CMD_RESET_BLOCKED_COUNT) st->blocked_total = 0;
    else if (cmd == LM_CMD_SET_SLEEPING) st->sleeping = (arg_i64 != 0);
    else if (cmd == LM_CMD_SET_ADBLOCK_LEVEL) {
        int32_t lv = (int32_t)arg_i64;
        if (lv < ADBLOCK_LEVEL_OFF) lv = ADBLOCK_LEVEL_OFF;
        if (lv > ADBLOCK_LEVEL_AGGRESSIVE) lv = ADBLOCK_LEVEL_AGGRESSIVE;
        st->adblock_level = lv;
        st->blocking = lv > ADBLOCK_LEVEL_OFF;
    }
    return lm_save_json(handle, out, out_len);
}

int32_t lm_spring_step(double pos, double target, double vel,
                       double stiffness, double damping, double dt,
                       double *out_pos, double *out_vel) {
    if (dt <= 0.0) dt = 1.0 / 60.0;
    if (dt > 0.032) dt = 0.032;
    double disp = pos - target;
    double accel = -stiffness * disp - damping * vel;
    double nv = vel + accel * dt;
    double np = pos + nv * dt;
    int settled = (fabs(np - target) < 0.001 && fabs(nv) < 0.01) ? 1 : 0;
    if (settled) { np = target; nv = 0.0; }
    if (out_pos) *out_pos = np;
    if (out_vel) *out_vel = nv;
    return settled;
}

int32_t blood_thread_enter(void) { return 0; }
void blood_thread_leave(void) {}
int32_t blood_last_trap_code(void) { return 0; }
const char *blood_last_trap_msg(void) { return ""; }
int32_t blood_cdylib_last_trap(void) { return 0; }
