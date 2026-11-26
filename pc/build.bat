@echo off
rem Build helper for pc (MSVC + Ninja + Qt 6.8.3).
rem Usage: build.bat [debug] [--test]
setlocal
set PRESET=windows-msvc-release
if /I "%~1"=="debug" set PRESET=windows-msvc-debug

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (
  echo vcvars64.bat failed
  exit /b 1
)

cmake --preset %PRESET% -DCMAKE_PREFIX_PATH=D:/Qt/6.8.3/msvc2022_64
if errorlevel 1 exit /b 1
cmake --build --preset %PRESET%
if errorlevel 1 exit /b 1

set "PATH=D:\Qt\6.8.3\msvc2022_64\bin;%PATH%"

if /I "%~2"=="--test" (
  ctest --preset %PRESET% --output-on-failure
  if errorlevel 1 exit /b 1
)
exit /b 0