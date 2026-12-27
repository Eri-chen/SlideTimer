@echo off
setlocal
chcp 65001 >nul

rem 定位 MSVC 与 Windows SDK（优先 vswhere，其次常见 BuildTools 路径）
set "MSVC="
if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do (
    if exist "%%i\VC\Tools\MSVC" set "VSROOT=%%i"
  )
)
if defined VSROOT (
  for /f "usebackq delims=" %%v in (`dir /b /ad "%VSROOT%\VC\Tools\MSVC"`) do set "MSVC=%VSROOT%\VC\Tools\MSVC\%%v"
)
if not defined MSVC set "MSVC=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207"
if not exist "%MSVC%\bin\Hostx64\x64\cl.exe" (
  echo [ERROR] MSVC not found. Please install VS2022 BuildTools with C++ desktop workload.
  exit /b 1
)
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.26100.0"
set "INCLUDE=%MSVC%\include;%SDK%\Include\%SDKVER%\ucrt;%SDK%\Include\%SDKVER%\um;%SDK%\Include\%SDKVER%\shared;%SDK%\Include\%SDKVER%\winrt"
set "LIB=%MSVC%\lib\x64;%SDK%\Lib\%SDKVER%\ucrt\x64;%SDK%\Lib\%SDKVER%\um\x64"
set "PATH=%MSVC%\bin\Hostx64\x64;%PATH%"

set "FLAGS=/std:c++17 /utf-8 /DUNICODE /D_UNICODE /W4 /O2 /MT /EHsc"
echo [1/4] Building SlideTimer.exe ...
cl %FLAGS% src\SlideTimer.cpp /Fe:SlideTimer.exe /link /OPT:REF /OPT:ICF || exit /b 1
echo [2/4] Building timer_tests ...
cl %FLAGS% tests\timer_tests.cpp /Fe:timer_tests.exe || exit /b 1
echo [3/4] Building state_tests ...
cl %FLAGS% tests\state_tests.cpp /Fe:state_tests.exe || exit /b 1
echo [4/4] Building ui_probe_v2 ...
cl %FLAGS% tests\ui_probe_v2.cpp user32.lib comctl32.lib /Fe:ui_probe_v2.exe || exit /b 1

echo Running tests ...
timer_tests.exe || exit /b 1
state_tests.exe || exit /b 1
ui_probe_v2.exe || exit /b 1
echo ALL PASSED.
endlocal
