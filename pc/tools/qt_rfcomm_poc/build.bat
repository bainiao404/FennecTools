@echo off
rem Build helper for the Qt6 Bluetooth RFCOMM POC (MSVC toolchain).
rem Usage: build.bat [cmake args...]
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cmake -S "%~dp0." -B "%~dp0build" -G Ninja -DCMAKE_PREFIX_PATH=D:/Qt/6.8.3/msvc2022_64 -DCMAKE_BUILD_TYPE=Release %*
if errorlevel 1 exit /b 1
cmake --build "%~dp0build" %*
