# 🔍 Duplicate File Detection System — DSA Capstone Engineering Report

> [!IMPORTANT]
> Core engine implemented in **pure C11** (`c_src/`, compiled with `gcc -O3 -Wall -Wextra`) with a **`pywebview` (`EdgeChromium`)** desktop GUI (`GUI/gui.py` + `GUI/gui.html` → `libddd.dll`) and standalone native CLI (`ddd.exe`).
> **8/8 C test suites passing** · Zero-missed brute-force byte-for-byte parity verified · Text / JSON / CSV reports.

---

## Project Overview

A **multi-phase duplicate file detection system** that scans a directory tree and identifies exact duplicate files using a pipeline of classic data structures and algorithms written in C. Each phase progressively eliminates non-duplicate candidates to minimize expensive disk I/O while providing live incremental GUI telemetry.

---

## Data Structures & Algorithms Inventory (C11)

### Data Structures (5)

| # | Data Structure | C Implementation | Purpose | Key Operations |
|---|---------------|------------------|---------|----------------|
| 1 | **Hash Table** (separate chaining, DJB2 hash) | `c_src/hash_table.c` / `.h` | Group files by size & hash digest | `ht_put` $O(1)$, `ht_get` $O(1)$, dynamic resize above `0.75` load factor |
| 2 | **Bloom Filter** (bit array + MD5 double hashing) | `c_src/bloom_filter.c` / `.h` | Probabilistic membership & FP telemetry | `bf_add` $O(k)$, `bf_might_contain` $O(k)$, zero false negatives |
| 3 | **Trie** (prefix tree) | `c_src/trie.c` / `.h` | Index directory paths for prefix search & depth | `trie_insert` $O(d)$, `trie_search_prefix`, `trie_depth` |
| 4 | **Binary Heap** (min/max, array-based) | `c_src/heap.c` / `.h` | Extract Top-K duplicate groups by wasted space | `heap_push` $O(\log n)$, `heap_pop` $O(\log n)$, Floyd `heap_heapify` $O(n)$ |
| 5 | **Ring Queue** (BFS frontier) | `c_src/walker.c` / `.h` | Breadth-first directory traversal | Enqueue / dequeue $O(1)$ amortized |

### Algorithms (7)

| # | Algorithm | C Implementation | Purpose | Complexity |
|---|-----------|------------------|---------|------------|
| 1 | **DFS** (recursive, alphabetically sorted) | `c_src/walker.c` (`walk_dfs_rec`) | Depth-first directory traversal | $O(V + E)$ |
| 2 | **BFS** (iterative ring queue) | `c_src/walker.c` (`walk_bfs_impl`) | Breadth-first directory traversal | $O(V + E)$ |
| 3 | **SHA-256 / MD5 / SHA-1** (pure C) | `c_src/hashing.c` | Quick 4 KB + full 64 KB chunked file fingerprinting | $O(\text{file\_size})$ |
| 4 | **Merge Sort** (stable, divide & conquer) | `c_src/sorting.c` (`ddd_merge_sort`) | Sort duplicate groups by wasted bytes descending | $O(g \log g)$ guaranteed |
| 5 | **Quick Sort** (median-of-three + insertion cutoff) | `c_src/sorting.c` (`ddd_quick_sort`) | Alternative general-purpose comparison sort | $O(g \log g)$ average |
| 6 | **DJB2 Hash Function** | `c_src/hash_table.c` (`ht_hash_djb2`) | String hashing into separate-chaining buckets | $O(\text{key\_len})$ |
| 7 | **MD5 Double Hashing** | `c_src/bloom_filter.c` (`bf_indices`) | Derive $k$ bit indices via 128-bit split $(h_1 + i \cdot h_2) \bmod m$ | $O(k)$ |

---

## Detection Pipeline

```mermaid
flowchart LR
    A["Phase 1\nBFS / DFS\nDir Walk +\nSize Table"] --> B["Phase 2\nBloom Filter\nDiagnostics"]
    B --> C["Phase 3\nQuick Hash\n(first 4 KB)"]
    C --> D["Phase 4\nFull Hash\n(SHA-256/MD5/SHA-1)"]
    D --> E["Phase 5\nMerge Sort +\nHeap Top-K"]
    E --> F["TXT / JSON / CSV\n& Live GUI"]
```

| Phase | What it does | Eliminates / Output |
|-------|-------------|---------------------|
| **1 — Dir Walk & Size Group** | Win32 `FindFirstFileExW` / POSIX scan + HashTable by size | Excludes unique-size files early |
| **2 — Bloom Filter** | Seeds $(size, path)$ into Bloom bit-array via MD5 double hashing | Populates fill ratio & estimated FP telemetry |
| **3 — Quick Hash** | Computes 4 KB header hash per candidate file | Splits files that differ within first 4 KB |
| **4 — Full Hash** | Reads 64 KB chunks to compute full digest across matches | Confirms exact byte-identical duplicates |
| **5 — Rank & Report** | Stable Merge Sort + Binary Max-Heap Top-K + UTF-8 reports | Ordered duplicate groups & TXT/JSON/CSV exports |

