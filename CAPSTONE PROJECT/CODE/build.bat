@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

set CFLAGS=-O3 -Wall -Wextra -std=c11 -D_WIN32
set LIB_SRCS=c_src\hash_table.c c_src\hashing.c c_src\bloom_filter.c c_src\heap.c c_src\sorting.c c_src\trie.c c_src\walker.c c_src\detector.c c_src\strbuf.c c_src\report.c

echo [1/4] Compiling CLI executable ddd.exe...
gcc %CFLAGS% -static %LIB_SRCS% c_src\main.c -o ddd.exe -lm
if errorlevel 1 exit /b 1

echo [2/4] Compiling shared library libddd.dll...
gcc %CFLAGS% -shared -static-libgcc %LIB_SRCS% c_src\c_api.c -o libddd.dll -lm
if errorlevel 1 exit /b 1

echo [3/4] Compiling C unit and integration tests test_c.exe...
gcc %CFLAGS% -static %LIB_SRCS% c_src\c_api.c c_src\test_c.c -o test_c.exe -lm
if errorlevel 1 exit /b 1

echo [4/4] Syncing binaries into CLI\ and GUI\ folders...
copy /Y ddd.exe CLI\ddd.exe >nul
if errorlevel 1 exit /b 1
copy /Y libddd.dll GUI\libddd.dll >nul
if errorlevel 1 exit /b 1

echo Build succeeded cleanly!
endlocal
