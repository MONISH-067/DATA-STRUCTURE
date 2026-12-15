/*
 * DDD Desktop GUI Launcher & Embedded HTTP/SSE Bridge (Pure C11 / Win32)
 * Launches as a standalone double-clickable Windows GUI app (DDD.exe)
 * with zero Python or runtime dependencies.
 */
#ifndef _WIN32
#error "app.c is currently implemented for Win32."
#endif

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <bcrypt.h>
#include <process.h>

#include "api.h"
#include "buf.h"
#include "detect.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ────────────────────── UTF-8 / UTF-16 Helpers ────────────────────── */

static wchar_t *utf8_to_wide_dup(const char *s) {
    if (!s) return NULL;
    int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (len <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)len * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, len);
    return w;
}

static char *wide_to_utf8_dup(const wchar_t *w) {
    if (!w) return NULL;
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (len <= 0) return NULL;
    char *s = (char *)malloc((size_t)len);
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, len, NULL, NULL);
    return s;
}

static char *app_strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

/* ────────────────────── Minimal JSON Parser ───────────────────────── */

typedef enum { JV_NULL, JV_BOOL, JV_NUM, JV_STR, JV_ARR, JV_OBJ } JvType;

typedef struct JvVal {
    JvType type;
    int bval;
    int64_t ival;
    char *sval;
    struct JvVal *items;
    char **keys;
    size_t count;
} JvVal;

static void jv_free(JvVal *v) {
    if (!v) return;
    if (v->type == JV_STR) free(v->sval);
    else if (v->type == JV_ARR || v->type == JV_OBJ) {
        for (size_t i = 0; i < v->count; i++) {
            if (v->keys) free(v->keys[i]);
            jv_free(&v->items[i]);
        }
        free(v->items);
        free(v->keys);
    }
    memset(v, 0, sizeof(*v));
}

static const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static void append_utf8_cp(DddStrBuf *sb, uint32_t cp) {
    char tmp[4];
    if (cp <= 0x7F) {
        tmp[0] = (char)cp;
        sb_append_n(sb, tmp, 1);
    } else if (cp <= 0x7FF) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F));
        sb_append_n(sb, tmp, 2);
    } else if (cp <= 0xFFFF) {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F));
        sb_append_n(sb, tmp, 3);
    } else {
        tmp[0] = (char)(0xF0 | (cp >> 18));
        tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (char)(0x80 | (cp & 0x3F));
        sb_append_n(sb, tmp, 4);
    }
}

static int hex4(const char *p, uint32_t *out) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
        else return -1;
    }
    *out = v;
    return 0;
}

static const char *parse_jstr(const char *p, char **out) {
    if (*p != '\"') return NULL;
    p++;
    DddStrBuf sb;
    sb_init(&sb, 64);
    while (*p && *p != '\"') {
        if (*p == '\\') {
            p++;
            switch (*p) {
                case '\"': sb_append_n(&sb, "\"", 1); p++; break;
                case '\\': sb_append_n(&sb, "\\", 1); p++; break;
                case '/':  sb_append_n(&sb, "/", 1);  p++; break;
                case 'b':  sb_append_n(&sb, "\b", 1); p++; break;
                case 'f':  sb_append_n(&sb, "\f", 1); p++; break;
                case 'n':  sb_append_n(&sb, "\n", 1); p++; break;
                case 'r':  sb_append_n(&sb, "\r", 1); p++; break;
                case 't':  sb_append_n(&sb, "\t", 1); p++; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (hex4(p + 1, &cp) != 0) { sb_free(&sb); return NULL; }
                    p += 5;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p[0] == '\\' && p[1] == 'u') {
                        uint32_t lo = 0;
                        if (hex4(p + 2, &lo) == 0 && lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                            p += 6;
                        }
                    }
                    append_utf8_cp(&sb, cp);
                    break;
                }
                default: sb_free(&sb); return NULL;
            }
        } else {
            sb_append_n(&sb, p, 1);
            p++;
        }
    }
    if (*p != '\"') { sb_free(&sb); return NULL; }
    *out = sb_detach(&sb);
    return p + 1;
}

