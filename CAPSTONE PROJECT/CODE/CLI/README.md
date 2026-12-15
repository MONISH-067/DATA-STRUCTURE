# Duplicate File Detection System — Native C CLI (`cli.exe`)

Standalone **C11** command-line scanner compiled from `../SRC/` (`cli.c` + core engine modules) with zero runtime dependencies.

## Data Structures & Algorithms (`../SRC/`)

| Source File | Structure / Algorithm | Purpose |
|-------------|-----------------------|---------|
| `hash_table.c` | **Hash Table** (separate chaining, DJB2) | Size grouping and hash digest indexing |
| `bloom.c` | **Bloom Filter** (bit array + MD5 double hashing) | Probabilistic diagnostics and pre-screening |
| `trie.c` | **Directory Trie** | Prefix path indexing and tree depth stats |
| `heap.c` | **Binary Heap** (min/max, Floyd $O(n)$ heapify) | Extract Top-K space-wasting duplicate groups |
| `sort.c` | **Merge Sort** (stable) & **Quick Sort** (median-of-three) | Rank duplicate groups and sort paths |
| `walk.c` | **BFS** (ring queue) & **DFS** (sorted recursion) | Directory tree traversal with filters |
| `hash.c` | **SHA-256** / **MD5** / **SHA-1** (4 KB quick + 64 KB full) | Pure-C cryptographic fingerprinting |
| `report.c` | **Report Generator** | TXT, JSON, and RFC 4180 CSV export |

## Usage

```powershell
# Double-click run.bat or pass a folder directly:
.\cli.exe ..\TEST --show-bloom-stats

# Options:
.\cli.exe "C:\Path\To\Folder" --traversal bfs --top 10 --min-size 1024 --export report.json --format json
.\cli.exe "C:\Path\To\Folder" --algorithm md5 --include-ext .jpg,.png
```

For full build & test instructions, run `build.bat` and `.\SRC\tests.exe` from `CODE\`.
