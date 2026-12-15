# Datastructure Duplicate file Detection system (DDD) — DSA Capstone Project

This project implements a high-performance multi-phase duplicate file detection and safe cleanup platform powered by a **native C11 engine (`c_src/`)** and an **EdgeChromium `pywebview` desktop UI (`GUI/`)**:
- **Data Structures (Pure C):** Separate Chaining Hash Table (`hash_table.c`), Bloom Filter with MD5 double hashing (`bloom_filter.c`), Directory Trie (`trie.c`), Binary Min/Max-Heap (`heap.c`)
- **Algorithms (Pure C):** BFS / DFS Directory Traversal (`walker.c`), Two-Phase Cryptographic Hashing — 4 KB Quick Hash + Full SHA-256 / MD5 / SHA-1 (`hashing.c`), Stable Merge Sort & Median-of-Three Quick Sort (`sorting.c`)
- **Safety Engine:** Checkbox multi-file staging, 1-click batch cleanup with danger confirmation modal, immutable original (`paths[0]`) protection
- **User Interface:** High-fidelity Neumorphic Dark/Light theme (`GUI/gui.html`) with live incrementing scan counters, instant stop/reset handling, and lazy virtualized tree navigation

---

## Directory Organization

```
CODE/
├── c_src/             # Native C11 backend engine & unit tests
│   ├── hash_table.c/h # DJB2 separate-chaining hash table (auto-resize > 0.75)
│   ├── bloom_filter.c/h # Optimal bit-array Bloom filter + MD5 double hashing
│   ├── trie.c/h       # Directory prefix tree
│   ├── heap.c/h       # Binary Min/Max-Heap & Floyd O(n) heapify + Top-K
│   ├── sorting.c/h    # Merge Sort & Quick Sort (median-of-three)
│   ├── hashing.c/h    # Pure-C SHA-256, MD5, SHA-1 (4 KB quick + 64 KB full)
│   ├── walker.c/h     # BFS queue & DFS recursive Win32/POSIX walker
│   ├── detector.c/h   # 5-phase pipeline orchestrator + throttled live progress
│   ├── report.c/h     # TXT / JSON / RFC 4180 CSV report generator
│   ├── strbuf.c/h     # Bounded growable string/JSON/CSV buffer
│   ├── c_api.c/h      # Shared library (libddd.dll) exports with stop & progress callbacks
│   ├── main.c         # Standalone native CLI executable (ddd.exe)
│   └── test_c.c       # C unit & integration test suite (test_c.exe)
├── GUI/               # Desktop GUI shell (pywebview + gui.html + libddd.dll)
├── CLI/               # Compiled C CLI binary (ddd.exe) & run_cli.bat
├── TEST/              # Sample duplicate corpus for verification
├── DOCUMENTATION/     # Reports, design specs, and brand/logo assets
├── build.bat          # MinGW-GCC (-O3 -Wall -Wextra) build & binary sync script
├── CMakeLists.txt     # Cross-platform CMake build configuration
├── ddd.exe            # Compiled standalone C CLI executable
├── libddd.dll         # Compiled C engine shared library
├── test_c.exe         # Compiled C test runner (8/8 suites passing)
├── run_c.bat          # Interactive C launcher menu (GUI / CLI / Tests / Rebuild)
├── run_gui.bat        # 1-click desktop GUI launcher
├── run_cli.bat        # 1-click CLI launcher
└── README.md          # Project documentation
```

---

## 1. Building from C Source (`build.bat` / `CMakeLists.txt`)

Requires GCC (MinGW-w64) or CMake:

```powershell
# Compile ddd.exe, libddd.dll, and test_c.exe (-O3 -Wall -Wextra)
build.bat

# Run C unit and integration tests (8/8 passing)
.\test_c.exe
```

---

## 2. GUI Application (`GUI/`)

Interactive desktop interface backed by `libddd.dll` via `ctypes`:
- Dark/Light theme with Neumorphic toggle switch
- Real-time incrementing phase & KPI telemetry (`Files Scanned`, `Duplicates`, `Groups`, `Wasted Space`, `Bloom Filter Stats`)
- Instant scan cancellation (`Stop`) and automatic reset-to-zero when changing folders
- Lazy-expanded, scroll-chunked duplicate treeview with search & in-place staging
- Native folder/save dialogs and TXT / JSON / CSV report exporter

```powershell
# 1-click launch from CODE\:
run_gui.bat

# Or using Python UI launcher (requires pywebview >= 5.0):
cd GUI
python -m pip install -r requirements.txt
python gui.py
```

---

## 3. Native CLI Application (`ddd.exe` / `CLI/`)

Zero runtime dependencies (standalone compiled C binary):

```powershell
# Interactive all-in-one menu (GUI / CLI / Tests / Build):
run_c.bat

# Scan a folder directly:
.\ddd.exe TEST --show-bloom-stats

# BFS traversal, top 10 space-wasters, export JSON:
.\ddd.exe "C:\Path\To\Scan" --traversal bfs --top 10 --export report.json --format json
```

---

## 4. Documentation (`DOCUMENTATION/`)

- `capstone-report.md`: Engineering report covering the C11 data structures, 5-phase pipeline, complexity analysis, and verification metrics
- `brand/`: Brand guidelines, Concept B "Layered Cascade" logo SVG suite, presentation board, and exports
- `specs/` & `plans/`: Architectural UI redesign specifications and implementation plans