static const char *parse_jval(const char *p, JvVal *out, int depth) {
    if (depth > 16) return NULL;
    memset(out, 0, sizeof(*out));
    p = skip_ws(p);
    if (!*p) return NULL;

    if (*p == '\"') {
        out->type = JV_STR;
        return parse_jstr(p, &out->sval);
    }
    if (strncmp(p, "null", 4) == 0) { out->type = JV_NULL; return p + 4; }
    if (strncmp(p, "true", 4) == 0) { out->type = JV_BOOL; out->bval = 1; return p + 4; }
    if (strncmp(p, "false", 5) == 0) { out->type = JV_BOOL; out->bval = 0; return p + 5; }
    if (*p == '-' || isdigit((unsigned char)*p)) {
        char *end = NULL;
        out->type = JV_NUM;
        out->ival = _strtoi64(p, &end, 10);
        if (end == p) return NULL;
        while (*end == '.' || *end == 'e' || *end == 'E' || *end == '+' || *end == '-' || isdigit((unsigned char)*end)) end++;
        return end;
    }
    if (*p == '[') {
        out->type = JV_ARR;
        p = skip_ws(p + 1);
        if (*p == ']') return p + 1;
        size_t cap = 8;
        out->items = (JvVal *)calloc(cap, sizeof(JvVal));
        while (1) {
            if (out->count == cap) {
                cap *= 2;
                out->items = (JvVal *)realloc(out->items, cap * sizeof(JvVal));
            }
            p = parse_jval(p, &out->items[out->count], depth + 1);
            if (!p) { jv_free(out); return NULL; }
            out->count++;
            p = skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p == ']') return p + 1;
            jv_free(out);
            return NULL;
        }
    }
    if (*p == '{') {
        out->type = JV_OBJ;
        p = skip_ws(p + 1);
        if (*p == '}') return p + 1;
        size_t cap = 8;
        out->items = (JvVal *)calloc(cap, sizeof(JvVal));
        out->keys = (char **)calloc(cap, sizeof(char *));
        while (1) {
            if (out->count == cap) {
                cap *= 2;
                out->items = (JvVal *)realloc(out->items, cap * sizeof(JvVal));
                out->keys = (char **)realloc(out->keys, cap * sizeof(char *));
            }
            p = skip_ws(p);
            p = parse_jstr(p, &out->keys[out->count]);
            if (!p) { jv_free(out); return NULL; }
            p = skip_ws(p);
            if (*p != ':') { free(out->keys[out->count]); jv_free(out); return NULL; }
            p = parse_jval(p + 1, &out->items[out->count], depth + 1);
            if (!p) { free(out->keys[out->count]); jv_free(out); return NULL; }
            out->count++;
            p = skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p == '}') return p + 1;
            jv_free(out);
            return NULL;
        }
    }
    return NULL;
}

static const JvVal *jv_get(const JvVal *obj, const char *key) {
    if (!obj || obj->type != JV_OBJ) return NULL;
    for (size_t i = 0; i < obj->count; i++) {
        if (strcmp(obj->keys[i], key) == 0) return &obj->items[i];
    }
    return NULL;
}

/* ────────────────────── Global Server State ───────────────────────── */

typedef struct SseEventNode {
    char *json_payload;
    struct SseEventNode *next;
} SseEventNode;

typedef struct SseClient {
    SseEventNode *head;
    SseEventNode *tail;
    struct SseClient *next;
} SseClient;

static CRITICAL_SECTION g_lock;
static CONDITION_VARIABLE g_ev_cv;
static volatile int g_running = 1;
static SOCKET g_listen_sock = INVALID_SOCKET;
static unsigned short g_port = 0;
static char g_token[40] = {0};
static wchar_t g_gui_dir[MAX_PATH] = {0};

static DddSession *g_active_sess = NULL;
static DddSession *g_last_sess = NULL;
static volatile uint64_t g_scan_seq = 0;

static char **g_staged = NULL;
static size_t g_staged_cnt = 0;

static SseClient *g_sse_list = NULL;
static volatile LONG g_sse_clients = 0;
static volatile LONG g_sse_ever_connected = 0;

static void clear_staged_locked(void) {
    for (size_t i = 0; i < g_staged_cnt; i++) free(g_staged[i]);
    free(g_staged);
    g_staged = NULL;
    g_staged_cnt = 0;
}

static void push_sse_event_raw(uint64_t seq, const char *event_name, const char *detail_json) {
    EnterCriticalSection(&g_lock);
    if (seq != g_scan_seq || !g_running) {
        LeaveCriticalSection(&g_lock);
        return;
    }
    DddStrBuf sb;
    sb_init(&sb, 512);
    sb_append(&sb, "{\"event\":");
    sb_append_json_str(&sb, event_name);
    sb_append(&sb, ",\"detail\":");
    sb_append(&sb, detail_json ? detail_json : "{}");
    sb_append(&sb, "}");
    char *msg = sb_detach(&sb);
    if (msg) {
        for (SseClient *cli = g_sse_list; cli; cli = cli->next) {
            SseEventNode *node = (SseEventNode *)malloc(sizeof(SseEventNode));
            char *dup = app_strdup(msg);
            if (node && dup) {
                node->json_payload = dup;
                node->next = NULL;
                if (cli->tail) cli->tail->next = node;
                else cli->head = node;
                cli->tail = node;
            } else {
                free(node);
                free(dup);
            }
        }
        free(msg);
        WakeAllConditionVariable(&g_ev_cv);
    }
    LeaveCriticalSection(&g_lock);
}

/* ────────────────────── Native Win32 Dialogs & Shell ──────────────── */

