/*
 * ABI-identical C shim matching core/lumen_mobile.h for x86_64 Android emulator (`oto10wh`).
 * On arm64-v8a real devices, build-apk.ps1 links the real compiled Blood 0.0.26 `liblumen_core.so`.
 */
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumen_mobile.h"

typedef struct {
    int32_t blocked_total;
    int32_t blocking;
    int32_t sleeping;
} LumenState;

static const char *const kBlockedSuffixes[] = {
    "doubleclick.net", "googlesyndication.com", "googleadservices.com",
    "google-analytics.com", "googletagmanager.com", "googletagservices.com",
    "adservice.google.com", "pagead2.googlesyndication.com", "ads.google.com",
    "adsystem.com", "adnxs.com", "adsrvr.org", "adroll.com", "criteo.com",
    "criteo.net", "outbrain.com", "taboola.com", "scorecardresearch.com",
    "quantserve.com", "hotjar.com", "mixpanel.com", "amplitude.com",
    "segment.io", "segment.com", "heapanalytics.com", "fullstory.com",
    "clarity.ms", "connect.facebook.net", "pixel.facebook.com",
    "analytics.tiktok.com", "ads-twitter.com", "bat.bing.com",
    "moatads.com", "pubmatic.com", "rubiconproject.com", "openx.net",
    "casalemedia.com", "smartadserver.com", "branch.io", "appsflyer.com",
    "adjust.com", "chartbeat.com", "bugsnag.com", "sentry.io"
};
static const size_t kNumBlocked = sizeof(kBlockedSuffixes) / sizeof(kBlockedSuffixes[0]);

static int ascii_eq_ci(const char *a, size_t a_len, const char *b, size_t b_len) {
    if (a_len != b_len) return 0;
    for (size_t i = 0; i < a_len; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    }
    return 1;
}

static int extract_host(const uint8_t *url, size_t url_len, const char **out_start, size_t *out_len) {
    if (!url || url_len == 0) return 0;
    const char *s = (const char *)url;
    size_t i = 0;
    /* Skip scheme:// */
    for (size_t k = 0; k + 2 < url_len; k++) {
        if (s[k] == ':' && s[k + 1] == '/' && s[k + 2] == '/') {
            i = k + 3;
            break;
        }
    }
    /* Skip optional userinfo@ */
    size_t start = i;
    size_t end = url_len;
    for (size_t k = i; k < url_len; k++) {
        char c = s[k];
        if (c == '/' || c == '?' || c == '#') {
            end = k;
            break;
        }
        if (c == '@') {
            start = k + 1;
        }
    }
    /* Strip :port (handle [ipv6]) */
    if (start < end && s[start] == '[') {
        for (size_t k = start; k < end; k++) {
            if (s[k] == ']') {
                end = k + 1;
                break;
            }
        }
    } else {
        for (size_t k = start; k < end; k++) {
            if (s[k] == ':') {
                end = k;
                break;
            }
        }
    }
    if (end <= start) return 0;
    *out_start = s + start;
    *out_len = end - start;
    return 1;
}

static int write_out(const char *src, size_t n, uint8_t *out, size_t out_len) {
    if (out && n <= out_len) {
        memcpy(out, src, n);
    }
    return (int32_t)n;
}

static int is_host_blocked(const char *host, size_t hlen) {
    for (size_t i = 0; i < kNumBlocked; i++) {
        const char *suf = kBlockedSuffixes[i];
        size_t slen = strlen(suf);
        if (hlen == slen && ascii_eq_ci(host, hlen, suf, slen)) return 1;
        if (hlen > slen && host[hlen - slen - 1] == '.' &&
            ascii_eq_ci(host + (hlen - slen), slen, suf, slen)) {
            return 1;
        }
    }
    return 0;
}

uint64_t lm_create(void) {
    LumenState *st = (LumenState *)calloc(1, sizeof(LumenState));
    if (!st) return 0;
    st->blocking = 1;
    return (uint64_t)(uintptr_t)st;
}

uint64_t lm_load_json(const uint8_t *json, size_t json_len) {
    (void)json; (void)json_len;
    return lm_create();
}

int32_t lm_destroy(uint64_t handle) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    free((void *)(uintptr_t)handle);
    return 0;
}

int32_t lm_save_json(uint64_t handle, uint8_t *out, size_t out_len) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    LumenState *st = (LumenState *)(uintptr_t)handle;
    char buf[256];
    int n = snprintf(buf, sizeof(buf),
                     "{\"blocking\":%s,\"blocked_total\":%d,\"sleeping\":%s,\"backend\":\"shim\"}",
                     st->blocking ? "true" : "false", st->blocked_total,
                     st->sleeping ? "true" : "false");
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
        const char *pfx = "http://";
        size_t need = 7 + input_len;
        if (out && need <= out_len) { memcpy(out, pfx, 7); memcpy(out + 7, s, input_len); }
        return (int32_t)need;
    }
    if (!has_space && has_dot) {
        const char *pfx = "https://";
        size_t need = 8 + input_len;
        if (out && need <= out_len) { memcpy(out, pfx, 8); memcpy(out + 8, s, input_len); }
        return (int32_t)need;
    }
    /* Google search URL */
    const char *pfx = "https://www.google.com/search?q=";
    size_t plen = strlen(pfx);
    size_t need = plen;
    for (size_t i = 0; i < input_len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') need += 1;
        else if (c == ' ') need += 1;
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
    if (hlen > 4 && ascii_eq_ci(host, 4, "www.", 4)) {
        host += 4; hlen -= 4;
    } else if (hlen > 4 && ascii_eq_ci(host, 2, "m.", 2)) {
        host += 2; hlen -= 2;
    }
    if (out && hlen <= out_len) {
        for (size_t i = 0; i < hlen; i++) out[i] = (uint8_t)tolower((unsigned char)host[i]);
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
    if (!st->blocking) return 0;
    const char *host = NULL;
    size_t hlen = 0;
    if (!extract_host(url, url_len, &host, &hlen)) return 0;
    if (is_host_blocked(host, hlen)) {
        st->blocked_total++;
        return 1;
    }
    return 0;
}

int32_t lm_blocked_count(uint64_t handle) {
    if (!handle) return LM_ERR_INVALID_HANDLE;
    return ((LumenState *)(uintptr_t)handle)->blocked_total;
}

int32_t lm_dispatch(uint64_t handle, int32_t cmd, int64_t arg_i64,
                    const uint8_t *arg, size_t arg_len, uint8_t *out, size_t out_len) {
    (void)arg; (void)arg_len;
    if (!handle) return LM_ERR_INVALID_HANDLE;
    LumenState *st = (LumenState *)(uintptr_t)handle;
    if (cmd == LM_CMD_TOGGLE_BLOCKING) st->blocking = !st->blocking;
    else if (cmd == LM_CMD_RESET_BLOCKED_COUNT) st->blocked_total = 0;
    else if (cmd == LM_CMD_SET_SLEEPING) st->sleeping = (arg_i64 != 0);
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