---

## Project Structure (`CAPSTONE PROJECT/CODE`)

```
CODE/
├── c_src/             # C11 engine (hash_table, bloom_filter, trie, heap, sorting, hashing, walker, detector, report, strbuf, c_api, main, test_c)
├── GUI/               # pywebview UI shell (gui.py, gui.html, libddd.dll, run_gui.bat)
├── CLI/               # Compiled CLI executable (ddd.exe, run_cli.bat)
├── TEST/              # Verification test corpus (32 files, 9 dirs, 7 duplicate groups)
├── build.bat          # MinGW GCC build script (-O3 -Wall -Wextra)
├── CMakeLists.txt     # CMake configuration
├── ddd.exe            # Native C CLI binary
├── libddd.dll         # Shared library loaded by GUI via ctypes
├── test_c.exe         # Native C unit & integration test runner
└── run_c.bat          # Interactive launcher menu
```

---

## Complexity Analysis

| Operation | Time Complexity | Space Complexity | Notes |
|-----------|:-:|:-:|-------|
| Directory walk (BFS/DFS) | $O(V + E)$ | $O(V)$ | $V$ = directories, $E$ = files |
| Size grouping | $O(n)$ amortized | $O(n)$ | Dynamic-resize separate-chaining table |
| Bloom filter diagnostics | $O(n \cdot k)$ | $O(m)$ bits | $k \approx 7$ hash functions |
| Quick hash (4 KB) | $O(n \cdot 4096)$ | $O(1)$ per file | Reads up to first 4 KB |
| Full hash (SHA-256) | $O(d \cdot \bar{F})$ | $O(1)$ per file | $d$ = quick-hash candidates, $\bar{F}$ = avg size |
| Merge sort groups | $O(g \log g)$ | $O(g)$ | $g$ = duplicate groups |
| Top-K via max-heap | $O(g + k \log g)$ | $O(g)$ | Floyd heapify + $k$ extractions |
| **End-to-end** | **$O(n + d \cdot \bar{F})$** | **$O(n)$** | Native compiled C with `-O3` |

---

## Verification & Benchmark Summary

- **Native C Test Suite (`test_c.exe`):** **8/8 suites passed** (`test_hash_table_basic`, `test_hash_table_resize`, `test_bloom_filter`, `test_binary_heap`, `test_sorting_algorithms`, `test_directory_trie`, `test_hashing_vectors`, `test_detector_and_reports_on_corpus`).
- **Brute-Force Byte-for-Byte Verification:** Verified against direct raw-byte comparison across `TEST/` (32 files, 7 groups, 16 duplicates), `CODE/` (475 files, 126 groups, 288 duplicates), and boundary edge-case files (`0 B`, `4,097 B`, `65,537 B`, `140,000 B`) with **0 missed duplicates** and **0 false positives**.
- **Measured Speedup vs Python Implementation:**
  - `TEST/` corpus CLI wall-clock (median of 3 warm runs): **135.1 ms (C)** vs **492.3 ms (Python)** (**3.6x faster**).
  - 2,000-file benchmark tree: **1.592 s wall / 1.528 s scan (C)** vs **2.958 s wall / 2.506 s scan (Python)** (**1.86x faster wall**, **1.64x faster scan**).

---

## Sample CLI Run (`.\ddd.exe TEST --show-bloom-stats`)

```
🔍 Scanning: A:\DDD\CAPSTONE PROJECT\CODE\TEST
   Traversal: DFS | Hash: SHA256
   Min size: 1 B | Follow symlinks: False

========================================================================
  DATASTRUCTURE DUPLICATE FILE DETECTION SYSTEM REPORT
  Generated: 2026-12-15 23:03:58
========================================================================

── SCAN SUMMARY ──────────────────────────────────────────
  Files scanned       : 32
  Directories scanned : 9
  Files skipped       : 0
  Unique files        : 16
  Duplicate files     : 16
  Duplicate groups    : 7
  Wasted disk space   : 1.7 MB
  Scan time           : 0.01 seconds
  Scan errors         : 0

── PIPELINE STATISTICS ───────────────────────────────────
  Phase 1 — Size groups (≥2 files) : 8
  Phase 2 — Bloom filter candidates : 27
  Phase 3 — Quick-hash groups       : 8
  Phase 4 — Full-hash groups (dupes): 7

── BLOOM FILTER DIAGNOSTICS ──────────────────────────────
  Bit array size   : 479,253 bits (59,906 bytes)
  Hash functions   : 7
  Items inserted   : 27
  Fill ratio       : 0.04%
  Est. FP rate     : 0.0000%
```

---

## How to Build & Run

```powershell
# Compile C executables and shared library
build.bat

# Run C unit & integration tests
.\test_c.exe

# Scan directory via C CLI
.\ddd.exe TEST --show-bloom-stats

# Export JSON / CSV / TXT report
.\ddd.exe "C:\Path\To\Scan" --traversal bfs --top 10 --export report.json --format json

# Launch desktop GUI (uses GUI\libddd.dll via ctypes)
run_gui.bat
```
