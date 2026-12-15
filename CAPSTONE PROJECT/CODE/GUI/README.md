# Duplicate File Detection System — GUI Reference (`GUI/`)

## Standalone Single-File Apps (Zero Python Required)
- **`..\DDD_UI.exe`** — Single compiled executable (`../SRC/app_ui.c` + `../SRC/app_ui.rc`) with `index.html` and `assets/*` embedded directly inside the binary and powered by the compiled C11 engine.
- **`..\DDD.exe`** — Single compiled browser-free Win32/GDI C11 executable (`../SRC/app.c`) with zero external browser or runtime dependency.

## Python `pywebview` Launcher (`GUI/app.py`)
Runs the `index.html` Neumorphic UI inside `pywebview` while delegating all scanning and exports to compiled C shared library `engine.dll`:
```powershell
python -m pip install -r requirements.txt
python app.py
```
Or double-click **`run.bat`**.
