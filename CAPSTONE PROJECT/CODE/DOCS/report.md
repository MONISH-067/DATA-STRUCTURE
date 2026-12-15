# 🔍 Duplicate File Detection System — DSA Capstone Engineering Report

> [!IMPORTANT]
> Core engine and **single-file browser-free native Win32 GUI (`DDD.exe`, `700,410` bytes)** implemented in **pure C11** (`SRC/`, compiled with `gcc -O3 -Wall -Wextra -static -mwindows`).
> Double-click **`DDD.exe`** on any Windows 10/11 PC (zero Python, zero Edge/Chrome, zero external DLLs needed) or run **`CLI/cli.exe`** from terminal.
> **8/8 C test suites passing** · Zero-missed brute-force byte-for-byte parity verified · TXT / JSON / CSV reports.

---

## Project Overview

A **multi-phase duplicate file detection system** that scans a directory tree and identifies exact duplicate files using classic data structures and algorithms written in C. Each phase progressively eliminates non-duplicate candidates to minimize expensive disk I/O while streaming live progress updates to the UI.

---

## Data Structures & Algorithms Inventory (`SRC/`)

### Data Structures (5)

| # | Data Structure | C Implementation | Purpose | Key Operations |
|---|---------------|------------------|---------|----------------|
| 1 | **Hash Table** (separate chaining, DJB2 hash) | `SRC/hash_table.c` / `.h` | Group files by size & hash digest | `ht_put` $O(1)$, `ht_get` $O(1)$, resize > `0.75` load |
| 2 | **Bloom Filter** (bit array + MD5 double hashing) | `SRC/bloom.c` / `.h` | Probabilistic membership & FP telemetry | `bf_add` $O(k)$, `bf_might_contain` $O(k)$, zero false negatives |
| 3 | **Trie** (prefix tree) | `SRC/trie.c` / `.h` | Index directory paths for prefix queries | `trie_insert` $O(d)$, `trie_search_prefix`, `trie_depth` |
| 4 | **Binary Heap** (min/max, array-based) | `SRC/heap.c` / `.h` | Extract Top-K duplicate groups by wasted space | `heap_push`, `heap_pop`, Floyd `heap_heapify` $O(n)$ |
| 5 | **Ring Queue** (BFS frontier) | `SRC/walk.c` / `.h` | Breadth-first directory traversal | Enqueue / dequeue $O(1)$ amortized |

### Algorithms (7)

| # | Algorithm | C Implementation | Purpose | Complexity |
|---|-----------|------------------|---------|------------|
| 1 | **DFS** (recursive, sorted) | `SRC/walk.c` (`walk_dfs_rec`) | Depth-first directory traversal | $O(V + E)$ |
| 2 | **BFS** (iterative queue) | `SRC/walk.c` (`walk_bfs_impl`) | Breadth-first directory traversal | $O(V + E)$ |
| 3 | **SHA-256 / MD5 / SHA-1** | `SRC/hash.c` | Quick 4 KB + full 64 KB chunked hashing | $O(\text{file\_size})$ |
| 4 | **Merge Sort** (stable) | `SRC/sort.c` (`ddd_merge_sort`) | Sort duplicate groups by wasted space | $O(g \log g)$ |
| 5 | **Quick Sort** (median-of-three) | `SRC/sort.c` (`ddd_quick_sort`) | General-purpose sort with insertion cutoff | $O(g \log g)$ avg |
| 6 | **DJB2 Hash Function** | `SRC/hash_table.c` (`ht_hash_djb2`) | String bucket distribution | $O(\text{key\_len})$ |
| 7 | **MD5 Double Hashing** | `SRC/bloom.c` (`bf_indices`) | 128-bit split $(h_1 + i \cdot h_2) \bmod m$ | $O(k)$ |

---

## Project Structure (`CAPSTONE PROJECT/`)

```
CAPSTONE PROJECT/
├── DOCS/
│   ├── report.pdf     # Formal capstone report
│   ├── slides.pptx    # Presentation deck
│   └── writeup.pdf    # One-page technical write-up
└── CODE/
    ├── DDD.exe        # 1-click Desktop App (SRC/app.c + Win32/HTTP/SSE + Edge/Chrome app window)
    ├── build.bat      # MinGW GCC build script (-O3 -Wall -Wextra)
    ├── CMakeLists.txt # CMake configuration
    ├── CLI/           # cli.exe, run.bat, README.md, reports/, legacy/
    ├── GUI/           # index.html, app.py, engine.dll, assets/, run.bat, reports/
    ├── SRC/           # C11 source files & tests.exe
    ├── DOCS/          # report.md, specs/gui_spec.md, plans/gui_plan.md, brand/
    └── TEST/          # Sample verification corpus (32 files, 7 duplicate groups)
```

---

## Verification & Benchmark Summary

- **Native C Test Suite (`.\SRC\tests.exe`):** **8/8 suites passed**.
- **Brute-Force Byte-for-Byte Verification:** Verified against direct raw-byte comparison across `TEST/` (32 files, 7 groups, 16 duplicates), `CODE/` (475 files, 126 groups, 288 duplicates), and boundary edge-case files (`0 B`, `4,097 B`, `65,537 B`, `140,000 B`) with **0 missed duplicates** and **0 false positives**.
- **Measured Speedup vs Python Implementation:**
  - `TEST/` corpus CLI wall-clock (median of 3 warm runs): **135.1 ms (C)** vs **492.3 ms (Python)** (**3.6x faster**).
  - 2,000-file benchmark tree: **1.592 s wall / 1.528 s scan (C)** vs **2.958 s wall / 2.506 s scan (Python)** (**1.86x faster wall**, **1.64x faster scan**).
- **Standalone 1-Click `DDD.exe` Verification:** Tested direct launch (`DDD.exe`), Edge `--app` window creation, and `CLI\cli.exe TEST` (`32 files`, `16 duplicate files`, `7 groups`, `1.7 MB`, `0.01 seconds`).
