#ifndef LUMEN_MOBILE_H
#define LUMEN_MOBILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Return codes for buffer-writing functions (lm_save_json, lm_resolve_url,
 * lm_display_host, lm_dispatch):
 *   >= 0 : total UTF-8 byte length required (snprintf semantics, no NUL added).
 *          If rc <= (int32_t)out_len, all rc bytes were written to out.
 *          If rc >  (int32_t)out_len, nothing was truncated; resize to rc and retry.
 *   <  0 : error code below.
 */
#define LM_ERR_INVALID_HANDLE  (-1)
#define LM_ERR_BAD_INPUT       (-2)
#define LM_ERR_STATE_BUSY      (-3)

/*
 * Action / command IDs for lm_dispatch(handle, cmd, arg_i64, arg, arg_len, out, out_len).
 * Unless noted otherwise, lm_dispatch returns the updated Session JSON in `out`.
 */
#define LM_CMD_GET_STATE                 0  /* returns Session JSON */
#define LM_CMD_SELECT_TAB                1  /* arg_i64 = tab index in current space */
#define LM_CMD_CLOSE_TAB                 2  /* arg_i64 = tab index in current space */
#define LM_CMD_SWITCH_SPACE              3  /* arg_i64 = space index */
#define LM_CMD_OPEN_FAVORITE             4  /* arg_i64 = favorite index */
#define LM_CMD_TOGGLE_PIN                5  /* arg_i64 = tab index */
#define LM_CMD_TOGGLE_FOLD               6  /* toggles pinned strip fold in current space */
#define LM_CMD_ADD_SPACE                 7  /* optional arg = custom name */
#define LM_CMD_TOGGLE_FAVORITE           8  /* toggles active tab page (or arg = "url\ntitle") */
#define LM_CMD_TOGGLE_BLOCKING           9  /* toggles global ad/tracker blocker */
#define LM_CMD_OPEN_TAB                 10  /* arg = URL or search query */
#define LM_CMD_NAVIGATE_ACTIVE          11  /* arg = URL or search query */
#define LM_CMD_CYCLE_NEXT               13  /* cycles active tab forward (pill swipe) */
#define LM_CMD_CYCLE_PREV               14  /* cycles active tab backward (pill swipe) */
#define LM_CMD_OPEN_HISTORY             17  /* arg_i64 = recent history index */
#define LM_CMD_CLEAR_HISTORY            18  /* clears recent history */
#define LM_CMD_RENAME_SPACE             19  /* arg = new space name (1..80 bytes) */
#define LM_CMD_REMOVE_FAVORITE          20  /* arg_i64 = favorite index */
#define LM_CMD_CLOSE_ACTIVE_TAB         21  /* closes currently selected tab */

#define LM_CMD_TOGGLE_BOOKMARK          30  /* toggles active tab page (or arg = "url\ntitle") */
#define LM_CMD_REMOVE_BOOKMARK          31  /* arg_i64 = bookmark index */
#define LM_CMD_ADD_DOWNLOAD             32  /* arg = "url\nfilename" (or just url) */
#define LM_CMD_SET_DOWNLOAD_STATUS      33  /* arg_i64 = download id, arg = status string */
#define LM_CMD_CLEAR_DOWNLOADS          34  /* clears download list */

#define LM_CMD_SET_SCROLL               40  /* arg_i64 = scrollY (active tab) */
#define LM_CMD_SET_ZOOM                 41  /* arg_i64 = zoom_pct clamped 50..200 */
#define LM_CMD_STEP_ZOOM                42  /* arg_i64 = direction (+1 or -1) */
#define LM_CMD_TOGGLE_DESKTOP_SITE      43  /* toggles desktop_site on active tab */
#define LM_CMD_TOGGLE_NIGHT_SHADE       44  /* toggles night_shade on active tab */
#define LM_CMD_TOGGLE_NIGHT_SHADE_GLOBAL 45 /* toggles global night_shade */

#define LM_CMD_HIBERNATE_INACTIVE       50  /* hibernates all non-active tabs across spaces */
#define LM_CMD_WAKE_TAB                 51  /* arg_i64 = tab id */
#define LM_CMD_PAGE_CHANGED             52  /* arg_i64 = owner tab id, arg = "url\ntitle" or JSON Page */
#define LM_CMD_RESET_BLOCKED_COUNT      53  /* resets blocked_total to 0 */

