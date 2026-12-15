# Datastructure Duplicate file Detection system (DDD)

A **native C11 multi-phase duplicate file detection application**. Just double-click **`DDD.exe`** to open the desktop app — **no Python, compiler, or external dependencies required**.

---

## Folder Structure (`CAPSTONE PROJECT\CODE\`)

```
CODE/
├── DDD.exe            # 1-click Desktop App (double-click to run!)
├── README.md          # Project guide
├── build.bat          # MinGW GCC build script (-O3 -Wall -Wextra)
├── CMakeLists.txt     # Cross-platform CMake build file
├── CLI/               # Native CLI executable (cli.exe, run.bat, reports/, legacy/)
├── GUI/               # UI assets (index.html, engine.dll, app.py fallback, assets/, run.bat)
├── SRC/               # Pure C11 source files (hash_table, bloom, trie, heap, sort, hash, walk, detect, report, buf, api, cli, app, test)
├── DOCS/              # Capstone engineering report, specs, plans, and brand kit
└── TEST/              # Sample corpus (32 files, 7 duplicate groups)
```

Also inside `CAPSTONE PROJECT\DOCS\`:
- `report.pdf` — Capstone project report
- `slides.pptx` — Project presentation
- `writeup.pdf` — One-page technical write-up

---

## Quick Start

### 1. Desktop App (1-Click — Zero Requirements)
Double-click **`DDD.exe`** (or **`GUI\run.bat`**).
- Launches the native C Win32 GUI bridge (`SRC/app.c`) in a standalone Edge/Chrome app window using `GUI\index.html`.
- Includes live incrementing scan counters, instant **Stop** cancellation, automatic reset-to-zero on folder change, native Windows folder/save dialogs, safe duplicate staging, and TXT/JSON/CSV exports.

### 2. Command-Line Tool (`CLI\cli.exe`)
```powershell
# Interactive prompt or double-click CLI\run.bat
.\CLI\cli.exe TEST --show-bloom-stats

# BFS traversal, top 10 groups, export JSON
.\CLI\cli.exe "C:\Path\To\Folder" --traversal bfs --top 10 --export report.json --format json
```

### 3. Build & Run C Tests (`build.bat`)
Requires MinGW-w64 `gcc` and `windres`:
```powershell
build.bat
.\SRC\tests.exe
```
