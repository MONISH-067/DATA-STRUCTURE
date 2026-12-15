# Duplicate File Detection System — Desktop GUI (`GUI/`)

Contains the webview UI (`index.html`), icon assets (`assets/`), compiled shared library (`engine.dll`), and optional Python fallback (`app.py`).

## Recommended Launch (Zero Dependencies)
Double-click **`..\DDD.exe`** (or **`run.bat`** in this folder).
`DDD.exe` runs a native C11 Win32/HTTP/SSE desktop host (`../SRC/app.c`) directly against `index.html` using Microsoft Edge/Chrome `--app` mode with native Windows Folder/Save dialogs — **no Python required**.

## Optional Python `pywebview` Fallback
If you prefer launching through `pywebview`:
```powershell
python -m pip install -r requirements.txt
python app.py
```
`app.py` loads compiled `engine.dll` via `ctypes`.
