"""
Duplicate File Detection System — pywebview GUI Launcher
=========================================================
Launches a native OS window (Chromium webview) rendering gui.html.
Python exposes an `Api` class to JavaScript via window.pywebview.api.
Events are pushed from Python to JS via window.evaluate_js().

Run with:  python gui.py
"""

from __future__ import annotations

import ctypes
import json
import os
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog
from typing import Optional

_HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, _HERE)

try:
    import webview  # pywebview >= 5
except ImportError:
    print("[ERROR] pywebview is not installed. Run: python -m pip install pywebview")
    sys.exit(1)


def _load_c_engine() -> ctypes.CDLL:
    candidates = [
        os.path.join(_HERE, "engine.dll"),
        os.path.join(_HERE, "libddd.dll"),
        os.path.join(os.path.dirname(_HERE), "engine.dll"),
    ]
    for candidate in candidates:
        if os.path.exists(candidate):
            lib = ctypes.CDLL(candidate)
            break
    else:
        raise FileNotFoundError(
            "Compiled C engine engine.dll not found. Run build.bat to compile it."
        )

    lib.ddd_session_create.argtypes = []
    lib.ddd_session_create.restype = ctypes.c_void_p

    lib.ddd_session_request_stop.argtypes = [ctypes.c_void_p]
    lib.ddd_session_request_stop.restype = None

    lib.ddd_session_destroy.argtypes = [ctypes.c_void_p]
    lib.ddd_session_destroy.restype = None

    lib.ddd_session_scan_json.argtypes = [
        ctypes.c_void_p,  # sess
        ctypes.c_char_p,  # root_dir
        ctypes.c_char_p,  # traversal
        ctypes.c_char_p,  # algorithm
        ctypes.c_uint64,  # min_size
        ctypes.c_int64,   # max_size
        ctypes.c_char_p,  # include_exts
        ctypes.c_char_p,  # exclude_exts
        ctypes.c_int,     # follow_symlinks
        ctypes.c_void_p,  # phase_cb
        ctypes.c_void_p,  # user_data
        ctypes.c_char_p,  # err_buf
        ctypes.c_int,     # err_buf_len
    ]
    lib.ddd_session_scan_json.restype = ctypes.c_void_p

    lib.ddd_session_scan_json_live.argtypes = [
        ctypes.c_void_p,  # sess
        ctypes.c_char_p,  # root_dir
        ctypes.c_char_p,  # traversal
        ctypes.c_char_p,  # algorithm
        ctypes.c_uint64,  # min_size
        ctypes.c_int64,   # max_size
        ctypes.c_char_p,  # include_exts
        ctypes.c_char_p,  # exclude_exts
        ctypes.c_int,     # follow_symlinks
        ctypes.c_void_p,  # phase_cb
        ctypes.c_void_p,  # progress_cb
        ctypes.c_void_p,  # user_data
        ctypes.c_char_p,  # err_buf
        ctypes.c_int,     # err_buf_len
    ]
    lib.ddd_session_scan_json_live.restype = ctypes.c_void_p

    lib.ddd_session_export.argtypes = [
        ctypes.c_void_p,
        ctypes.c_char_p,
        ctypes.c_char_p,
        ctypes.c_size_t,
        ctypes.c_char_p,
        ctypes.c_int,
    ]
    lib.ddd_session_export.restype = ctypes.c_int

    lib.ddd_free_str.argtypes = [ctypes.c_void_p]
    lib.ddd_free_str.restype = None
    return lib


_PHASE_CB_TYPE = ctypes.CFUNCTYPE(
    None, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint64, ctypes.c_void_p
)
_PROGRESS_CB_TYPE = ctypes.CFUNCTYPE(None, ctypes.c_char_p, ctypes.c_void_p)
_C_LIB = _load_c_engine()


# ─────────────────────────────────────────────────────────────────────────────
# API CLASS  — All public methods callable from JS as window.pywebview.api.*
# ─────────────────────────────────────────────────────────────────────────────