static char *win32_browse_folder(void) {
    char *result = NULL;
    HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog *pfd = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&pfd);
    if (SUCCEEDED(hr) && pfd) {
        DWORD opts = 0;
        IFileOpenDialog_GetOptions(pfd, &opts);
        IFileOpenDialog_SetOptions(pfd, opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        IFileOpenDialog_SetTitle(pfd, L"Select Folder to Scan");
        HWND fg = GetForegroundWindow();
        if (SUCCEEDED(IFileOpenDialog_Show(pfd, fg))) {
            IShellItem *psi = NULL;
            if (SUCCEEDED(IFileOpenDialog_GetResult(pfd, &psi)) && psi) {
                PWSTR pszPath = NULL;
                if (SUCCEEDED(IShellItem_GetDisplayName(psi, SIGDN_FILESYSPATH, &pszPath)) && pszPath) {
                    result = wide_to_utf8_dup(pszPath);
                    CoTaskMemFree(pszPath);
                }
                IShellItem_Release(psi);
            }
        }
        IFileOpenDialog_Release(pfd);
    }
    if (SUCCEEDED(hrInit)) CoUninitialize();
    return result ? result : app_strdup("");
}

static char *win32_save_report_dialog(const char *fmt) {
    wchar_t file_buf[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetForegroundWindow();
    ofn.lpstrFile = file_buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Export Duplicate Report";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (strcmp(fmt, "csv") == 0) {
        ofn.lpstrFilter = L"CSV Spreadsheet (*.csv)\0*.csv\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"csv";
        wcscpy(file_buf, L"duplicate_report.csv");
    } else if (strcmp(fmt, "text") == 0 || strcmp(fmt, "txt") == 0) {
        ofn.lpstrFilter = L"Text Report (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"txt";
        wcscpy(file_buf, L"duplicate_report.txt");
    } else {
        ofn.lpstrFilter = L"JSON Report (*.json)\0*.json\0All Files (*.*)\0*.*\0";
        ofn.lpstrDefExt = L"json";
        wcscpy(file_buf, L"duplicate_report.json");
    }

    if (GetSaveFileNameW(&ofn)) {
        return wide_to_utf8_dup(file_buf);
    }
    return NULL;
}

static char *json_ok_or_err(int ok, const char *err) {
    DddStrBuf sb;
    sb_init(&sb, 128);
    sb_appendf(&sb, "{\"ok\":%s", ok ? "true" : "false");
    if (!ok) {
        sb_append(&sb, ",\"error\":");
        sb_append_json_str(&sb, err ? err : "Operation failed");
    }
    sb_append(&sb, "}");
    return sb_detach(&sb);
}

/* ────────────────────── Background Scan Thread ────────────────────── */

typedef struct ScanJob {
    uint64_t seq;
    DddSession *sess;
    char *path;
    char *traversal;
    char *algorithm;
    uint64_t min_size;
    char *exts;
} ScanJob;

static void on_phase_sse(int phase, const char *status, uint64_t count, void *ud) {
    ScanJob *job = (ScanJob *)ud;
    char buf[160];
    snprintf(buf, sizeof(buf), "{\"phase\":%d,\"status\":\"%s\",\"count\":%llu}",
             phase, status ? status : "running", (unsigned long long)count);
    push_sse_event_raw(job->seq, "phase-update", buf);
}

static void on_prog_sse(const char *prog_json, void *ud) {
    ScanJob *job = (ScanJob *)ud;
    push_sse_event_raw(job->seq, "scan-progress", prog_json);
}

static unsigned __stdcall scan_worker_proc(void *arg) {
    ScanJob *job = (ScanJob *)arg;
    char err_buf[512] = {0};

    char *res_json = ddd_session_scan_json_live(
        job->sess,
        job->path,
        job->traversal ? job->traversal : "dfs",
        job->algorithm ? job->algorithm : "sha256",
        job->min_size,
        -1,
        (job->exts && job->exts[0]) ? job->exts : NULL,
        NULL,
        0,
        on_phase_sse,
        on_prog_sse,
        job,
        err_buf,
        sizeof(err_buf)
    );

    int stale = 0;
    EnterCriticalSection(&g_lock);
    stale = (job->seq != g_scan_seq);
    if (g_active_sess == job->sess) g_active_sess = NULL;
    LeaveCriticalSection(&g_lock);

    if (stale) {
        if (res_json) ddd_free_str(res_json);
        ddd_session_destroy(job->sess);
    } else if (!res_json) {
        ddd_session_destroy(job->sess);
        if (strcmp(err_buf, "Scan stopped") == 0) {
            push_sse_event_raw(job->seq, "scan-stopped", "{}");
        } else {
            DddStrBuf esb;
            sb_init(&esb, 256);
            sb_append(&esb, "{\"message\":");
            sb_append_json_str(&esb, err_buf[0] ? err_buf : "Scan failed");
            sb_append(&esb, "}");
            char *em = sb_detach(&esb);
            push_sse_event_raw(job->seq, "scan-error", em);
            free(em);
        }
    } else {
        EnterCriticalSection(&g_lock);
        if (job->seq != g_scan_seq) {
            LeaveCriticalSection(&g_lock);
            ddd_free_str(res_json);
            ddd_session_destroy(job->sess);
        } else {
            if (g_last_sess && g_last_sess != job->sess) {
                ddd_session_destroy(g_last_sess);
            }
            g_last_sess = job->sess;
            LeaveCriticalSection(&g_lock);
            push_sse_event_raw(job->seq, "scan-complete", res_json);
            ddd_free_str(res_json);
        }
    }

    free(job->path);
    free(job->traversal);
    free(job->algorithm);
    free(job->exts);
    free(job);
    return 0;
}

