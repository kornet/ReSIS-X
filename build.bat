@echo off
setlocal
rem Build with MinGW gcc against a system zlib (-lz).
rem Install zlib first, e.g. MSYS2: pacman -S mingw-w64-x86_64-zlib
rem
rem If zlib is not on the default path:
rem   set ZLIB_CFLAGS=-IC:\path\to\zlib\include
rem   set ZLIB_LIBS=-LC:\path\to\zlib\lib -lz

set CFLAGS=-O2 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8 -Iinclude -Isrc %ZLIB_CFLAGS%
set LIBS=%ZLIB_LIBS% -lz -lcomdlg32

gcc %CFLAGS% -c src\sis.c -o src\sis.o
if errorlevel 1 exit /b 1
gcc %CFLAGS% -c src\master_palette.c -o src\master_palette.o
if errorlevel 1 exit /b 1
gcc %CFLAGS% -c src\sis_plat.c -o src\sis_plat.o
if errorlevel 1 exit /b 1
gcc %CFLAGS% -c src\resis-convert.c -o src\resis-convert.o
if errorlevel 1 exit /b 1
gcc %CFLAGS% -c src\resis-view.c -o src\resis-view.o
if errorlevel 1 exit /b 1

gcc -municode -o resis-convert.exe src\resis-convert.o src\sis.o src\master_palette.o src\sis_plat.o %LIBS%
if errorlevel 1 exit /b 1

gcc -mwindows -municode -o resis-view.exe src\resis-view.o src\sis.o src\master_palette.o src\sis_plat.o %LIBS%
if errorlevel 1 exit /b 1

echo Built resis-convert.exe and resis-view.exe
endlocal