class Api:
    """Bridge between JavaScript (gui.html) and compiled C engine (libddd.dll)."""

    def __init__(self):
        self._window: Optional[webview.Window] = None
        self._lock = threading.Lock()
        self._scan_thread: Optional[threading.Thread] = None
        self._scan_seq: int = 0
        self._active_session = None
        self._session = None          # holds latest completed scan session for export
        self._has_result = False
        self._last_groups: list[dict] = []
        self._pending_delete: Optional[list[str]] = None
        self._phase_cb_ref = None
        self._progress_cb_ref = None

    def __del__(self):
        with getattr(self, "_lock", threading.Lock()):
            active = getattr(self, "_active_session", None)
            sess = getattr(self, "_session", None)
            if active:
                _C_LIB.ddd_session_request_stop(active)
            if sess and sess != active:
                _C_LIB.ddd_session_destroy(sess)
            self._session = None

    # ── window reference (set after create_window) ──────────────────────────
    def set_window(self, window: webview.Window) -> None:
        self._window = window

    # ── helper: push JS event to the webview ────────────────────────────────
    def _js(self, event_name: str, detail: dict) -> None:
        payload_js_str = json.dumps(json.dumps(detail, ensure_ascii=False))
        self._window.evaluate_js(
            f"window.dispatchEvent(new CustomEvent({json.dumps(event_name)}, {{detail: JSON.parse({payload_js_str})}}));"
        )

    # ── ping (startup verification) ─────────────────────────────────────────
    def ping(self) -> str:
        return "pong"

    # ── directory picker (native pywebview dialog, instant vs tk.Tk) ────────
    def browse_directory(self) -> str:
        """Open a native folder-picker dialog and return chosen path."""
        if self._window and hasattr(self._window, "create_file_dialog"):
            dlg_type = getattr(getattr(webview, "FileDialog", None), "FOLDER", getattr(webview, "FOLDER_DIALOG", 20))
            res = self._window.create_file_dialog(dlg_type)
            if res and len(res) > 0:
                return str(res[0])
            return ""
        root = tk.Tk()
        root.withdraw()
        root.attributes("-topmost", True)
        chosen = filedialog.askdirectory(title="Select Folder to Scan")
        root.destroy()
        return chosen or ""

    # ── scan ─────────────────────────────────────────────────────────────────
    def start_scan(
        self,
        path: str,
        traversal: str = "dfs",
        algorithm: str = "sha256",
        min_size: int = 1,
        extensions: str = "",
    ) -> None:
        """Stop any prior scan cleanly and start a fresh C detection pipeline."""
        with self._lock:
            if self._active_session:
                _C_LIB.ddd_session_request_stop(self._active_session)
            if self._session and self._session != self._active_session:
                _C_LIB.ddd_session_destroy(self._session)
            self._session = None

            self._scan_seq += 1
            my_seq = self._scan_seq
            my_sess = _C_LIB.ddd_session_create()
            self._active_session = my_sess
            self._has_result = False
            self._last_groups = []

        t = threading.Thread(
            target=self._run_scan,
            args=(my_seq, my_sess, path, traversal, algorithm, max(0, int(min_size)), extensions or ""),
            daemon=True,
        )
        self._scan_thread = t
        t.start()

    def stop_scan(self) -> dict:
        """Immediately halt the active C scan and invalidate pending events."""
        with self._lock:
            self._scan_seq += 1
            if self._active_session:
                _C_LIB.ddd_session_request_stop(self._active_session)
        return {"ok": True}

    def reset_scan(self) -> dict:
        """Stop any running scan and clear stored backend state (on folder change)."""
        with self._lock:
            self._scan_seq += 1
            if self._active_session:
                _C_LIB.ddd_session_request_stop(self._active_session)
            if self._session and self._session != self._active_session:
                _C_LIB.ddd_session_destroy(self._session)
            self._session = None
            self._has_result = False
            self._last_groups = []
            self._pending_delete = None
        return {"ok": True}

    def _run_scan(
        self,
        my_seq: int,
        my_sess,
        path: str,
        traversal: str,
        algorithm: str,
        min_size: int,
        extensions: str,
    ) -> None:
        """Worker — invokes libddd.dll in background thread and streams live JS events."""
        try:
            def _on_phase(phase: int, status: bytes, count: int, _ud) -> None:
                if self._scan_seq != my_seq:
                    return
                st = status.decode("utf-8", errors="replace") if status else "running"
                if self._window:
                    self._js("phase-update", {"scanId": my_seq, "phase": int(phase), "status": st, "count": int(count)})

            def _on_progress(prog_bytes: bytes, _ud) -> None:
                if self._scan_seq != my_seq or not prog_bytes:
                    return
                try:
                    p = json.loads(prog_bytes.decode("utf-8"))
                    p["scanId"] = my_seq
                    if self._window:
                        self._js("scan-progress", p)
                except Exception:
                    pass

            phase_cb = _PHASE_CB_TYPE(_on_phase)
            prog_cb = _PROGRESS_CB_TYPE(_on_progress)
            self._phase_cb_ref = phase_cb
            self._progress_cb_ref = prog_cb

            err_buf = ctypes.create_string_buffer(512)
            inc_bytes = extensions.strip().encode("utf-8") if extensions.strip() else None

            raw_ptr = _C_LIB.ddd_session_scan_json_live(
                my_sess,
                path.encode("utf-8"),
                traversal.encode("utf-8"),
                algorithm.encode("utf-8"),
                ctypes.c_uint64(min_size),
                ctypes.c_int64(-1),
                inc_bytes,
                None,
                0,
                phase_cb,
                prog_cb,
                None,
                err_buf,
                ctypes.sizeof(err_buf),
            )

            stale = False
            with self._lock:
                stale = (self._scan_seq != my_seq)
                if self._active_session == my_sess:
                    self._active_session = None

            if stale:
                if raw_ptr:
                    _C_LIB.ddd_free_str(raw_ptr)
                _C_LIB.ddd_session_destroy(my_sess)
                return

            if not raw_ptr:
                err_msg = err_buf.value.decode("utf-8", errors="replace")
                _C_LIB.ddd_session_destroy(my_sess)
                if err_msg == "Scan stopped":
                    if self._window:
                        self._js("scan-stopped", {"scanId": my_seq})
                else:
                    if self._window:
                        self._js("scan-error", {"scanId": my_seq, "message": err_msg or "Scan failed"})
                return

            try:
                raw_bytes = ctypes.cast(raw_ptr, ctypes.c_char_p).value
                data = json.loads(raw_bytes.decode("utf-8"))
            finally:
                _C_LIB.ddd_free_str(raw_ptr)

            data["elapsedSec"] = round(float(data.get("elapsedSec", 0.0)), 2)
            with self._lock:
                if self._scan_seq != my_seq:
                    _C_LIB.ddd_session_destroy(my_sess)
                    return
                if self._session and self._session != my_sess:
                    _C_LIB.ddd_session_destroy(self._session)
                self._session = my_sess
                self._last_groups = data.get("groupData", [])
                self._has_result = True

            if self._window:
                self._js("scan-complete", data)

        except Exception as exc:
            with self._lock:
                if self._active_session == my_sess:
                    self._active_session = None
            _C_LIB.ddd_session_destroy(my_sess)
            if self._scan_seq == my_seq and self._window:
                self._js("scan-error", {"scanId": my_seq, "message": str(exc)})

    # ── file actions ─────────────────────────────────────────────────────────
    def open_file(self, path: str) -> dict:
        if not os.path.exists(path):
            return {"ok": False, "error": "File not found"}
        try:
            os.startfile(path)
            return {"ok": True}
        except Exception as e:
            return {"ok": False, "error": str(e)}

    def reveal_in_explorer(self, path: str) -> dict:
        if not os.path.exists(path):
            return {"ok": False, "error": "File not found"}
        try:
            subprocess.run(["explorer", f"/select,{os.path.normpath(path)}"])
            return {"ok": True}
        except Exception as e:
            return {"ok": False, "error": str(e)}

    def stage_delete(self, paths: list[str] | str) -> dict:
        """Stage one or multiple regular files for deletion."""
        if isinstance(paths, str):
            paths = [paths]
        valid_paths = [os.path.abspath(p) for p in paths if os.path.isfile(p)]
        if not valid_paths:
            return {"ok": False, "error": "No valid files found"}
        self._pending_delete = valid_paths
        return {"ok": True, "count": len(valid_paths), "paths": valid_paths}

    def confirm_delete(self) -> dict:
        """Execute the staged deletion for all staged files."""
        paths = self._pending_delete
        if not paths:
            return {"ok": False, "error": "No file staged"}
        if isinstance(paths, str):
            paths = [paths]
        deleted = []
        errors = []
        for p in paths:
            try:
                if os.path.isfile(p):
                    os.remove(p)
                    deleted.append(p)
            except Exception as e:
                errors.append(f"{os.path.basename(p)}: {str(e)}")
        self._pending_delete = None
        if errors and not deleted:
            return {"ok": False, "error": "; ".join(errors)}
        return {"ok": True, "deleted": deleted, "errors": errors, "count": len(deleted)}

    def cancel_delete(self) -> None:
        self._pending_delete = None

    def delete_all_duplicates(self) -> dict:
        """Delete all redundant duplicate copies in the scanned directory (preserving 1 original per group)."""
        if not self._has_result or not self._last_groups:
            return {"ok": False, "error": "No scan results available"}
        to_delete = []
        for g in self._last_groups:
            gpaths = g.get("paths", [])
            if len(gpaths) > 1:
                to_delete.extend(gpaths[1:])
        if not to_delete:
            return {"ok": False, "error": "No duplicate copies found"}
        deleted = []
        errors = []
        for p in to_delete:
            try:
                if os.path.isfile(p):
                    os.remove(p)
                    deleted.append(p)
            except Exception as e:
                errors.append(f"{os.path.basename(p)}: {str(e)}")
        if errors and not deleted:
            return {"ok": False, "error": "; ".join(errors)}
        return {"ok": True, "deleted": deleted, "errors": errors, "count": len(deleted)}

    # ── export ───────────────────────────────────────────────────────────────
    def export_report(self, fmt: str = "json") -> dict:
        """Open a save-dialog and export the last scan result via C engine."""
        if not self._has_result:
            return {"ok": False, "error": "No scan results available"}

        ext_map  = {"json": ".json", "csv": ".csv", "text": ".txt"}
        type_map = {
            "json": [("JSON Report", "*.json")],
            "csv":  [("CSV Spreadsheet", "*.csv")],
            "text": [("Text Report", "*.txt")],
        }
        webview_type_map = {
            "json": ("JSON Report (*.json)",),
            "csv":  ("CSV Spreadsheet (*.csv)",),
            "text": ("Text Report (*.txt)",),
        }
        ext = ext_map.get(fmt, ".json")
        ftypes = type_map.get(fmt, type_map["json"])

        save_path = ""
        if self._window and hasattr(self._window, "create_file_dialog"):
            dlg_type = getattr(getattr(webview, "FileDialog", None), "SAVE", getattr(webview, "SAVE_DIALOG", 30))
            res = self._window.create_file_dialog(
                dlg_type,
                save_filename=f"duplicate_report{ext}",
                file_types=webview_type_map.get(fmt, ("JSON Report (*.json)",)),
            )
            if isinstance(res, (list, tuple)):
                save_path = str(res[0]) if res else ""
            elif res:
                save_path = str(res)
        else:
            root = tk.Tk()
            root.withdraw()
            root.attributes("-topmost", True)
            save_path = filedialog.asksaveasfilename(
                title="Export Duplicate Report",
                defaultextension=ext,
                filetypes=ftypes,
            )
            root.destroy()

        if not save_path:
            return {"ok": False, "error": "Cancelled"}

        err_buf = ctypes.create_string_buffer(512)
        rc = _C_LIB.ddd_session_export(
            self._session,
            save_path.encode("utf-8"),
            fmt.encode("utf-8"),
            0,
            err_buf,
            ctypes.sizeof(err_buf),
        )
        if rc != 0:
            err_msg = err_buf.value.decode("utf-8", errors="replace")
            return {"ok": False, "error": err_msg or "Export failed"}
        return {"ok": True, "path": save_path}


# ─────────────────────────────────────────────────────────────────────────────
# ENTRY POINT
# ─────────────────────────────────────────────────────────────────────────────

def launch_gui() -> None:
    gui_html = os.path.join(os.path.dirname(os.path.abspath(__file__)), "index.html")
    if not os.path.exists(gui_html):
        print(f"[ERROR] index.html not found at: {gui_html}")
        sys.exit(1)

    api = Api()
    window = webview.create_window(
        title="Datastructure Duplicate file Detection system",
        url=f"file:///{gui_html.replace(os.sep, '/')}",
        js_api=api,
        width=1280,
        height=800,
        min_size=(960, 640),
        background_color="#0F172A",
    )
    api.set_window(window)
    webview.start(debug=False)


if __name__ == "__main__":
    launch_gui()
