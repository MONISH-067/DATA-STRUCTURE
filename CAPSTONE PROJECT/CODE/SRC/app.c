/*
 * DDD — Pure C11 Native Desktop Application (Zero Python / Zero Browser Dependencies)
 * Single standalone Win32 executable compiled with MinGW-w64 GCC (-mwindows -static).
 */
#ifndef _WIN32
#error "app.c requires Win32."
#endif

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <process.h>

#include "detect.h"
#include "report.h"
#include "walk.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#define WM_APP_PHASE    (WM_APP + 1)
#define WM_APP_PROGRESS (WM_APP + 2)
#define WM_APP_COMPLETE (WM_APP + 3)
#define WM_APP_STOPPED  (WM_APP + 4)
#define WM_APP_ERROR    (WM_APP + 5)

#define IDC_EDIT_PATH    101
#define IDC_COMBO_TRAV   102
#define IDC_COMBO_ALGO   103
#define IDC_EDIT_MINSIZE 104
#define IDC_EDIT_EXT     105
#define IDC_EDIT_SEARCH  106
#define TIMER_SCAN_ID    1

typedef enum {
    BTN_NONE = 0,
    BTN_BROWSE,
    BTN_SCAN,
    BTN_THEME,
    BTN_STAGE_ALL,
    BTN_UNSTAGE_ALL,
    BTN_OPEN,
    BTN_REVEAL,
    BTN_DELETE,
    BTN_DELETE_ALL,
    BTN_EXPORT
} BtnId;

typedef struct UiBtn {
    BtnId id;
    RECT rc;
    const wchar_t *label;
    int enabled;
    int primary;
    int danger;
    int visible;
} UiBtn;

typedef struct FlatRow {
    int is_group;
    size_t g_idx;
    size_t p_idx;
} FlatRow;

typedef struct Theme {
    COLORREF bg;
    COLORREF surface;
    COLORREF surface2;
    COLORREF surface3;
    COLORREF border;
    COLORREF text;
    COLORREF text_sec;
    COLORREF text_muted;
    COLORREF accent;
    COLORREF accent_fg;
    COLORREF red;
    COLORREF blue;
    COLORREF green;
    COLORREF gold;
    COLORREF purple;
    COLORREF staged_bg;
} Theme;

static const Theme THEME_DARK = {
    RGB(13, 13, 13),    /* bg */
    RGB(22, 22, 22),    /* surface */
    RGB(31, 31, 31),    /* surface2 */
    RGB(44, 44, 48),    /* surface3 */
    RGB(46, 46, 50),    /* border */
    RGB(245, 245, 243), /* text */
    RGB(168, 168, 174), /* text_sec */
    RGB(110, 110, 118), /* text_muted */
    RGB(235, 235, 235), /* accent */
    RGB(15, 15, 15),    /* accent_fg */
    RGB(239, 68, 68),   /* red */
    RGB(59, 130, 246),  /* blue */
    RGB(34, 197, 94),   /* green */
    RGB(212, 160, 23),  /* gold */
    RGB(139, 92, 246),  /* purple */
    RGB(62, 26, 28)     /* staged_bg */
};

static const Theme THEME_LIGHT = {
    RGB(240, 240, 237), /* bg */
    RGB(232, 232, 229), /* surface */
    RGB(221, 221, 217), /* surface2 */
    RGB(205, 205, 200), /* surface3 */
    RGB(195, 195, 190), /* border */
    RGB(17, 17, 16),    /* text */
    RGB(75, 75, 72),    /* text_sec */
    RGB(125, 125, 120), /* text_muted */
    RGB(26, 26, 26),    /* accent */
    RGB(250, 250, 250), /* accent_fg */
    RGB(192, 57, 43),   /* red */
    RGB(37, 99, 235),   /* blue */
    RGB(22, 163, 74),   /* green */
    RGB(161, 98, 7),    /* gold */
    RGB(124, 58, 237),  /* purple */
    RGB(248, 218, 218)  /* staged_bg */
};

typedef struct PhaseUi {
    int status; /* 0=idle, 1=running, 2=done */
    size_t current;
    size_t total;
    size_t done_count;
} PhaseUi;

/* ────────────────────── Application State ─────────────────────────── */

static HWND g_hwnd = NULL;
static HWND g_ed_path = NULL;
static HWND g_cb_trav = NULL;
static HWND g_cb_algo = NULL;
static HWND g_ed_minsz = NULL;
static HWND g_ed_ext = NULL;
static HWND g_ed_search = NULL;

static HFONT g_f_ui = NULL;
static HFONT g_f_bold = NULL;
static HFONT g_f_big = NULL;
static HFONT g_f_small = NULL;
static HFONT g_f_mono = NULL;
static HBRUSH g_br_edit = NULL;

static int g_dark_mode = 1;
static int g_dpi = 96;
static int g_ignore_path_change = 0;
static char g_last_folder[4096] = {0};

static CRITICAL_SECTION g_lock;
static volatile uint64_t g_scan_seq = 0;
static volatile int *g_active_stop = NULL;

static int g_scanning = 0;
static ULONGLONG g_scan_start_ms = 0;
static double g_elapsed_sec = 0.0;
static wchar_t g_status_msg[512] = L"Ready — select a directory and press Scan";

static PhaseUi g_phases[4];
static size_t g_kpi_files = 0;
static size_t g_kpi_dupes = 0;
static size_t g_kpi_groups = 0;
static uint64_t g_kpi_wasted = 0;

static int g_has_bloom = 0;
static size_t g_bloom_bits = 0, g_bloom_k = 0, g_bloom_items = 0;
static double g_bloom_fill = 0.0, g_bloom_fp = 0.0;

static ScanResult *g_res = NULL;
static uint8_t *g_group_open = NULL;
static uint8_t **g_staged = NULL;
static size_t g_staged_total = 0;

static FlatRow *g_rows = NULL;
static size_t g_row_cnt = 0;
static size_t g_row_cap = 0;
static int g_sel_row = -1;
static int g_hover_row = -1;
static int g_scroll_y = 0;

static UiBtn g_btns[12];
static int g_btn_cnt = 0;
static BtnId g_hover_btn = BTN_NONE;
static RECT g_rc_tree = {0};
static int g_row_h = 30;

/* ────────────────────── Utility Helpers ───────────────────────────── */

static int S(int px) { return MulDiv(px, g_dpi, 96); }
static const Theme *T(void) { return g_dark_mode ? &THEME_DARK : &THEME_LIGHT; }

