@echo off
setlocal
cd /d "%~dp0"

if not exist bin mkdir bin

where g++ >nul 2>nul
if errorlevel 1 goto try_msvc
where windres >nul 2>nul
if errorlevel 1 goto no_windres

echo [superX] building with MinGW g++ ...
windres -I . assets\app.rc -O coff -o bin\app.res.o
if errorlevel 1 goto failed
g++ -std=c++17 -O2 -s -mwindows -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti ^
    -fno-unwind-tables -fno-asynchronous-unwind-tables -static -static-libgcc -static-libstdc++ ^
    -Wl,--gc-sections -o bin\superX.exe src\main.cpp bin\app.res.o ^
    -lcomctl32 -lshell32 -lole32 -luuid -ldwmapi -luxtheme -ladvapi32
if errorlevel 1 goto failed
goto done

:try_msvc
where cl >nul 2>nul
if errorlevel 1 goto nocompiler
echo [superX] building with MSVC cl ...
rc /nologo /fo bin\app.res assets\app.rc
if errorlevel 1 goto failed
cl /nologo /std:c++17 /utf-8 /O2 /MT /EHsc /DUNICODE /D_UNICODE /Fo:bin\\ /Fe:bin\superX.exe ^
   src\main.cpp bin\app.res /link /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS ^
   user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib uuid.lib dwmapi.lib uxtheme.lib advapi32.lib
if errorlevel 1 goto failed
goto done

:no_windres
echo [superX] windres not found (needed for the icon resource).
exit /b 1

:nocompiler
echo [superX] neither g++ nor cl found.
exit /b 1

:failed
echo [superX] build failed.
exit /b 1

:done
del /q bin\app.res.o >nul 2>nul
echo [superX] done: bin\superX.exe

