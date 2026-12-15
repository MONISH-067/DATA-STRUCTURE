# Duplicate File Detection System — GUI Reference (`GUI/`)

## Standalone Zero-Dependency App (Recommended)
Double-click **`..\DDD.exe`** (`700,410` bytes).
`DDD.exe` is compiled from `../SRC/app.c` using pure Win32 + double-buffered GDI (`-static -mwindows`) — it does **not** require `GUI\index.html`, Edge/Chrome, Python, or any external DLLs and runs standalone from any folder.

## Optional WebView UI Assets (`GUI/`)
Preserved in `GUI/` for users who want the HTML5/CSS3 `pywebview` version (`python -m pip install -r requirements.txt` + `python app.py` loading `engine.dll`).