static wchar_t *to_wide(const char *s) {
    if (!s) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

static char *to_utf8(const wchar_t *w) {
    if (!w) return NULL;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return NULL;
    char *s = (char *)malloc((size_t)n);
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

static char *get_ctrl_utf8(HWND h) {
    int len = GetWindowTextLengthW(h);
    wchar_t *wb = (wchar_t *)malloc((size_t)(len + 2) * sizeof(wchar_t));
    if (!wb) return NULL;
    GetWindowTextW(h, wb, len + 1);
    char *u = to_utf8(wb);
    free(wb);
    return u;
}

static void format_commas_w(uint64_t v, wchar_t *out, size_t cnt) {
    char raw[48];
    ddd_format_commas(v, raw, sizeof(raw));
    MultiByteToWideChar(CP_UTF8, 0, raw, -1, out, (int)cnt);
}

static void format_size_w(uint64_t bytes, wchar_t *out, size_t cnt) {
    char raw[32];
    ddd_format_size(bytes, raw, sizeof(raw));
    MultiByteToWideChar(CP_UTF8, 0, raw, -1, out, (int)cnt);
}

static int str_contains_ci(const char *hay, const char *needle) {
    if (!needle || !*needle) return 1;
    if (!hay) return 0;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

/* ────────────────────── Tree / Result Management ──────────────────── */

static void free_result_ui_state(void) {
    if (g_res) {
        for (size_t i = 0; i < g_res->group_count; i++) {
            if (g_staged) free(g_staged[i]);
        }
        scan_result_destroy(g_res);
        g_res = NULL;
    }
    free(g_staged);     g_staged = NULL;
    free(g_group_open); g_group_open = NULL;
    free(g_rows);       g_rows = NULL;
    g_row_cnt = 0;
    g_row_cap = 0;
    g_staged_total = 0;
    g_sel_row = -1;
    g_hover_row = -1;
    g_scroll_y = 0;
}

static void rebuild_flat_rows(void) {
    g_row_cnt = 0;
    g_sel_row = -1;
    if (!g_res || g_res->group_count == 0) return;

    char *q_raw = get_ctrl_utf8(g_ed_search);
    char *q = q_raw ? q_raw : "";
    while (*q && isspace((unsigned char)*q)) q++;
    size_t qlen = strlen(q);
    while (qlen > 0 && isspace((unsigned char)q[qlen - 1])) q[--qlen] = '\0';

    for (size_t gi = 0; gi < g_res->group_count; gi++) {
        const DuplicateGroup *g = g_res->groups[gi];
        if (!g || g->count == 0) continue;
        if (*q) {
            int hit = str_contains_ci(g->hash_digest, q);
            for (size_t pi = 0; !hit && pi < g->count; pi++) {
                if (str_contains_ci(g->paths[pi], q)) hit = 1;
            }
            if (!hit) continue;
        }
        if (g_row_cnt == g_row_cap) {
            g_row_cap = g_row_cap ? g_row_cap * 2 : 128;
            g_rows = (FlatRow *)realloc(g_rows, g_row_cap * sizeof(FlatRow));
        }
        g_rows[g_row_cnt++] = (FlatRow){ 1, gi, 0 };

        if (g_group_open && g_group_open[gi]) {
            for (size_t pi = 0; pi < g->count; pi++) {
                if (g_row_cnt == g_row_cap) {
                    g_row_cap = g_row_cap ? g_row_cap * 2 : 128;
                    g_rows = (FlatRow *)realloc(g_rows, g_row_cap * sizeof(FlatRow));
                }
                g_rows[g_row_cnt++] = (FlatRow){ 0, gi, pi };
            }
        }
    }
    free(q_raw);

    int tree_h = g_rc_tree.bottom - g_rc_tree.top;
    int max_scroll = (int)(g_row_cnt * (size_t)g_row_h) - tree_h;
    if (max_scroll < 0) max_scroll = 0;
    if (g_scroll_y > max_scroll) g_scroll_y = max_scroll;
}

static void recount_staged(void) {
    size_t tot = 0;
    if (g_res && g_staged) {
        for (size_t gi = 0; gi < g_res->group_count; gi++) {
            for (size_t pi = 1; pi < g_res->groups[gi]->count; pi++) {
                if (g_staged[gi] && g_staged[gi][pi]) tot++;
            }
        }
    }
    g_staged_total = tot;
}

static const char *get_selected_file_path(void) {
    if (!g_res || g_sel_row < 0 || (size_t)g_sel_row >= g_row_cnt) return NULL;
    FlatRow fr = g_rows[g_sel_row];
    if (fr.is_group) return NULL;
    return g_res->groups[fr.g_idx]->paths[fr.p_idx];
}

/* ────────────────────── Background Scan Worker ────────────────────── */

typedef struct WorkerArgs {
    uint64_t seq;
    volatile int *stop_flag;
    char *root;
    int use_bfs;
    HashAlgorithm algo;
    uint64_t min_size;
    char *exts;
} WorkerArgs;

typedef struct ProgMsg {
    uint64_t seq;
    int phase;
    int status; /* 1=running, 2=done */
    size_t current;
    size_t total;
    size_t files_scanned;
    size_t duplicates;
    size_t groups;
    uint64_t wasted_bytes;
    size_t bloom_bits;
    size_t bloom_k;
    size_t bloom_items;
    double bloom_fill;
    double bloom_fp;
} ProgMsg;

typedef struct DoneMsg {
    uint64_t seq;
    ScanResult *res;
    char err[256];
} DoneMsg;

static void cb_on_phase(int phase, const char *status, size_t count, void *ud) {
    WorkerArgs *wa = (WorkerArgs *)ud;
    if (wa->seq != g_scan_seq) return;
    ProgMsg *m = (ProgMsg *)calloc(1, sizeof(ProgMsg));
    if (!m) return;
    m->seq = wa->seq;
    m->phase = phase;
    m->status = (status && strcmp(status, "done") == 0) ? 2 : 1;
    m->current = count;
    PostMessageW(g_hwnd, WM_APP_PHASE, 0, (LPARAM)m);
}

static void cb_on_progress(const DetectorProgress *p, void *ud) {
    WorkerArgs *wa = (WorkerArgs *)ud;
    if (wa->seq != g_scan_seq) return;
    ProgMsg *m = (ProgMsg *)calloc(1, sizeof(ProgMsg));
    if (!m) return;
    m->seq = wa->seq;
    m->phase = p->phase;
    m->status = (p->status && strcmp(p->status, "done") == 0) ? 2 : 1;
    m->current = p->phase_current;
    m->total = p->phase_total;
    m->files_scanned = p->files_scanned;
    m->duplicates = p->duplicates;
    m->groups = p->groups;
    m->wasted_bytes = p->wasted_bytes;
    m->bloom_bits = p->bloom_bits;
    m->bloom_k = p->bloom_k;
    m->bloom_items = p->bloom_items;
    m->bloom_fill = p->bloom_fill;
    m->bloom_fp = p->bloom_fp;
    PostMessageW(g_hwnd, WM_APP_PROGRESS, 0, (LPARAM)m);
}

static unsigned __stdcall scan_thread_fn(void *arg) {
    WorkerArgs *wa = (WorkerArgs *)arg;

    DetectorOptions opts;
    detector_options_init(&opts);
    opts.config.min_size = wa->min_size;
    opts.use_bfs = wa->use_bfs;
    opts.algorithm = wa->algo;
    opts.stop_flag = wa->stop_flag;
    opts.on_phase = cb_on_phase;
    opts.phase_user_data = wa;
    opts.on_progress = cb_on_progress;
    opts.progress_user_data = wa;
    scan_config_set_extensions_csv(&opts.config, wa->exts, NULL);

    char err_buf[256] = {0};
    ScanResult *res = detector_scan(wa->root, &opts, err_buf, sizeof(err_buf));
    scan_config_free_extensions(&opts.config);

    EnterCriticalSection(&g_lock);
    int is_stale = (wa->seq != g_scan_seq);
    if (g_active_stop == wa->stop_flag) g_active_stop = NULL;
    LeaveCriticalSection(&g_lock);

    if (is_stale) {
        scan_result_destroy(res);
    } else if (!res) {
        DoneMsg *dm = (DoneMsg *)calloc(1, sizeof(DoneMsg));
        if (dm) {
            dm->seq = wa->seq;
            snprintf(dm->err, sizeof(dm->err), "%s", err_buf);
            UINT msg = (strcmp(err_buf, "Scan stopped") == 0) ? WM_APP_STOPPED : WM_APP_ERROR;
            PostMessageW(g_hwnd, msg, 0, (LPARAM)dm);
        }
    } else {
        DoneMsg *dm = (DoneMsg *)calloc(1, sizeof(DoneMsg));
        if (dm) {
            dm->seq = wa->seq;
            dm->res = res;
            PostMessageW(g_hwnd, WM_APP_COMPLETE, 0, (LPARAM)dm);
        } else {
            scan_result_destroy(res);
        }
    }

    free((void *)wa->stop_flag);
    free(wa->root);
    free(wa->exts);
    free(wa);
    return 0;
}

/* ────────────────────── Actions (Stop / Reset / Start / File) ─────── */

static void stop_active_scan(int reset_ui) {
    EnterCriticalSection(&g_lock);
    g_scan_seq++;
    if (g_active_stop) *g_active_stop = 1;
    LeaveCriticalSection(&g_lock);

    g_scanning = 0;
    KillTimer(g_hwnd, TIMER_SCAN_ID);

    if (reset_ui) {
        free_result_ui_state();
        memset(g_phases, 0, sizeof(g_phases));
        g_kpi_files = 0;
        g_kpi_dupes = 0;
        g_kpi_groups = 0;
        g_kpi_wasted = 0;
        g_elapsed_sec = 0.0;
        g_has_bloom = 0;
        g_bloom_bits = g_bloom_k = g_bloom_items = 0;
        g_bloom_fill = g_bloom_fp = 0.0;
        wcscpy(g_status_msg, L"Ready — select a directory and press Scan");
    } else {
        wcscpy(g_status_msg, L"Scan stopped by user.");
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void start_new_scan(void) {
    char *path = get_ctrl_utf8(g_ed_path);
    if (!path) return;
    char *p = path;
    while (*p && isspace((unsigned char)*p)) p++;
    size_t plen = strlen(p);
    while (plen > 0 && isspace((unsigned char)p[plen - 1])) p[--plen] = '\0';

    if (!*p) {
        free(path);
        MessageBoxW(g_hwnd, L"Please enter or browse a folder to scan.", L"DDD", MB_ICONWARNING);
        return;
    }

    char *min_str = get_ctrl_utf8(g_ed_minsz);
    uint64_t min_sz = (min_str && isdigit((unsigned char)min_str[0])) ? _strtoui64(min_str, NULL, 10) : 1ULL;
    free(min_str);

    char *exts = get_ctrl_utf8(g_ed_ext);
    int trav_idx = (int)SendMessageW(g_cb_trav, CB_GETCURSEL, 0, 0);
    int algo_idx = (int)SendMessageW(g_cb_algo, CB_GETCURSEL, 0, 0);

    stop_active_scan(1);
    snprintf(g_last_folder, sizeof(g_last_folder), "%s", p);

    g_scanning = 1;
    g_scan_start_ms = GetTickCount64();
    g_phases[0].status = 1;
    SetTimer(g_hwnd, TIMER_SCAN_ID, 100, NULL);

    wchar_t *wp = to_wide(p);
    _snwprintf(g_status_msg, 512, L"Scanning... %ls", wp ? wp : L"");
    free(wp);

    volatile int *stop_ptr = (volatile int *)calloc(1, sizeof(int));
    WorkerArgs *wa = (WorkerArgs *)calloc(1, sizeof(WorkerArgs));

    EnterCriticalSection(&g_lock);
    g_scan_seq++;
    wa->seq = g_scan_seq;
    g_active_stop = stop_ptr;
    LeaveCriticalSection(&g_lock);

    wa->stop_flag = stop_ptr;
    wa->root = strdup(p);
    wa->use_bfs = (trav_idx == 1) ? 1 : 0;
    wa->algo = (algo_idx == 1) ? HASH_ALGO_MD5 : ((algo_idx == 2) ? HASH_ALGO_SHA1 : HASH_ALGO_SHA256);
    wa->min_size = min_sz;
    wa->exts = exts;
    free(path);

    uintptr_t th = _beginthreadex(NULL, 0, scan_thread_fn, wa, 0, NULL);
    if (th) CloseHandle((HANDLE)th);
    else {
        EnterCriticalSection(&g_lock);
        if (g_active_stop == stop_ptr) g_active_stop = NULL;
        LeaveCriticalSection(&g_lock);
        free((void *)stop_ptr);
        free(wa->root);
        free(wa->exts);
        free(wa);
        stop_active_scan(0);
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void browse_folder_dialog(void) {
    IFileOpenDialog *pfd = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&pfd);
    if (SUCCEEDED(hr) && pfd) {
        DWORD opts = 0;
        IFileOpenDialog_GetOptions(pfd, &opts);
        IFileOpenDialog_SetOptions(pfd, opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        IFileOpenDialog_SetTitle(pfd, L"Select Folder to Scan");
        if (SUCCEEDED(IFileOpenDialog_Show(pfd, g_hwnd))) {
            IShellItem *psi = NULL;
            if (SUCCEEDED(IFileOpenDialog_GetResult(pfd, &psi)) && psi) {
                PWSTR psz = NULL;
                if (SUCCEEDED(IShellItem_GetDisplayName(psi, SIGDN_FILESYSPATH, &psz)) && psz) {
                    char *u = to_utf8(psz);
                    if (u && strcmp(u, g_last_folder) != 0) {
                        snprintf(g_last_folder, sizeof(g_last_folder), "%s", u);
                        stop_active_scan(1);
                    }
                    free(u);
                    g_ignore_path_change = 1;
                    SetWindowTextW(g_ed_path, psz);
                    g_ignore_path_change = 0;
                    wcscpy(g_status_msg, L"Folder selected — press Scan to begin");
                    CoTaskMemFree(psz);
                }
                IShellItem_Release(psi);
            }
        }
        IFileOpenDialog_Release(pfd);
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void export_report_dialog(void) {
    if (!g_res || g_res->group_count == 0) return;

    wchar_t file_buf[MAX_PATH] = L"duplicate_report.json";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Export Duplicate Report";
    ofn.lpstrFilter = L"JSON Report (*.json)\0*.json\0CSV Spreadsheet (*.csv)\0*.csv\0Text Report (*.txt)\0*.txt\0";
    ofn.nFilterIndex = 1;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameW(&ofn)) return;

    const char *fmt = "json";
    if (ofn.nFilterIndex == 2) fmt = "csv";
    else if (ofn.nFilterIndex == 3) fmt = "text";

    /* Ensure matching extension if user omitted it */
    size_t fl = wcslen(file_buf);
    if (!wcschr(file_buf, L'.') && fl + 6 < MAX_PATH) {
        if (strcmp(fmt, "csv") == 0) wcscat(file_buf, L".csv");
        else if (strcmp(fmt, "text") == 0) wcscat(file_buf, L".txt");
        else wcscat(file_buf, L".json");
    }

    char *upath = to_utf8(file_buf);
    char err_buf[256] = {0};
    if (upath && report_save(g_res, upath, fmt, 0, err_buf, sizeof(err_buf)) == 0) {
        _snwprintf(g_status_msg, 512, L"Report exported: %ls", file_buf);
    } else {
        wchar_t *werr = to_wide(err_buf[0] ? err_buf : "Export failed");
        MessageBoxW(g_hwnd, werr ? werr : L"Export failed", L"DDD Export Error", MB_ICONERROR);
        free(werr);
    }
    free(upath);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static int delete_utf8_file(const char *path) {
    wchar_t *wp = to_wide(path);
    if (!wp) return -1;
    DWORD attr = GetFileAttributesW(wp);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        free(wp);
        return -1;
    }
    BOOL ok = DeleteFileW(wp);
    free(wp);
    return ok ? 0 : -1;
}

static void prune_deleted_groups(void) {
    if (!g_res) return;
    size_t write_g = 0;
    size_t new_dupes = 0;
    uint64_t new_wasted = 0;

    for (size_t gi = 0; gi < g_res->group_count; gi++) {
        DuplicateGroup *g = g_res->groups[gi];
        size_t wp = 0;
        for (size_t pi = 0; pi < g->count; pi++) {
            wchar_t *wfp = to_wide(g->paths[pi]);
            DWORD attr = wfp ? GetFileAttributesW(wfp) : INVALID_FILE_ATTRIBUTES;
            free(wfp);
            if (attr != INVALID_FILE_ATTRIBUTES) {
                g->paths[wp] = g->paths[pi];
                if (g_staged && g_staged[gi]) g_staged[gi][wp] = g_staged[gi][pi];
                wp++;
            } else {
                free(g->paths[pi]);
            }
        }
        g->count = wp;
        if (wp >= 2) {
            g->wasted_bytes = (uint64_t)(wp - 1) * g->file_size;
            g_res->groups[write_g] = g;
            if (g_group_open) g_group_open[write_g] = g_group_open[gi];
            if (g_staged) g_staged[write_g] = g_staged[gi];
            new_dupes += wp - 1;
            new_wasted += g->wasted_bytes;
            write_g++;
        } else {
            for (size_t pi = 0; pi < wp; pi++) free(g->paths[pi]);
            free(g->paths);
            free(g);
            if (g_staged) free(g_staged[gi]);
        }
    }
    g_res->group_count = write_g;
    g_res->total_duplicates = new_dupes;
    g_res->total_wasted_bytes = new_wasted;
    g_kpi_dupes = new_dupes;
    g_kpi_groups = write_g;
    g_kpi_wasted = new_wasted;
    recount_staged();
    rebuild_flat_rows();
}

static void action_delete_selected_or_staged(void) {
    if (!g_res) return;
    if (g_staged_total > 0) {
        wchar_t msg[128];
        _snwprintf(msg, 128, L"Permanently delete %zu staged duplicate file(s)?", g_staged_total);
        if (MessageBoxW(g_hwnd, msg, L"Confirm Delete", MB_YESNO | MB_ICONWARNING) != IDYES) return;
        size_t deleted = 0;
        for (size_t gi = 0; gi < g_res->group_count; gi++) {
            for (size_t pi = 1; pi < g_res->groups[gi]->count; pi++) {
                if (g_staged[gi] && g_staged[gi][pi]) {
                    if (delete_utf8_file(g_res->groups[gi]->paths[pi]) == 0) deleted++;
                    g_staged[gi][pi] = 0;
                }
            }
        }
        prune_deleted_groups();
        _snwprintf(g_status_msg, 512, L"Deleted %zu staged duplicate file(s).", deleted);
    } else {
        const char *sel = get_selected_file_path();
        if (!sel) return;
        wchar_t *ws = to_wide(sel);
        wchar_t msg[512];
        _snwprintf(msg, 512, L"Permanently delete selected file?\n\n%ls", ws ? ws : L"");
        free(ws);
        if (MessageBoxW(g_hwnd, msg, L"Confirm Delete", MB_YESNO | MB_ICONWARNING) != IDYES) return;
        if (delete_utf8_file(sel) == 0) {
            prune_deleted_groups();
            wcscpy(g_status_msg, L"Deleted selected file.");
        }
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void action_delete_all_duplicates(void) {
    if (!g_res || g_kpi_dupes == 0) return;
    wchar_t wsz[32], msg[256];
    format_size_w(g_kpi_wasted, wsz, 32);
    _snwprintf(msg, 256,
               L"Permanently delete all %zu redundant duplicate copies (%ls)?\n\n"
               L"Safety Guarantee: 1 original copy per group will be kept.",
               g_kpi_dupes, wsz);
    if (MessageBoxW(g_hwnd, msg, L"Delete All Duplicates?", MB_YESNO | MB_ICONWARNING) != IDYES) return;

    size_t deleted = 0;
    for (size_t gi = 0; gi < g_res->group_count; gi++) {
        for (size_t pi = 1; pi < g_res->groups[gi]->count; pi++) {
            if (delete_utf8_file(g_res->groups[gi]->paths[pi]) == 0) deleted++;
        }
    }
    prune_deleted_groups();
    _snwprintf(g_status_msg, 512, L"Clean complete — %zu duplicate file(s) removed.", deleted);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* ────────────────────── Drawing & Layout ──────────────────────────── */

static void draw_round_box(HDC dc, RECT rc, int r, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, r, r);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void fill_solid(HDC dc, RECT rc, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

static void layout_ui(int W, int H) {
    int sb_w = S(268);
    int tb_h = S(52);
    int opt_h = S(36);
    int stat_h = S(78);
    int act_h = S(44);
    int bar_h = S(28);
    int pad = S(16);

    /* Top toolbar native inputs */
    int x = sb_w + pad;
    int browse_w = S(82);
    int scan_w = S(90);
    int path_w = W - x - browse_w - scan_w - S(24);
    if (path_w < S(120)) path_w = S(120);

    MoveWindow(g_ed_path, x, S(13), path_w, S(26), TRUE);

    g_btn_cnt = 0;
    int bx = x + path_w + S(8);
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_BROWSE, { bx, S(12), bx + browse_w, S(40) }, L"Browse", 1, 0, 0, 1 };
    bx += browse_w + S(8);
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_SCAN, { bx, S(12), bx + scan_w, S(40) }, g_scanning ? L"Stop" : L"Scan", 1, !g_scanning, g_scanning, 1 };

    /* Options row native controls */
    int oy = tb_h + S(7);
    MoveWindow(g_cb_trav, sb_w + S(78), oy, S(70), S(120), TRUE);
    MoveWindow(g_cb_algo, sb_w + S(202), oy, S(86), S(120), TRUE);
    MoveWindow(g_ed_minsz, sb_w + S(362), oy + S(1), S(68), S(22), TRUE);
    MoveWindow(g_ed_ext, sb_w + S(476), oy + S(1), S(120), S(22), TRUE);

    /* Results header search box + stage buttons */
    int res_y = tb_h + opt_h + stat_h + S(12);
    int search_w = S(175);
    MoveWindow(g_ed_search, W - pad - search_w, res_y + S(4), search_w, S(24), TRUE);

    int has_dupes = (g_res && g_kpi_dupes > 0);
    int st_x = W - pad - search_w - S(190);
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_STAGE_ALL, { st_x, res_y + S(3), st_x + S(86), res_y + S(29) }, L"Stage All", has_dupes, 0, 0, has_dupes };
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_UNSTAGE_ALL, { st_x + S(94), res_y + S(3), st_x + S(182), res_y + S(29) }, L"Unstage", g_staged_total > 0, 0, 0, g_staged_total > 0 };

    /* Tree area */
    int tree_top = res_y + S(36);
    int act_top = H - bar_h - act_h;
    g_rc_tree = (RECT){ sb_w + pad, tree_top, W - pad, act_top - S(8) };

    /* Theme toggle at sidebar footer */
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_THEME, { S(16), H - bar_h - S(42), S(104), H - bar_h - S(14) }, g_dark_mode ? L"DARK" : L"LIGHT", 1, 0, 0, 1 };

    /* Bottom Action Bar */
    int has_sel = (get_selected_file_path() != NULL);
    int can_del = (g_staged_total > 0 || has_sel);
    int ay1 = act_top + S(7), ay2 = act_top + S(37);
    int ax = sb_w + pad;
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_OPEN, { ax, ay1, ax + S(74), ay2 }, L"Open", has_sel, 0, 0, 1 }; ax += S(82);
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_REVEAL, { ax, ay1, ax + S(80), ay2 }, L"Reveal", has_sel, 0, 0, 1 }; ax += S(88);

    wchar_t del_lbl[48];
    if (g_staged_total > 0) _snwprintf(del_lbl, 48, L"Delete Staged (%zu)", g_staged_total);
    else wcscpy(del_lbl, L"Delete Copy");
    int del_w = g_staged_total > 0 ? S(132) : S(98);
    /* Keep static buffer via g_del_label */
    static wchar_t s_del_lbl[48];
    wcscpy(s_del_lbl, del_lbl);
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_DELETE, { ax, ay1, ax + del_w, ay2 }, s_del_lbl, can_del, 0, 1, 1 };

    int rx = W - pad;
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_EXPORT, { rx - S(112), ay1, rx, ay2 }, L"Export Report", (g_res && g_res->group_count > 0), 1, 0, 1 };
    rx -= S(120);
    g_btns[g_btn_cnt++] = (UiBtn){ BTN_DELETE_ALL, { rx - S(124), ay1, rx, ay2 }, L"Delete All Dupes", has_dupes, 0, 1, 1 };
}

static void paint_sidebar(HDC dc, int H) {
    const Theme *th = T();
    int sb_w = S(268);
    RECT r_sb = { 0, 0, sb_w, H - S(28) };
    fill_solid(dc, r_sb, th->surface);

    /* Right border line */
    RECT r_div = { sb_w - 1, 0, sb_w, H - S(28) };
    fill_solid(dc, r_div, th->border);

    /* Layered brand icon mark */
    draw_round_box(dc, (RECT){ S(16), S(16), S(36), S(38) }, S(5), RGB(100, 116, 139), th->border);
    draw_round_box(dc, (RECT){ S(22), S(20), S(42), S(42) }, S(5), RGB(148, 163, 184), th->border);
    draw_round_box(dc, (RECT){ S(28), S(24), S(48), S(46) }, S(5), RGB(59, 130, 246), RGB(29, 78, 216));

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_f_big);
    SetTextColor(dc, th->text);
    RECT r_title = { S(58), S(14), sb_w - S(12), S(36) };
    DrawTextW(dc, L"DDD  C-Native", -1, &r_title, DT_LEFT | DT_SINGLELINE);

    SelectObject(dc, g_f_small);
    SetTextColor(dc, th->text_muted);
    RECT r_sub = { S(58), S(36), sb_w - S(12), S(54) };
    DrawTextW(dc, L"Duplicate File Detector", -1, &r_sub, DT_LEFT | DT_SINGLELINE);

    /* Detection Pipeline cards */
    SelectObject(dc, g_f_small);
    SetTextColor(dc, th->text_muted);
    RECT r_lbl = { S(16), S(74), sb_w - S(16), S(90) };
    DrawTextW(dc, L"DETECTION PIPELINE", -1, &r_lbl, DT_LEFT | DT_SINGLELINE);

    const wchar_t *p_names[4] = { L"Size Grouping", L"Bloom Filter", L"Quick Hash", L"Full Hash Match" };
    COLORREF p_cols[4] = { RGB(99, 102, 241), th->purple, th->gold, th->text_sec };

    int y = S(96);
    for (int i = 0; i < 4; i++) {
        RECT card = { S(16), y, sb_w - S(16), y + S(46) };
        draw_round_box(dc, card, S(7), th->surface2, g_phases[i].status == 1 ? th->gold : th->border);

        RECT badge = { S(24), y + S(8), S(42), y + S(26) };
        draw_round_box(dc, badge, S(4), th->surface3, th->border);
        wchar_t nbuf[4];
        _snwprintf(nbuf, 4, L"%d", i + 1);
        SelectObject(dc, g_f_small);
        SetTextColor(dc, p_cols[i]);
        DrawTextW(dc, nbuf, -1, &badge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(dc, g_f_bold);
        SetTextColor(dc, th->text_sec);
        RECT rn = { S(48), y + S(8), sb_w - S(84), y + S(26) };
        DrawTextW(dc, p_names[i], -1, &rn, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        wchar_t st[48] = L"—";
        if (g_phases[i].status == 2) {
            format_commas_w(g_phases[i].current, st, 48);
        } else if (g_phases[i].status == 1) {
            if (g_phases[i].total > 0) _snwprintf(st, 48, L"%zu/%zu", g_phases[i].current, g_phases[i].total);
            else if (g_phases[i].current > 0) _snwprintf(st, 48, L"%zu...", g_phases[i].current);
            else wcscpy(st, L"running...");
        }
        SelectObject(dc, g_f_mono);
        SetTextColor(dc, g_phases[i].status == 1 ? th->gold : th->text_muted);
        RECT rs = { sb_w - S(86), y + S(8), sb_w - S(24), y + S(26) };
        DrawTextW(dc, st, -1, &rs, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        /* Progress track & fill */
        RECT track = { S(24), y + S(33), sb_w - S(24), y + S(37) };
        fill_solid(dc, track, th->surface3);
        int fill_w = 0;
        int tw = track.right - track.left;
        if (g_phases[i].status == 2) fill_w = tw;
        else if (g_phases[i].status == 1) {
            if (g_phases[i].total > 0) fill_w = (int)((double)tw * ((double)g_phases[i].current / (double)g_phases[i].total));
            else fill_w = tw / 2;
            if (fill_w > tw) fill_w = tw;
            if (fill_w < S(8)) fill_w = S(8);
        }
        if (fill_w > 0) {
            RECT fill = { track.left, track.top, track.left + fill_w, track.bottom };
            fill_solid(dc, fill, p_cols[i]);
        }
        y += S(54);
    }

    /* Bloom Filter Stats Box */
    y += S(8);
    SelectObject(dc, g_f_small);
    SetTextColor(dc, th->text_muted);
    RECT r_blbl = { S(16), y, sb_w - S(16), y + S(16) };
    DrawTextW(dc, L"BLOOM FILTER STATS", -1, &r_blbl, DT_LEFT | DT_SINGLELINE);
    y += S(22);

    RECT r_bcard = { S(16), y, sb_w - S(16), y + S(128) };
    draw_round_box(dc, r_bcard, S(7), th->surface2, th->border);

    wchar_t v_bits[32] = L"—", v_k[16] = L"—", v_items[32] = L"—", v_fill[24] = L"—", v_fp[24] = L"—";
    if (g_has_bloom) {
        format_commas_w(g_bloom_bits, v_bits, 32);
        _snwprintf(v_k, 16, L"%zu", g_bloom_k);
        format_commas_w(g_bloom_items, v_items, 32);
        _snwprintf(v_fill, 24, L"%.2f%%", g_bloom_fill);
        _snwprintf(v_fp, 24, L"%.4f%%", g_bloom_fp);
    }
    const wchar_t *blabs[5] = { L"Bit array", L"Hash funcs (k)", L"Items inserted", L"Fill ratio", L"Est. FP rate" };
    const wchar_t *bvals[5] = { v_bits, v_k, v_items, v_fill, v_fp };
    int by = y + S(10);
    for (int i = 0; i < 5; i++) {
        SelectObject(dc, g_f_small);
        SetTextColor(dc, th->text_sec);
        DrawTextW(dc, blabs[i], -1, &(RECT){ S(26), by, S(140), by + S(18) }, DT_LEFT | DT_SINGLELINE);
        SelectObject(dc, g_f_mono);
        SetTextColor(dc, th->text);
        DrawTextW(dc, bvals[i], -1, &(RECT){ S(130), by, sb_w - S(26), by + S(18) }, DT_RIGHT | DT_SINGLELINE);
        by += S(22);
    }

    /* Footer label beside Theme pill */
    SelectObject(dc, g_f_small);
    SetTextColor(dc, th->text_muted);
    DrawTextW(dc, L"Theme Mode", -1, &(RECT){ S(114), H - S(63), sb_w - S(16), H - S(46) }, DT_LEFT | DT_SINGLELINE);
}

static void paint_main_area(HDC dc, int W, int H) {
    const Theme *th = T();
    int sb_w = S(268);
    int tb_h = S(52);
    int opt_h = S(36);
    int stat_h = S(78);
    int pad = S(16);

    /* Toolbar & options backgrounds */
    fill_solid(dc, (RECT){ sb_w, 0, W, tb_h }, th->surface);
    fill_solid(dc, (RECT){ sb_w, tb_h - 1, W, tb_h }, th->border);
    fill_solid(dc, (RECT){ sb_w, tb_h, W, tb_h + opt_h }, th->surface2);
    fill_solid(dc, (RECT){ sb_w, tb_h + opt_h - 1, W, tb_h + opt_h }, th->border);

    /* Option labels */
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_f_small);
    SetTextColor(dc, th->text_sec);
    int oy = tb_h + S(10);
    DrawTextW(dc, L"Traversal", -1, &(RECT){ sb_w + pad, oy, sb_w + S(76), oy + S(20) }, DT_LEFT | DT_SINGLELINE);
    DrawTextW(dc, L"Hash", -1, &(RECT){ sb_w + S(162), oy, sb_w + S(200), oy + S(20) }, DT_LEFT | DT_SINGLELINE);
    DrawTextW(dc, L"Min Bytes", -1, &(RECT){ sb_w + S(298), oy, sb_w + S(360), oy + S(20) }, DT_LEFT | DT_SINGLELINE);
    DrawTextW(dc, L"Extensions", -1, &(RECT){ sb_w + S(440), oy, sb_w + S(476), oy + S(20) }, DT_LEFT | DT_SINGLELINE);

    /* 4 KPI Stat Cards */
    int sy = tb_h + opt_h + S(12);
    int avail_w = W - sb_w - pad * 2 - S(36);
    int card_w = avail_w / 4;
    const wchar_t *k_labels[4] = { L"FILES SCANNED", L"DUPLICATE FILES", L"DUPLICATE GROUPS", L"WASTED SPACE" };
    COLORREF k_cols[4] = { th->text, th->red, th->blue, th->green };

    wchar_t kv0[32], kv1[32], kv2[32], kv3[32];
    format_commas_w(g_kpi_files, kv0, 32);
    format_commas_w(g_kpi_dupes, kv1, 32);
    format_commas_w(g_kpi_groups, kv2, 32);
    format_size_w(g_kpi_wasted, kv3, 32);
    const wchar_t *k_vals[4] = { kv0, kv1, kv2, kv3 };

    for (int i = 0; i < 4; i++) {
        int cx = sb_w + pad + i * (card_w + S(12));
        RECT rc = { cx, sy, cx + card_w, sy + S(66) };
        draw_round_box(dc, rc, S(8), th->surface, th->border);
        fill_solid(dc, (RECT){ cx + 1, sy + S(6), cx + S(4), sy + S(60) }, k_cols[i]);

        SelectObject(dc, g_f_small);
        SetTextColor(dc, th->text_muted);
        DrawTextW(dc, k_labels[i], -1, &(RECT){ cx + S(14), sy + S(10), cx + card_w - S(10), sy + S(26) }, DT_LEFT | DT_SINGLELINE);

        SelectObject(dc, g_f_big);
        SetTextColor(dc, k_cols[i]);
        DrawTextW(dc, k_vals[i], -1, &(RECT){ cx + S(14), sy + S(30), cx + card_w - S(10), sy + S(58) }, DT_LEFT | DT_SINGLELINE);
    }

    /* Results Header */
    int res_y = sy + stat_h;
    SelectObject(dc, g_f_bold);
    SetTextColor(dc, th->text_sec);
    DrawTextW(dc, L"Duplicate Groups", -1, &(RECT){ sb_w + pad, res_y + S(6), sb_w + S(160), res_y + S(28) }, DT_LEFT | DT_SINGLELINE);
    if (g_res) {
        wchar_t cnt_str[48];
        _snwprintf(cnt_str, 48, L"%zu group(s)", g_res->group_count);
        SelectObject(dc, g_f_mono);
        SetTextColor(dc, th->text_muted);
        DrawTextW(dc, cnt_str, -1, &(RECT){ sb_w + S(165), res_y + S(7), sb_w + S(280), res_y + S(28) }, DT_LEFT | DT_SINGLELINE);
    }

    /* Virtualized Tree Box */
    draw_round_box(dc, g_rc_tree, S(8), th->surface, th->border);
    if (!g_res || g_row_cnt == 0) {
        SelectObject(dc, g_f_ui);
        SetTextColor(dc, th->text_muted);
        const wchar_t *empty_msg = g_res
            ? (g_res->group_count == 0 ? L"No duplicates found — directory is clean." : L"No results match your filter.")
            : L"Select a folder above and click Scan to detect duplicate files.";
        DrawTextW(dc, empty_msg, -1, &g_rc_tree, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        HRGN clip = CreateRectRgn(g_rc_tree.left + 2, g_rc_tree.top + 2, g_rc_tree.right - 2, g_rc_tree.bottom - 2);
        SelectClipRgn(dc, clip);

        int tree_h = g_rc_tree.bottom - g_rc_tree.top;
        int first = g_scroll_y / g_row_h;
        int last = (g_scroll_y + tree_h) / g_row_h + 1;
        if (first < 0) first = 0;
        if ((size_t)last >= g_row_cnt) last = (int)g_row_cnt - 1;

        for (int idx = first; idx <= last; idx++) {
            int ry = g_rc_tree.top + idx * g_row_h - g_scroll_y;
            RECT rrow = { g_rc_tree.left + S(6), ry + 1, g_rc_tree.right - S(12), ry + g_row_h - 1 };
            FlatRow fr = g_rows[idx];
            const DuplicateGroup *g = g_res->groups[fr.g_idx];

            int is_sel = (idx == g_sel_row);
            int is_hov = (idx == g_hover_row);
            int is_staged = (!fr.is_group && g_staged && g_staged[fr.g_idx] && g_staged[fr.g_idx][fr.p_idx]);

            if (is_staged) draw_round_box(dc, rrow, S(5), th->staged_bg, th->red);
            else if (is_sel) draw_round_box(dc, rrow, S(5), th->surface3, th->accent);
            else if (is_hov) draw_round_box(dc, rrow, S(5), th->surface2, th->surface2);

            if (fr.is_group) {
                int open = (g_group_open && g_group_open[fr.g_idx]);
                SelectObject(dc, g_f_mono);
                SetTextColor(dc, th->text_muted);
                DrawTextW(dc, open ? L"v" : L">", -1, &(RECT){ rrow.left + S(8), rrow.top, rrow.left + S(24), rrow.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                wchar_t hpre[32];
                MultiByteToWideChar(CP_UTF8, 0, g->hash_digest, 10, hpre, 12);
                hpre[10] = L'\x2026'; hpre[11] = L'\0';
                SetTextColor(dc, th->accent);
                DrawTextW(dc, hpre, -1, &(RECT){ rrow.left + S(26), rrow.top, rrow.left + S(120), rrow.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                wchar_t gtitle[48];
                _snwprintf(gtitle, 48, L"Group #%zu", fr.g_idx + 1);
                SelectObject(dc, g_f_bold);
                SetTextColor(dc, th->text);
                DrawTextW(dc, gtitle, -1, &(RECT){ rrow.left + S(124), rrow.top, rrow.left + S(240), rrow.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                wchar_t szw[32], wasw[32], meta[96];
                format_size_w(g->file_size, szw, 32);
                format_size_w(g->wasted_bytes, wasw, 32);
                _snwprintf(meta, 96, L"%zu copies  |  %ls  |  %ls wasted", g->count, szw, wasw);
                SelectObject(dc, g_f_small);
                SetTextColor(dc, th->gold);
                DrawTextW(dc, meta, -1, &(RECT){ rrow.left + S(245), rrow.top, rrow.right - S(104), rrow.bottom }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

                /* Stage group dupes pill */
                int all_st = 1;
                for (size_t k = 1; k < g->count; k++) {
                    if (!g_staged || !g_staged[fr.g_idx] || !g_staged[fr.g_idx][k]) { all_st = 0; break; }
                }
                RECT rpill = { rrow.right - S(94), rrow.top + S(4), rrow.right - S(6), rrow.bottom - S(4) };
                draw_round_box(dc, rpill, S(4), all_st ? th->red : th->surface3, all_st ? th->red : th->border);
                SelectObject(dc, g_f_small);
                SetTextColor(dc, all_st ? RGB(255, 255, 255) : th->text_sec);
                DrawTextW(dc, all_st ? L"Unstage Dupes" : L"Stage Dupes", -1, &rpill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                int is_orig = (fr.p_idx == 0);
                int cx = rrow.left + S(32);
                if (!is_orig) {
                    RECT chk = { cx, rrow.top + S(7), cx + S(14), rrow.top + S(21) };
                    draw_round_box(dc, chk, S(3), is_staged ? th->red : th->surface, is_staged ? th->red : th->text_muted);
                    if (is_staged) {
                        SetTextColor(dc, RGB(255, 255, 255));
                        SelectObject(dc, g_f_small);
                        DrawTextW(dc, L"X", -1, &chk, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    }
                }
                cx += S(22);
                RECT tag = { cx, rrow.top + S(6), cx + S(38), rrow.bottom - S(6) };
                draw_round_box(dc, tag, S(4), is_orig ? th->surface3 : th->staged_bg, is_orig ? th->green : th->red);
                SelectObject(dc, g_f_small);
                SetTextColor(dc, is_orig ? th->green : th->red);
                DrawTextW(dc, is_orig ? L"ORIG" : L"DUP", -1, &tag, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                wchar_t *wpath = to_wide(g->paths[fr.p_idx]);
                if (wpath) {
                    SelectObject(dc, g_f_ui);
                    SetTextColor(dc, th->text);
                    DrawTextW(dc, wpath, -1, &(RECT){ cx + S(46), rrow.top, rrow.right - S(8), rrow.bottom }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
                    free(wpath);
                }
            }
        }

        /* Custom thin scrollbar */
        int tot_h = (int)(g_row_cnt * (size_t)g_row_h);
        if (tot_h > tree_h) {
            int sb_h = (int)((double)tree_h * ((double)tree_h / (double)tot_h));
            if (sb_h < S(24)) sb_h = S(24);
            int max_sc = tot_h - tree_h;
            int sb_y = g_rc_tree.top + (int)((double)(tree_h - sb_h) * ((double)g_scroll_y / (double)max_sc));
            draw_round_box(dc, (RECT){ g_rc_tree.right - S(7), sb_y + 2, g_rc_tree.right - S(2), sb_y + sb_h - 2 }, S(4), th->surface3, th->surface3);
        }

        SelectClipRgn(dc, NULL);
        DeleteObject(clip);
    }

    /* Action Bar & Status Bar */
    int bar_h = S(28);
    int act_top = H - bar_h - S(44);
    fill_solid(dc, (RECT){ sb_w, act_top, W, H - bar_h }, th->surface);
    fill_solid(dc, (RECT){ sb_w, act_top, W, act_top + 1 }, th->border);

    fill_solid(dc, (RECT){ 0, H - bar_h, W, H }, th->surface2);
    fill_solid(dc, (RECT){ 0, H - bar_h, W, H - bar_h + 1 }, th->border);

    SelectObject(dc, g_f_small);
    SetTextColor(dc, g_scanning ? th->gold : th->text_sec);
    DrawTextW(dc, g_status_msg, -1, &(RECT){ S(16), H - bar_h, W - S(100), H }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    wchar_t tbuf[32];
    _snwprintf(tbuf, 32, L"%.2fs", g_elapsed_sec);
    SelectObject(dc, g_f_mono);
    SetTextColor(dc, th->text);
    DrawTextW(dc, tbuf, -1, &(RECT){ W - S(90), H - bar_h, W - S(14), H }, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void paint_buttons(HDC dc) {
    const Theme *th = T();
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_f_bold);

    for (int i = 0; i < g_btn_cnt; i++) {
        UiBtn *b = &g_btns[i];
        if (!b->visible) continue;

        int hov = (b->enabled && b->id == g_hover_btn);
        COLORREF bg = th->surface2;
        COLORREF bd = th->border;
        COLORREF fg = b->enabled ? th->text : th->text_muted;

        if (b->primary && b->enabled) {
            bg = hov ? th->text : th->accent;
            bd = bg;
            fg = th->accent_fg;
        } else if (b->danger && b->enabled) {
            bg = hov ? th->red : th->staged_bg;
            bd = th->red;
            fg = hov ? RGB(255, 255, 255) : th->red;
        } else if (hov) {
            bg = th->surface3;
        }

        draw_round_box(dc, b->rc, S(6), bg, bd);
        SetTextColor(dc, fg);
        DrawTextW(dc, b->label, -1, &b->rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

/* ────────────────────── Window Procedure ──────────────────────────── */

static void apply_theme_resources(void) {
    if (g_br_edit) DeleteObject(g_br_edit);
    g_br_edit = CreateSolidBrush(T()->surface3);
    BOOL dark = g_dark_mode ? TRUE : FALSE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    InvalidateRect(g_hwnd, NULL, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_hwnd = hwnd;
            HDC hdc = GetDC(hwnd);
            g_dpi = GetDeviceCaps(hdc, LOGPIXELSX);
            ReleaseDC(hwnd, hdc);
            g_row_h = S(30);

            g_f_ui    = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_f_bold  = CreateFontW(-S(12), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_f_big   = CreateFontW(-S(20), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_f_small = CreateFontW(-S(11), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_f_mono  = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");

            g_ed_path = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 100, 24, hwnd, (HMENU)IDC_EDIT_PATH, NULL, NULL);
            SendMessageW(g_ed_path, EM_SETCUEBANNER, TRUE, (LPARAM)L"Select or paste directory path to scan...");

            g_cb_trav = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 70, 100, hwnd, (HMENU)IDC_COMBO_TRAV, NULL, NULL);
            SendMessageW(g_cb_trav, CB_ADDSTRING, 0, (LPARAM)L"DFS");
            SendMessageW(g_cb_trav, CB_ADDSTRING, 0, (LPARAM)L"BFS");
            SendMessageW(g_cb_trav, CB_SETCURSEL, 0, 0);

            g_cb_algo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 0, 0, 86, 100, hwnd, (HMENU)IDC_COMBO_ALGO, NULL, NULL);
            SendMessageW(g_cb_algo, CB_ADDSTRING, 0, (LPARAM)L"SHA-256");
            SendMessageW(g_cb_algo, CB_ADDSTRING, 0, (LPARAM)L"MD5");
            SendMessageW(g_cb_algo, CB_ADDSTRING, 0, (LPARAM)L"SHA-1");
            SendMessageW(g_cb_algo, CB_SETCURSEL, 0, 0);

            g_ed_minsz = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_AUTOHSCROLL, 0, 0, 60, 22, hwnd, (HMENU)IDC_EDIT_MINSIZE, NULL, NULL);
            g_ed_ext = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 110, 22, hwnd, (HMENU)IDC_EDIT_EXT, NULL, NULL);
            SendMessageW(g_ed_ext, EM_SETCUEBANNER, TRUE, (LPARAM)L".jpg,.png");

            g_ed_search = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 160, 24, hwnd, (HMENU)IDC_EDIT_SEARCH, NULL, NULL);
            SendMessageW(g_ed_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"Filter paths / hash...");

            HWND ctrls[6] = { g_ed_path, g_cb_trav, g_cb_algo, g_ed_minsz, g_ed_ext, g_ed_search };
            for (int i = 0; i < 6; i++) SendMessageW(ctrls[i], WM_SETFONT, (WPARAM)g_f_ui, TRUE);

            apply_theme_resources();
            return 0;
        }

        case WM_GETMINMAXINFO: {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = S(960);
            mmi->ptMinTrackSize.y = S(620);
            return 0;
        }

        case WM_SIZE: {
            RECT rc;
            GetClientRect(hwnd, &rc);
            layout_ui(rc.right - rc.left, rc.bottom - rc.top);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int W = rc.right - rc.left, H = rc.bottom - rc.top;
            layout_ui(W, H);

            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
            HGDIOBJ oldb = SelectObject(mem, bmp);

            fill_solid(mem, rc, T()->bg);
            paint_sidebar(mem, H);
            paint_main_area(mem, W, H);
            paint_buttons(mem);

            BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldb);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, T()->text);
            SetBkColor(hdc, T()->surface3);
            return (LRESULT)g_br_edit;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_EDIT_PATH && code == EN_CHANGE && !g_ignore_path_change) {
                char *cur = get_ctrl_utf8(g_ed_path);
                if (cur && strcmp(cur, g_last_folder) != 0) {
                    snprintf(g_last_folder, sizeof(g_last_folder), "%s", cur);
                    stop_active_scan(1);
                }
                free(cur);
            } else if (id == IDC_EDIT_SEARCH && code == EN_CHANGE) {
                rebuild_flat_rows();
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_TIMER: {
            if (wParam == TIMER_SCAN_ID && g_scanning) {
                g_elapsed_sec = (double)(GetTickCount64() - g_scan_start_ms) / 1000.0;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_APP_PHASE: {
            ProgMsg *m = (ProgMsg *)lParam;
            if (m) {
                if (m->seq == g_scan_seq && m->phase >= 1 && m->phase <= 4) {
                    int idx = m->phase - 1;
                    g_phases[idx].status = m->status;
                    g_phases[idx].current = m->current;
                    if (m->status == 2 && m->phase < 4) g_phases[m->phase].status = 1;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                free(m);
            }
            return 0;
        }

        case WM_APP_PROGRESS: {
            ProgMsg *m = (ProgMsg *)lParam;
            if (m) {
                if (m->seq == g_scan_seq) {
                    if (m->phase >= 1 && m->phase <= 4) {
                        int idx = m->phase - 1;
                        g_phases[idx].status = m->status;
                        g_phases[idx].current = m->current;
                        g_phases[idx].total = m->total;
                    }
                    if (m->files_scanned > 0) g_kpi_files = m->files_scanned;
                    if (m->phase >= 4 || m->duplicates > 0) {
                        g_kpi_dupes = m->duplicates;
                        g_kpi_groups = m->groups;
                        g_kpi_wasted = m->wasted_bytes;
                    }
                    if (m->bloom_bits > 0) {
                        g_has_bloom = 1;
                        g_bloom_bits = m->bloom_bits;
                        g_bloom_k = m->bloom_k;
                        g_bloom_items = m->bloom_items;
                        g_bloom_fill = m->bloom_fill;
                        g_bloom_fp = m->bloom_fp;
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                free(m);
            }
            return 0;
        }

        case WM_APP_COMPLETE: {
            DoneMsg *dm = (DoneMsg *)lParam;
            if (dm) {
                if (dm->seq == g_scan_seq && dm->res) {
                    g_scanning = 0;
                    KillTimer(hwnd, TIMER_SCAN_ID);
                    free_result_ui_state();
                    g_res = dm->res;

                    if (g_res->group_count > 0) {
                        g_group_open = (uint8_t *)calloc(g_res->group_count, 1);
                        g_staged = (uint8_t **)calloc(g_res->group_count, sizeof(uint8_t *));
                        for (size_t i = 0; i < g_res->group_count; i++) {
                            if (i < 5) g_group_open[i] = 1;
                            g_staged[i] = (uint8_t *)calloc(g_res->groups[i]->count, 1);
                        }
                    }

                    g_kpi_files = g_res->total_files_scanned;
                    g_kpi_dupes = g_res->total_duplicates;
                    g_kpi_groups = g_res->group_count;
                    g_kpi_wasted = g_res->total_wasted_bytes;
                    g_elapsed_sec = g_res->elapsed_seconds;

                    g_has_bloom = 1;
                    g_bloom_bits = g_res->bloom_bits;
                    g_bloom_k = g_res->bloom_k;
                    g_bloom_items = g_res->bloom_items;
                    g_bloom_fill = g_res->bloom_fill_ratio * 100.0;
                    g_bloom_fp = g_res->bloom_fp_rate * 100.0;

                    for (int i = 0; i < 4; i++) g_phases[i].status = 2;
                    g_phases[0].current = g_res->phase1_size_groups;
                    g_phases[1].current = g_res->phase2_bloom_candidates;
                    g_phases[2].current = g_res->phase3_quick_hash_groups;
                    g_phases[3].current = g_res->phase4_full_hash_groups;

                    rebuild_flat_rows();
                    wchar_t fnum[32];
                    format_commas_w(g_kpi_files, fnum, 32);
                    _snwprintf(g_status_msg, 512, L"Done — %ls files scanned in %.2fs", fnum, g_elapsed_sec);
                    InvalidateRect(hwnd, NULL, FALSE);
                } else {
                    scan_result_destroy(dm->res);
                }
                free(dm);
            }
            return 0;
        }

        case WM_APP_STOPPED:
        case WM_APP_ERROR: {
            DoneMsg *dm = (DoneMsg *)lParam;
            if (dm) {
                if (dm->seq == g_scan_seq) {
                    g_scanning = 0;
                    KillTimer(hwnd, TIMER_SCAN_ID);
                    if (msg == WM_APP_ERROR) {
                        wchar_t *werr = to_wide(dm->err[0] ? dm->err : "Scan failed");
                        _snwprintf(g_status_msg, 512, L"Scan error: %ls", werr ? werr : L"");
                        free(werr);
                    } else {
                        wcscpy(g_status_msg, L"Scan stopped.");
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                free(dm);
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
            BtnId hb = BTN_NONE;
            for (int i = 0; i < g_btn_cnt; i++) {
                if (g_btns[i].visible && g_btns[i].enabled && PtInRect(&g_btns[i].rc, pt)) {
                    hb = g_btns[i].id;
                    break;
                }
            }
            int hr = -1;
            if (PtInRect(&g_rc_tree, pt) && g_row_cnt > 0) {
                int idx = (pt.y - g_rc_tree.top + g_scroll_y) / g_row_h;
                if (idx >= 0 && (size_t)idx < g_row_cnt) hr = idx;
            }
            if (hb != g_hover_btn || hr != g_hover_row) {
                g_hover_btn = hb;
                g_hover_row = hr;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            int tree_h = g_rc_tree.bottom - g_rc_tree.top;
            int max_sc = (int)(g_row_cnt * (size_t)g_row_h) - tree_h;
            if (max_sc < 0) max_sc = 0;
            g_scroll_y -= (delta / 120) * g_row_h * 3;
            if (g_scroll_y < 0) g_scroll_y = 0;
            if (g_scroll_y > max_sc) g_scroll_y = max_sc;
            InvalidateRect(hwnd, &g_rc_tree, FALSE);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
            SetFocus(hwnd);

            for (int i = 0; i < g_btn_cnt; i++) {
                if (g_btns[i].visible && g_btns[i].enabled && PtInRect(&g_btns[i].rc, pt)) {
                    switch (g_btns[i].id) {
                        case BTN_BROWSE: browse_folder_dialog(); break;
                        case BTN_SCAN:   if (g_scanning) stop_active_scan(0); else start_new_scan(); break;
                        case BTN_THEME:  g_dark_mode = !g_dark_mode; apply_theme_resources(); break;
                        case BTN_STAGE_ALL:
                            if (g_res && g_staged) {
                                for (size_t gi = 0; gi < g_res->group_count; gi++)
                                    for (size_t pi = 1; pi < g_res->groups[gi]->count; pi++) g_staged[gi][pi] = 1;
                                recount_staged();
                                InvalidateRect(hwnd, NULL, FALSE);
                            }
                            break;
                        case BTN_UNSTAGE_ALL:
                            if (g_res && g_staged) {
                                for (size_t gi = 0; gi < g_res->group_count; gi++)
                                    memset(g_staged[gi], 0, g_res->groups[gi]->count);
                                recount_staged();
                                InvalidateRect(hwnd, NULL, FALSE);
                            }
                            break;
                        case BTN_OPEN: {
                            const char *sel = get_selected_file_path();
                            if (sel) { wchar_t *ws = to_wide(sel); ShellExecuteW(NULL, L"open", ws, NULL, NULL, SW_SHOWNORMAL); free(ws); }
                            break;
                        }
                        case BTN_REVEAL: {
                            const char *sel = get_selected_file_path();
                            if (sel) {
                                wchar_t *ws = to_wide(sel);
                                PIDLIST_ABSOLUTE pidl = ws ? ILCreateFromPathW(ws) : NULL;
                                if (pidl) { SHOpenFolderAndSelectItems(pidl, 0, NULL, 0); ILFree(pidl); }
                                free(ws);
                            }
                            break;
                        }
                        case BTN_DELETE:     action_delete_selected_or_staged(); break;
                        case BTN_DELETE_ALL: action_delete_all_duplicates(); break;
                        case BTN_EXPORT:     export_report_dialog(); break;
                        default: break;
                    }
                    return 0;
                }
            }

            if (PtInRect(&g_rc_tree, pt) && g_res && g_row_cnt > 0) {
                int idx = (pt.y - g_rc_tree.top + g_scroll_y) / g_row_h;
                if (idx >= 0 && (size_t)idx < g_row_cnt) {
                    FlatRow fr = g_rows[idx];
                    if (fr.is_group) {
                        if (pt.x >= g_rc_tree.right - S(110)) {
                            DuplicateGroup *g = g_res->groups[fr.g_idx];
                            int all_st = 1;
                            for (size_t k = 1; k < g->count; k++) if (!g_staged[fr.g_idx][k]) { all_st = 0; break; }
                            for (size_t k = 1; k < g->count; k++) g_staged[fr.g_idx][k] = all_st ? 0 : 1;
                            recount_staged();
                        } else {
                            g_group_open[fr.g_idx] = !g_group_open[fr.g_idx];
                            rebuild_flat_rows();
                        }
                    } else {
                        if (fr.p_idx > 0 && pt.x >= g_rc_tree.left + S(32) && pt.x <= g_rc_tree.left + S(58)) {
                            g_staged[fr.g_idx][fr.p_idx] = !g_staged[fr.g_idx][fr.p_idx];
                            recount_staged();
                        } else {
                            g_sel_row = idx;
                        }
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
            if (PtInRect(&g_rc_tree, pt) && g_res && g_row_cnt > 0) {
                int idx = (pt.y - g_rc_tree.top + g_scroll_y) / g_row_h;
                if (idx >= 0 && (size_t)idx < g_row_cnt && !g_rows[idx].is_group) {
                    g_sel_row = idx;
                    const char *sel = get_selected_file_path();
                    if (sel) { wchar_t *ws = to_wide(sel); ShellExecuteW(NULL, L"open", ws, NULL, NULL, SW_SHOWNORMAL); free(ws); }
                }
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (g_row_cnt > 0) {
                int tree_h = g_rc_tree.bottom - g_rc_tree.top;
                if (wParam == VK_DOWN) {
                    if (g_sel_row + 1 < (int)g_row_cnt) g_sel_row++;
                    int y_bot = (g_sel_row + 1) * g_row_h;
                    if (y_bot > g_scroll_y + tree_h) g_scroll_y = y_bot - tree_h;
                    InvalidateRect(hwnd, NULL, FALSE);
                } else if (wParam == VK_UP) {
                    if (g_sel_row > 0) g_sel_row--;
                    else if (g_sel_row < 0) g_sel_row = 0;
                    int y_top = g_sel_row * g_row_h;
                    if (y_top < g_scroll_y) g_scroll_y = y_top;
                    InvalidateRect(hwnd, NULL, FALSE);
                } else if (wParam == VK_RETURN || wParam == VK_SPACE) {
                    if (g_sel_row >= 0 && (size_t)g_sel_row < g_row_cnt && g_rows[g_sel_row].is_group) {
                        g_group_open[g_rows[g_sel_row].g_idx] = !g_group_open[g_rows[g_sel_row].g_idx];
                        rebuild_flat_rows();
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                }
            }
            return 0;
        }

        case WM_DESTROY:
            stop_active_scan(1);
            if (g_br_edit) DeleteObject(g_br_edit);
            DeleteObject(g_f_ui);
            DeleteObject(g_f_bold);
            DeleteObject(g_f_big);
            DeleteObject(g_f_small);
            DeleteObject(g_f_mono);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nCmdShow) {
    (void)hPrev; (void)cmdLine;
    SetProcessDPIAware();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);
    InitializeCriticalSection(&g_lock);

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"DDDNativeWin32";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, L"DDDNativeWin32", L"Datastructure Duplicate file Detection system",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1280, 800,
        NULL, NULL, hInst, NULL
    );
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DeleteCriticalSection(&g_lock);
    CoUninitialize();
    return (int)msg.wParam;
}
