# Duplicate File Detection System — Desktop GUI (C-Backed)

Desktop graphical interface built with **`pywebview` (`EdgeChromium`)**, **`gui.html`**, and the compiled **C11 backend library (`libddd.dll`)** from `../c_src/`.

## Architecture

- **UI Layer (`gui.html`):** Monochrome Dark/Light UI with Neumorphic theme switch, real-time 4-phase progress bars, live incrementing KPI/Bloom telemetry, lazy-expanded & scroll-chunked duplicate group tree, staging checkboxes, and modal safety confirmations.
- **UI Bridge (`gui.py`):** Thin `pywebview` window shell and native `create_file_dialog` handler calling `libddd.dll` via `ctypes` (`ddd_session_create`, `ddd_session_scan_json_live`, `ddd_session_request_stop`, `ddd_session_export`, `ddd_session_destroy`).
- **Native C Engine (`libddd.dll` ← `../c_src/`):** All directory traversal (BFS/DFS), Hash Table grouping, Bloom Filter diagnostics, Directory Trie, SHA-256/MD5/SHA-1 hashing, MergeSort ranking, Max-Heap Top-K extraction, and TXT/JSON/CSV report generation execute in native C.

## Folder Structure

```
GUI/
├── gui.py           # pywebview UI shell & ctypes bridge to libddd.dll
├── gui.html         # Desktop HTML5/CSS3/JS interface
├── libddd.dll       # Compiled C11 duplicate detection engine
├── run_gui.bat      # 1-click GUI launcher
├── requirements.txt # Python UI dependency (pywebview >= 5.0)
├── README.md        # This documentation
├── logo/            # Brand SVG/HTML assets
└── reports/         # Sample generated reports (.txt, .json, .csv)
```

## How to Run

### 1-Click Launch
```powershell
run_gui.bat
```

### From Terminal
```powershell
python -m pip install -r requirements.txt
python gui.py
```

If `libddd.dll` is missing, rebuild it from `CODE\`:
```powershell
cd ..
build.bat
```

## Build & Verify Engine Tests

```powershell
cd ..
build.bat
.\test_c.exe
```
