@echo off
setlocal

rem AssaultCube 32-битный, значит DLL тоже должна быть 32-битной (x86).
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"

if not exist "%VSWHERE%" (
    echo [!] Visual Studio не найдена. Установи "Build Tools for Visual Studio"
    echo     с компонентом "Desktop development with C++".
    pause
    exit /b 1
)

set "VS="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"

if not defined VS (
    echo [!] Не найден компилятор C++ в Visual Studio.
    pause
    exit /b 1
)

call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 (
    echo [!] vcvars32.bat не отработал.
    pause
    exit /b 1
)

cl /nologo /utf-8 /LD /MT /O2 /EHsc dllmain.cpp /Fe:acheat.dll user32.lib gdi32.lib opengl32.lib
if errorlevel 1 (
    echo.
    echo [!] Ошибка сборки.
    pause
    exit /b 1
)

del dllmain.obj >nul 2>&1
echo.
echo [OK] Готово: acdump.dll
pause