#define LM_CMD_POOL_SET_HIDDEN          60  /* arg_i64 = now_ms (>= 0 hides, < 0 restores) */
#define LM_CMD_POOL_CHECK_EXPIRED       61  /* arg_i64 = now_ms; out = {"expired":bool,"owner":u64,"hibernated_count":u64} */

#define LM_CMD_OMNIBOX                  70  /* arg = query; out = JSON array of suggestions */
#define LM_CMD_RENAME_TAB_TITLE         71  /* arg_i64 = owner tab id, arg = title */
#define LM_CMD_SET_SPACE_ACCENT         72  /* arg_i64 = ARGB color (u32) */
#define LM_CMD_DELETE_SPACE             73  /* arg_i64 = space index (keeps >= 1 space) */
#define LM_CMD_OPEN_BOOKMARK            74  /* arg_i64 = bookmark index */
#define LM_CMD_NEW_EMPTY_TAB            75  /* opens a fresh Start/New Tab page */
#define LM_CMD_SET_SLEEPING             76  /* arg_i64 = 1 sleeping, 0 awake */
#define LM_CMD_SET_ADBLOCK_LEVEL        77  /* arg_i64 = 0 off, 1 standard, 2 aggressive */

#define LM_CMD_EXPORT_SYNC              80  /* out = Desktop-compatible SyncBundle JSON v1 */
#define LM_CMD_IMPORT_SYNC              81  /* arg = SyncBundle JSON v1; out = Session JSON (LM_ERR_BAD_INPUT on bad JSON) */

/*
 * Lifecycle & persistence.
 * Handle is an opaque thread-safe shared box ID (0 = failure).
 */
uint64_t lm_create(void);
uint64_t lm_load_json(const uint8_t *json, size_t json_len);
int32_t  lm_destroy(uint64_t handle);
int32_t  lm_save_json(uint64_t handle, uint8_t *out, size_t out_len);

/*
 * Stateless URL & badge helpers.
 */
int32_t  lm_resolve_url(const uint8_t *input, size_t input_len,
                        uint8_t *out, size_t out_len);
int32_t  lm_display_host(const uint8_t *url, size_t url_len,
                         uint8_t *out, size_t out_len);
/* Writes ARGB color into *out_argb and ASCII uppercase initial byte into *out_ch. Returns 0 on success. */
int32_t  lm_favicon_badge(const uint8_t *url, size_t url_len,
                          uint32_t *out_argb, uint32_t *out_ch);

/*
 * Ad & tracker blocker (zero heap allocation on hot host match).
 * Returns 1 if blocked (and increments blocked_total when main_frame == 0), 0 if allowed.
 */
int32_t  lm_should_block(uint64_t handle, const uint8_t *url, size_t url_len,
                         int32_t main_frame);
int32_t  lm_blocked_count(uint64_t handle);
int32_t  lm_cosmetic_css(uint8_t *out, size_t out_len);

/*
 * Command dispatcher (tabs, spaces, bookmarks, history, downloads, zoom,
 * night shade, desktop site, blocking, hibernation, pool expiry, omnibox).
 */
int32_t  lm_dispatch(uint64_t handle, int32_t cmd, int64_t arg_i64,
                     const uint8_t *arg, size_t arg_len,
                     uint8_t *out, size_t out_len);

/*
 * Zero-allocation damped harmonic spring step for floating bar & sheet physics.
 * Returns 1 if settled, 0 if still moving.
 */
int32_t  lm_spring_step(double pos, double target, double vel,
                        double stiffness, double damping, double dt,
                        double *out_pos, double *out_vel);

/*
 * Blood embedding runtime helpers (exported by Blood cdylib):
 * Call blood_thread_enter()/leave() on foreign threads if needed;
 * check blood_last_trap_code() immediately after a sentinel 0 return.
 */
int32_t     blood_thread_enter(void);
void        blood_thread_leave(void);
int32_t     blood_last_trap_code(void);
const char *blood_last_trap_msg(void);
int32_t     blood_cdylib_last_trap(void);

#ifdef __cplusplus
}
#endif

#endif /* LUMEN_MOBILE_H */
