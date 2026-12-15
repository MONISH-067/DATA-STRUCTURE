# Datastructure Duplicate file Detection system (DDD)

A **native C11 multi-phase duplicate file detection application** with two standalone 1-click desktop executables (no Python or external DLLs required):
- **`DDD_UI.exe`** — Single-file compiled C application embedding the **Neumorphic HTML/CSS/JS UI** (`GUI/index.html` + `GUI/assets/*`) powered by the native C engine (`SRC/app_ui.c`).
- **`DDD.exe`** — Single-file browser-free native Win32/GDI desktop application (`SRC/app.c`) with zero browser or runtime dependencies.

---

## Folder Structure (`CAPSTONE PROJECT\CODE\`)

```
CODE/
├── DDD.exe            # Single-file native Win32 C app (zero browser/Python dependency)
├── DDD_UI.exe         # Single-file Neumorphic HTML UI + compiled C engine (zero Python dependency)
├── README.md          # Project guide
├── build.bat          # MinGW GCC build script (-O3 -Wall -Wextra)
├── CMakeLists.txt     # Cross-platform CMake build file
├── CLI/               # Native CLI executable (cli.exe, run.bat, reports/, legacy/)
├── GUI/               # Neumorphic UI source (index.html, app.py pywebview launcher, engine.dll, assets/, run.bat)
├── SRC/               # Pure C11 source files (hash_table, bloom, trie, heap, sort, hash, walk, detect, report, buf, api, cli, app, app_ui, test, tests.exe)
├── DOCS/              # Capstone engineering report, specs, plans, and brand kit
└── TEST/              # Sample corpus (32 files, 7 duplicate groups)
```

---

## Quick Start

### 1. Desktop App — Single Click (Zero Installs Needed)
- Double-click **`DDD_UI.exe`** to open the **Neumorphic HTML UI** backed directly by the compiled C engine.
- Or double-click **`DDD.exe`** to open the pure native **Win32 C UI** (works even on minimal Windows systems without Edge/Chrome).
- Both single executables can be copied anywhere independently and include live incrementing scan counters, instant **Stop** cancellation, automatic reset-to-zero on folder change, native Windows folder/save dialogs, safe duplicate staging, and TXT/JSON/CSV exports.

### 2. Optional Python `pywebview` UI (`GUI\app.py`)
```powershell
cd GUI
python -m pip install -r requirements.txt
python app.py
```

### 3. Command-Line Tool (`CLI\cli.exe`)
```powershell
# Double-click CLI\run.bat or run directly:
.\CLI\cli.exe TEST --show-bloom-stats

# BFS traversal, top 10 groups, export JSON:
.\CLI\cli.exe "C:\Path\To\Folder" --traversal bfs --top 10 --export report.json --format json
```

### 4. Build & Run C Tests (`build.bat`)
Requires MinGW-w64 `gcc` and `windres`:
```powershell
build.bat
.\SRC\tests.exe
```