/* ────────────────────── API Dispatch ──────────────────────────────── */

static char *dispatch_api(const char *method, const char *body) {
    JvVal root = {0};
    if (body && *body) {
        if (!parse_jval(body, &root, 0)) {
            return json_ok_or_err(0, "Invalid JSON request");
        }
    }
    const JvVal *args = jv_get(&root, "args");
    size_t argc = (args && args->type == JV_ARR) ? args->count : 0;

    char *resp = NULL;

    if (strcmp(method, "ping") == 0) {
        resp = app_strdup("\"pong\"");
    } else if (strcmp(method, "browse_directory") == 0) {
        char *dir = win32_browse_folder();
        DddStrBuf sb;
        sb_init(&sb, 128);
        sb_append_json_str(&sb, dir);
        resp = sb_detach(&sb);
        free(dir);
    } else if (strcmp(method, "start_scan") == 0) {
        const char *path = (argc >= 1 && args->items[0].type == JV_STR) ? args->items[0].sval : "";
        const char *trav = (argc >= 2 && args->items[1].type == JV_STR) ? args->items[1].sval : "dfs";
        const char *algo = (argc >= 3 && args->items[2].type == JV_STR) ? args->items[2].sval : "sha256";
        uint64_t min_sz = (argc >= 4 && args->items[3].type == JV_NUM && args->items[3].ival >= 0)
                              ? (uint64_t)args->items[3].ival : 1ULL;
        const char *exts = (argc >= 5 && args->items[4].type == JV_STR) ? args->items[4].sval : "";

        EnterCriticalSection(&g_lock);
        if (g_active_sess) ddd_session_request_stop(g_active_sess);
        if (g_last_sess && g_last_sess != g_active_sess) {
            ddd_session_destroy(g_last_sess);
        }
        g_last_sess = NULL;
        g_scan_seq++;
        uint64_t my_seq = g_scan_seq;
        DddSession *my_sess = ddd_session_create();
        g_active_sess = my_sess;
        LeaveCriticalSection(&g_lock);

        ScanJob *job = (ScanJob *)calloc(1, sizeof(ScanJob));
        if (job && my_sess) {
            job->seq = my_seq;
            job->sess = my_sess;
            job->path = app_strdup(path);
            job->traversal = app_strdup(trav);
            job->algorithm = app_strdup(algo);
            job->min_size = min_sz;
            job->exts = app_strdup(exts);
            uintptr_t th = _beginthreadex(NULL, 0, scan_worker_proc, job, 0, NULL);
            if (th) CloseHandle((HANDLE)th);
            else {
                ddd_session_destroy(my_sess);
                free(job->path); free(job->traversal); free(job->algorithm); free(job->exts); free(job);
            }
        }
        resp = app_strdup("null");
    } else if (strcmp(method, "stop_scan") == 0) {
        EnterCriticalSection(&g_lock);
        g_scan_seq++;
        if (g_active_sess) ddd_session_request_stop(g_active_sess);
        LeaveCriticalSection(&g_lock);
        resp = app_strdup("{\"ok\":true}");
    } else if (strcmp(method, "reset_scan") == 0) {
        EnterCriticalSection(&g_lock);
        g_scan_seq++;
        if (g_active_sess) ddd_session_request_stop(g_active_sess);
        if (g_last_sess && g_last_sess != g_active_sess) ddd_session_destroy(g_last_sess);
        g_last_sess = NULL;
        clear_staged_locked();
        LeaveCriticalSection(&g_lock);
        resp = app_strdup("{\"ok\":true}");
    } else if (strcmp(method, "open_file") == 0) {
        const char *p = (argc >= 1 && args->items[0].type == JV_STR) ? args->items[0].sval : "";
        wchar_t *wp = utf8_to_wide_dup(p);
        DWORD attr = wp ? GetFileAttributesW(wp) : INVALID_FILE_ATTRIBUTES;
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            resp = json_ok_or_err(0, "File not found");
        } else {
            HINSTANCE hi = ShellExecuteW(NULL, L"open", wp, NULL, NULL, SW_SHOWNORMAL);
            resp = ((INT_PTR)hi > 32) ? app_strdup("{\"ok\":true}") : json_ok_or_err(0, "Cannot open file");
        }
        free(wp);
    } else if (strcmp(method, "reveal_in_explorer") == 0) {
        const char *p = (argc >= 1 && args->items[0].type == JV_STR) ? args->items[0].sval : "";
        wchar_t *wp = utf8_to_wide_dup(p);
        DWORD attr = wp ? GetFileAttributesW(wp) : INVALID_FILE_ATTRIBUTES;
        if (attr == INVALID_FILE_ATTRIBUTES) {
            resp = json_ok_or_err(0, "File not found");
        } else {
            HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
            PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(wp);
            if (pidl) {
                SHOpenFolderAndSelectItems(pidl, 0, NULL, 0);
                ILFree(pidl);
                resp = app_strdup("{\"ok\":true}");
            } else {
                resp = json_ok_or_err(0, "Cannot open Explorer");
            }
            if (SUCCEEDED(hrInit)) CoUninitialize();
        }
        free(wp);
    } else if (strcmp(method, "stage_delete") == 0) {
        DddStrBuf psb;
        sb_init(&psb, 256);
        EnterCriticalSection(&g_lock);
        clear_staged_locked();
        if (argc >= 1) {
            const JvVal *arg0 = &args->items[0];
            size_t n = (arg0->type == JV_ARR) ? arg0->count : ((arg0->type == JV_STR) ? 1 : 0);
            if (n > 0) g_staged = (char **)calloc(n, sizeof(char *));
            for (size_t i = 0; i < n && g_staged; i++) {
                const JvVal *it = (arg0->type == JV_ARR) ? &arg0->items[i] : arg0;
                if (it->type != JV_STR || !it->sval) continue;
                wchar_t *wp = utf8_to_wide_dup(it->sval);
                DWORD attr = wp ? GetFileAttributesW(wp) : INVALID_FILE_ATTRIBUTES;
                free(wp);
                if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
                    g_staged[g_staged_cnt++] = app_strdup(it->sval);
                    if (g_staged_cnt > 1) sb_append(&psb, ",");
                    sb_append_json_str(&psb, it->sval);
                }
            }
        }
        size_t cnt = g_staged_cnt;
        LeaveCriticalSection(&g_lock);
        if (cnt == 0) {
            sb_free(&psb);
            resp = json_ok_or_err(0, "No valid files found");
        } else {
            DddStrBuf out;
            sb_init(&out, 320);
            sb_appendf(&out, "{\"ok\":true,\"count\":%zu,\"paths\":[", cnt);
            if (psb.len > 0 && psb.data) sb_append_n(&out, psb.data, psb.len);
            sb_append(&out, "]}");
            sb_free(&psb);
            resp = sb_detach(&out);
        }
    } else if (strcmp(method, "confirm_delete") == 0) {
        EnterCriticalSection(&g_lock);
        char **local = g_staged;
        size_t cnt = g_staged_cnt;
        g_staged = NULL;
        g_staged_cnt = 0;
        LeaveCriticalSection(&g_lock);
        if (!local || cnt == 0) {
            resp = json_ok_or_err(0, "No file staged");
        } else {
            resp = ddd_delete_paths_json((const char *const *)local, cnt);
            for (size_t i = 0; i < cnt; i++) free(local[i]);
            free(local);
        }
    } else if (strcmp(method, "cancel_delete") == 0) {
        EnterCriticalSection(&g_lock);
        clear_staged_locked();
        LeaveCriticalSection(&g_lock);
        resp = app_strdup("null");
    } else if (strcmp(method, "delete_all_duplicates") == 0) {
        EnterCriticalSection(&g_lock);
        resp = g_last_sess ? ddd_session_delete_all_json(g_last_sess)
                           : json_ok_or_err(0, "No scan results available");
        LeaveCriticalSection(&g_lock);
    } else if (strcmp(method, "export_report") == 0) {
        const char *fmt = (argc >= 1 && args->items[0].type == JV_STR) ? args->items[0].sval : "json";
        EnterCriticalSection(&g_lock);
        DddSession *sess = g_last_sess;
        LeaveCriticalSection(&g_lock);
        if (!sess) {
            resp = json_ok_or_err(0, "No scan results available");
        } else {
            char *save_path = win32_save_report_dialog(fmt);
            if (!save_path) {
                resp = json_ok_or_err(0, "Cancelled");
            } else {
                char err_buf[512] = {0};
                EnterCriticalSection(&g_lock);
                int rc = ddd_session_export(g_last_sess, save_path, fmt, 0, err_buf, sizeof(err_buf));
                LeaveCriticalSection(&g_lock);
                if (rc != 0) {
                    resp = json_ok_or_err(0, err_buf[0] ? err_buf : "Export failed");
                } else {
                    DddStrBuf sb;
                    sb_init(&sb, 256);
                    sb_append(&sb, "{\"ok\":true,\"path\":");
                    sb_append_json_str(&sb, save_path);
                    sb_append(&sb, "}");
                    resp = sb_detach(&sb);
                }
                free(save_path);
            }
        }
    } else {
        resp = json_ok_or_err(0, "Unknown API method");
    }

    jv_free(&root);
    return resp ? resp : app_strdup("null");
}

