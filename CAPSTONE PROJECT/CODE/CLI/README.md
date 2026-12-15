# Duplicate File Detection System — Native C CLI

A **Data Structures and Algorithms Capstone Project** built in **C11** (`../c_src/`) that detects duplicate files in a directory tree using a multi-phase pipeline of classic data structures and algorithms compiled into `ddd.exe`.

## Data Structures & Algorithms Used (C Implementation)

| Module | Data Structure / Algorithm | Purpose |
|--------|----------------------------|---------|
| `c_src/hash_table.c` | **Hash Table** (separate chaining, DJB2, auto-resize > 0.75) | Group files by size and hash digest |
| `c_src/bloom_filter.c` | **Bloom Filter** (bit array + MD5 double hashing) | Probabilistic pre-screening and diagnostics |
| `c_src/trie.c` | **Trie** (prefix tree) | Index directory paths for prefix queries and depth stats |
| `c_src/heap.c` | **Binary Heap** (min/max, Floyd $O(n)$ heapify) | Top-K duplicate groups by wasted space |
| `c_src/sorting.c` | **Merge Sort** (stable) & **Quick Sort** (median-of-three) | Sort duplicate groups by wasted space / directory traversal order |
| `c_src/walker.c` | **BFS** (ring queue) / **DFS** (sorted recursion) | Directory tree traversal with size/extension filters |
| `c_src/hashing.c` | **SHA-256** / **MD5** / **SHA-1** (4 KB quick + 64 KB full) | Pure-C cryptographic file fingerprinting |
| `c_src/report.c` | **Report Generator** | Text, JSON, and RFC 4180 CSV export |

## Detection Pipeline

```
   Phase 1              Phase 2             Phase 3             Phase 4
┌───────────┐      ┌──────────────┐    ┌──────────────┐    ┌──────────────┐
│ BFS / DFS │─────>│  Group by    │───>│ Bloom Filter │───>│  Quick Hash  │
│ Dir Walk  │      │  File Size   │    │ Diagnostics  │    │ (first 4 KB) │
└───────────┘      └──────────────┘    └──────────────┘    └──────────────┘
                                                                   │
                         Phase 5                                   ▼
                    ┌──────────────┐    ┌──────────────┐    ┌──────────────┐
                    │  Report      │<───│ Top-K Heap + │<───│  Full SHA256 │
                    │  Generator   │    │  Merge Sort  │    │  Hash Match  │
                    └──────────────┘    └──────────────┘    └──────────────┘
```

## CLI Files

```
CLI/
├── ddd.exe         # Compiled standalone native C CLI executable (from ../c_src/main.c)
├── run_cli.bat     # 1-click CLI launcher (interactive prompt or CLI args)
├── README.md       # This documentation
├── requirements.txt# Notes zero runtime dependencies for ddd.exe
├── legacy/         # Earlier prototype
├── logo/           # Brand SVG/HTML assets
└── reports/        # Sample generated reports (.txt, .json, .csv)
```

## Usage

### Graphical User Interface (GUI)
Run `..\run_gui.bat` or `..\run_c.bat` (option `1`) from `CODE\`.

### Basic CLI Scan
```powershell
.\ddd.exe "C:\Path\To\Scan"
# Or via 1-click batch launcher:
.\run_cli.bat "C:\Path\To\Scan"
```

### With Options
```powershell
.\ddd.exe ..\TEST --show-bloom-stats
.\ddd.exe "C:\Path\To\Scan" --traversal bfs --top 10 --min-size 1024
.\ddd.exe "C:\Path\To\Scan" --export report.json --format json
.\ddd.exe "C:\Path\To\Scan" --algorithm md5 --include-ext .jpg,.png
```

### Command-line Arguments

| Argument | Default | Description |
|----------|---------|-------------|
| `directory` | (required) | Root directory to scan |
| `-t, --traversal` | `dfs` | Traversal strategy: `dfs` or `bfs` |
| `--min-size` | `1` | Minimum file size (bytes) |
| `--max-size` | unlimited | Maximum file size (bytes) |
| `--include-ext` | all | Comma-separated extensions to include (e.g., `.jpg,.png`) |
| `--exclude-ext` | none | Comma-separated extensions to exclude (e.g., `.tmp,.log`) |
| `-k, --top` | all | Show only the top K duplicate groups |
| `-o, --export` | none | Export report to file path |
| `-f, --format` | `text` | Export format: `text`, `json`, or `csv` |
| `--algorithm` | `sha256` | Hash algorithm: `sha256`, `md5`, or `sha1` |
| `--follow-symlinks` | off | Follow symbolic links / reparse points |
| `--show-bloom-stats` | off | Display Bloom filter diagnostics |

### Build & Run Tests (from `CODE\`)
```powershell
cd ..
build.bat
.\test_c.exe
```

## Complexity Analysis

| Operation | Time | Space | Notes |
|-----------|------|-------|-------|
| Directory walk | $O(V + E)$ | $O(V)$ | $V$ = dirs, $E$ = files |
| Size grouping | $O(n)$ | $O(n)$ | Hash table insert/lookup |
| Bloom pre-screen | $O(n \cdot k)$ | $O(m)$ bits | $k \approx 7$ hash funcs, $m$ bit array |
| Quick hash | $O(n \cdot 4\,\text{KB})$ | $O(1)$ per file | Reads only first 4 KB |
| Full hash | $O(d \cdot F)$ | $O(1)$ per file | $d$ = candidates, $F$ = avg size |
| Merge sort | $O(g \log g)$ | $O(g)$ | $g$ = duplicate groups |
| Top-K heap | $O(g + k \log g)$ | $O(g)$ | Floyd heapify + extract $K$ |
| **Overall** | **$O(n + d \cdot F)$** | **$O(n)$** | Native compiled C with `-O3` |

## License

Academic capstone project — free to use for educational purposes.
