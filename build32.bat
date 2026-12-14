@echo off
setlocal
cd /d "%~dp0"

if not exist bin mkdir bin

where cl >nul 2>nul
if errorlevel 1 goto novs

echo [superX] building x86 with MSVC cl ...
rc /nologo /fo bin\app32.res assets\app.rc
if errorlevel 1 goto failed
cl /nologo /std:c++17 /utf-8 /O2 /MT /EHsc /DUNICODE /D_UNICODE /Fo:bin\obj32\ /Fe:bin\superX32.exe ^
   src\main.cpp bin\app32.res /link /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS ^
   user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib uuid.lib dwmapi.lib uxtheme.lib advapi32.lib
if errorlevel 1 goto failed
goto done

:novs
echo [superX] MSVC cl not found in PATH.
echo Run from a "x86 Native Tools Command Prompt for VS" or call vcvars32.bat first.
exit /b 1

:failed
echo [superX] build failed.
exit /b 1

:done
echo [superX] done: bin\superX32.exe