/* ────────────────────── HTTP / SSE Server ─────────────────────────── */

static int send_all(SOCKET s, const char *buf, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(s, buf + sent, len - sent, 0);
        if (n <= 0) return -1;
        sent += n;
    }
    return 0;
}

static void send_http(SOCKET s, int code, const char *status, const char *ctype, const char *body, size_t len) {
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
                        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                        code, status, ctype, len);
    send_all(s, hdr, hlen);
    if (body && len > 0) send_all(s, body, (int)len);
}

static void extract_header(const char *headers, const char *name, char *out, size_t out_sz) {
    out[0] = '\0';
    size_t nlen = strlen(name);
    const char *p = headers;
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        if (!eol) break;
        if ((size_t)(eol - p) > nlen + 1 && _strnicmp(p, name, nlen) == 0 && p[nlen] == ':') {
            const char *val = p + nlen + 1;
            while (val < eol && (*val == ' ' || *val == '\t')) val++;
            size_t vlen = (size_t)(eol - val);
            if (vlen >= out_sz) vlen = out_sz - 1;
            memcpy(out, val, vlen);
            out[vlen] = '\0';
            return;
        }
        p = eol + 2;
    }
}

static char *load_embedded_res(int res_id, size_t *out_len) {
    HRSRC hr = FindResourceW(NULL, MAKEINTRESOURCEW(res_id), (LPCWSTR)RT_RCDATA);
    if (!hr) return NULL;
    DWORD sz = SizeofResource(NULL, hr);
    HGLOBAL hg = LoadResource(NULL, hr);
    if (!hg || sz == 0) return NULL;
    const void *rawp = LockResource(hg);
    if (!rawp) return NULL;
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) return NULL;
    memcpy(buf, rawp, (size_t)sz);
    buf[sz] = '\0';
    if (out_len) *out_len = (size_t)sz;
    return buf;
}

static char *read_file_bytes_w(const wchar_t *wpath, size_t *out_len) {
    FILE *fp = _wfopen(wpath, L"rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0) { fclose(fp); return NULL; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

static unsigned __stdcall client_worker_proc(void *arg) {
    SOCKET s = (SOCKET)(uintptr_t)arg;

    size_t cap = 8192, len = 0;
    char *req = (char *)malloc(cap);
    if (!req) { closesocket(s); return 0; }

    char *hdr_end = NULL;
    while (!hdr_end) {
        if (len + 1024 >= cap) {
            if (cap >= 1048576) { free(req); closesocket(s); return 0; }
            cap *= 2;
            char *nr = (char *)realloc(req, cap);
            if (!nr) { free(req); closesocket(s); return 0; }
            req = nr;
        }
        int n = recv(s, req + len, (int)(cap - len - 1), 0);
        if (n <= 0) { free(req); closesocket(s); return 0; }
        len += (size_t)n;
        req[len] = '\0';
        hdr_end = strstr(req, "\r\n\r\n");
    }

    size_t hdr_len = (size_t)(hdr_end - req);
    char *headers = (char *)malloc(hdr_len + 3);
    memcpy(headers, req, hdr_len);
    memcpy(headers + hdr_len, "\r\n", 3);

    char clen_str[32];
    extract_header(headers, "Content-Length", clen_str, sizeof(clen_str));
    size_t content_len = clen_str[0] ? (size_t)strtoull(clen_str, NULL, 10) : 0;
    if (content_len > 4194304) {
        send_http(s, 413, "Payload Too Large", "text/plain", "Too large", 9);
        free(headers); free(req); closesocket(s); return 0;
    }

    size_t body_offset = hdr_len + 4;
    while (len - body_offset < content_len) {
        if (body_offset + content_len + 1 > cap) {
            cap = body_offset + content_len + 1;
            char *nr = (char *)realloc(req, cap);
            if (!nr) { free(headers); free(req); closesocket(s); return 0; }
            req = nr;
        }
        int n = recv(s, req + len, (int)(body_offset + content_len - len), 0);
        if (n <= 0) break;
        len += (size_t)n;
        req[len] = '\0';
    }

    char http_method[16] = {0}, path[512] = {0};
    sscanf(req, "%15s %511s", http_method, path);

    if (strcmp(http_method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
        size_t hsz = 0;
        char *html = load_embedded_res(101, &hsz);
        if (!html && g_gui_dir[0]) {
            wchar_t html_path[MAX_PATH];
            _snwprintf(html_path, MAX_PATH, L"%ls\\index.html", g_gui_dir);
            html = read_file_bytes_w(html_path, &hsz);
        }
        if (!html) {
            send_http(s, 404, "Not Found", "text/plain", "GUI/index.html missing", 22);
        } else {
            const char *head_close = strstr(html, "</head>");
            DddStrBuf out;
            sb_init(&out, hsz + 128);
            if (head_close) {
                sb_append_n(&out, html, (size_t)(head_close - html));
                sb_appendf(&out, "<meta name=\"ddd-token\" content=\"%s\" />\n", g_token);
                sb_append(&out, head_close);
            } else {
                sb_append_n(&out, html, hsz);
            }
            char *injected = sb_detach(&out);
            send_http(s, 200, "OK", "text/html; charset=utf-8", injected, strlen(injected));
            free(injected);
            free(html);
        }
    } else if (strcmp(http_method, "GET") == 0 && strncmp(path, "/assets/", 8) == 0) {
        const char *fname = path + 8;
        const wchar_t *wname = NULL;
        const char *ctype = "application/octet-stream";
        int res_id = 0;
        if (strcmp(fname, "favicon.svg") == 0) { wname = L"favicon.svg"; ctype = "image/svg+xml"; res_id = 102; }
        else if (strcmp(fname, "favicon.ico") == 0) { wname = L"favicon.ico"; ctype = "image/x-icon"; res_id = 103; }
        else if (strcmp(fname, "favicon-32.png") == 0) { wname = L"favicon-32.png"; ctype = "image/png"; res_id = 104; }
        else if (strcmp(fname, "apple-icon.png") == 0) { wname = L"apple-icon.png"; ctype = "image/png"; res_id = 105; }

        if (!wname) {
            send_http(s, 404, "Not Found", "text/plain", "Not found", 9);
        } else {
            size_t asz = 0;
            char *adata = load_embedded_res(res_id, &asz);
            if (!adata && g_gui_dir[0]) {
                wchar_t apath[MAX_PATH];
                _snwprintf(apath, MAX_PATH, L"%ls\\assets\\%ls", g_gui_dir, wname);
                adata = read_file_bytes_w(apath, &asz);
            }
            if (!adata) send_http(s, 404, "Not Found", "text/plain", "Missing asset", 13);
            else { send_http(s, 200, "OK", ctype, adata, asz); free(adata); }
        }
    } else if (strcmp(http_method, "GET") == 0 && strncmp(path, "/api/events", 11) == 0) {
        const char *q = strstr(path, "token=");
        if (!q || strcmp(q + 6, g_token) != 0) {
            send_http(s, 403, "Forbidden", "text/plain", "Forbidden", 9);
        } else {
            const char *sse_hdr =
                "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                "Cache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n";
            if (send_all(s, sse_hdr, (int)strlen(sse_hdr)) == 0) {
                SseClient me = { NULL, NULL, NULL };
                EnterCriticalSection(&g_lock);
                me.next = g_sse_list;
                g_sse_list = &me;
                LeaveCriticalSection(&g_lock);

                InterlockedIncrement(&g_sse_clients);
                InterlockedExchange(&g_sse_ever_connected, 1);
                while (g_running) {
                    EnterCriticalSection(&g_lock);
                    while (g_running && !me.head) {
                        SleepConditionVariableCS(&g_ev_cv, &g_lock, 1000);
                    }
                    SseEventNode *batch = me.head;
                    me.head = NULL;
                    me.tail = NULL;
                    LeaveCriticalSection(&g_lock);

                    if (!batch && g_running) {
                        if (send_all(s, ": keepalive\n\n", 13) != 0) break;
                        continue;
                    }
                    int broke = 0;
                    while (batch) {
                        SseEventNode *next = batch->next;
                        if (!broke) {
                            DddStrBuf line;
                            sb_init(&line, strlen(batch->json_payload) + 16);
                            sb_append(&line, "data: ");
                            sb_append(&line, batch->json_payload);
                            sb_append(&line, "\n\n");
                            char *sline = sb_detach(&line);
                            if (!sline || send_all(s, sline, (int)strlen(sline)) != 0) broke = 1;
                            free(sline);
                        }
                        free(batch->json_payload);
                        free(batch);
                        batch = next;
                    }
                    if (broke) break;
                }

                EnterCriticalSection(&g_lock);
                SseClient **pp = &g_sse_list;
                while (*pp && *pp != &me) pp = &((*pp)->next);
                if (*pp == &me) *pp = me.next;
                SseEventNode *rem = me.head;
                me.head = NULL;
                me.tail = NULL;
                LeaveCriticalSection(&g_lock);
                while (rem) {
                    SseEventNode *nxt = rem->next;
                    free(rem->json_payload);
                    free(rem);
                    rem = nxt;
                }
                InterlockedDecrement(&g_sse_clients);
            }
        }
    } else if (strcmp(http_method, "POST") == 0 && strncmp(path, "/api/", 5) == 0) {
        char tok_hdr[64];
        extract_header(headers, "X-DDD-Token", tok_hdr, sizeof(tok_hdr));
        if (strcmp(tok_hdr, g_token) != 0) {
            send_http(s, 403, "Forbidden", "application/json", "{\"error\":\"Forbidden\"}", 21);
        } else {
            const char *api_method = path + 5;
            const char *body = req + body_offset;
            char *json_resp = dispatch_api(api_method, body);
            send_http(s, 200, "OK", "application/json; charset=utf-8", json_resp, strlen(json_resp));
            free(json_resp);
        }
    } else {
        send_http(s, 404, "Not Found", "text/plain", "Not found", 9);
    }

    free(headers);
    free(req);
    closesocket(s);
    return 0;
}

static unsigned __stdcall server_accept_proc(void *arg) {
    (void)arg;
    while (g_running) {
        SOCKET c = accept(g_listen_sock, NULL, NULL);
        if (c == INVALID_SOCKET) break;
        uintptr_t th = _beginthreadex(NULL, 0, client_worker_proc, (void *)(uintptr_t)c, 0, NULL);
        if (th) CloseHandle((HANDLE)th);
        else closesocket(c);
    }
    return 0;
}

/* ────────────────────── Locator & Browser Launch ─────────────────── */

static int resolve_gui_dir(void) {
    wchar_t exe_path[MAX_PATH];
    GetModuleFileNameW(NULL, exe_path, MAX_PATH);
    wchar_t *slash = wcsrchr(exe_path, L'\\');
    if (slash) *slash = L'\0';

    const wchar_t *sub_candidates[] = {
        L"GUI",
        L"CODE\\GUI",
        L"."
    };
    for (int i = 0; i < 3; i++) {
        wchar_t test_html[MAX_PATH];
        if (wcscmp(sub_candidates[i], L".") == 0)
            _snwprintf(test_html, MAX_PATH, L"%ls\\index.html", exe_path);
        else
            _snwprintf(test_html, MAX_PATH, L"%ls\\%ls\\index.html", exe_path, sub_candidates[i]);
        if (GetFileAttributesW(test_html) != INVALID_FILE_ATTRIBUTES) {
            if (wcscmp(sub_candidates[i], L".") == 0)
                _snwprintf(g_gui_dir, MAX_PATH, L"%ls", exe_path);
            else
                _snwprintf(g_gui_dir, MAX_PATH, L"%ls\\%ls", exe_path, sub_candidates[i]);
            return 0;
        }
    }
    return -1;
}

static int find_app_browser(wchar_t *out, size_t out_sz) {
    const wchar_t *candidates[] = {
        L"C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
        L"C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe",
        L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe",
        L"C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe",
    };
    for (int i = 0; i < 4; i++) {
        if (GetFileAttributesW(candidates[i]) != INVALID_FILE_ATTRIBUTES) {
            _snwprintf(out, out_sz, L"%ls", candidates[i]);
            return 0;
        }
    }
    return -1;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int nCmdShow) {
    (void)hInst; (void)hPrev; (void)cmdLine; (void)nCmdShow;

    InitializeCriticalSection(&g_lock);
    InitializeConditionVariable(&g_ev_cv);

    if (!FindResourceW(NULL, MAKEINTRESOURCEW(101), (LPCWSTR)RT_RCDATA) && resolve_gui_dir() != 0) {
        MessageBoxW(NULL, L"Could not locate GUI\\index.html.", L"DDD_UI Error", MB_ICONERROR);
        return 1;
    }
    (void)resolve_gui_dir();

    uint8_t rnd[16] = {0};
    BCryptGenRandom(NULL, rnd, sizeof(rnd), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    for (int i = 0; i < 16; i++) snprintf(g_token + i * 2, 3, "%02x", rnd[i]);

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        MessageBoxW(NULL, L"Failed to initialize Windows Sockets.", L"DDD Error", MB_ICONERROR);
        return 1;
    }

    g_listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(g_listen_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(g_listen_sock, 16) != 0) {
        MessageBoxW(NULL, L"Failed to start local GUI server.", L"DDD Error", MB_ICONERROR);
        closesocket(g_listen_sock);
        WSACleanup();
        return 1;
    }

    int alen = sizeof(addr);
    getsockname(g_listen_sock, (struct sockaddr *)&addr, &alen);
    g_port = ntohs(addr.sin_port);

    uintptr_t srv_th = _beginthreadex(NULL, 0, server_accept_proc, NULL, 0, NULL);

    wchar_t browser[MAX_PATH] = {0};
    wchar_t url[128];
    _snwprintf(url, 128, L"http://127.0.0.1:%hu/", g_port);

    if (find_app_browser(browser, MAX_PATH) == 0) {
        wchar_t local_app[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"LOCALAPPDATA", local_app, MAX_PATH);
        if (!local_app[0]) GetTempPathW(MAX_PATH, local_app);

        wchar_t prof_dir[MAX_PATH];
        _snwprintf(prof_dir, MAX_PATH, L"%ls\\DDD_WebProfile", local_app);

        wchar_t cmd[1024];
        _snwprintf(cmd, 1024,
                   L"\"%ls\" --app=%ls --user-data-dir=\"%ls\" --window-size=1280,800 --no-first-run --disable-features=msEdgeAccountConsistency",
                   browser, url, prof_dir);

        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        memset(&pi, 0, sizeof(pi));
        if (CreateProcessW(browser, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, INFINITE);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
    } else {
        ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
    }

    /* If browser delegated to an existing profile, keep alive until SSE clients disconnect */
    if (g_sse_clients > 0 || !g_sse_ever_connected) {
        DWORD start_ms = GetTickCount();
        while (!g_sse_ever_connected && GetTickCount() - start_ms < 5000) Sleep(100);
        int idle_ticks = 0;
        while (g_sse_ever_connected && idle_ticks < 20) {
            if (g_sse_clients > 0) idle_ticks = 0;
            else idle_ticks++;
            Sleep(100);
        }
    }

    EnterCriticalSection(&g_lock);
    g_running = 0;
    if (g_active_sess) ddd_session_request_stop(g_active_sess);
    WakeAllConditionVariable(&g_ev_cv);
    LeaveCriticalSection(&g_lock);

    closesocket(g_listen_sock);
    if (srv_th) {
        WaitForSingleObject((HANDLE)srv_th, 2000);
        CloseHandle((HANDLE)srv_th);
    }
    if (g_last_sess && g_last_sess != g_active_sess) ddd_session_destroy(g_last_sess);
    clear_staged_locked();
    DeleteCriticalSection(&g_lock);
    WSACleanup();
    return 0;
}
