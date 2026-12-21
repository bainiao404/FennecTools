@echo off
rem Build a portable FennecTools ZIP from the release build.
rem Usage: package.bat   (run after build.bat release)
setlocal enabledelayedexpansion

set "ROOT=%~dp0"
set "QTDIR=D:\Qt\6.8.3\msvc2022_64"
set "SRC=%ROOT%out\build\release\bin"
for /f "usebackq delims=" %%v in ("%ROOT%..\VERSION") do set "VERSION=%%v"
if "%VERSION%"=="" (
  echo VERSION file is missing or empty
  exit /b 1
)
set "PRODUCT=SimpleTouchAgent"
set "PRODUCT_DISPLAY=SimpleTouch Agent"
set "EXE_NAME=%PRODUCT%.exe"
set "ADDON_ID=com.simpletouch.negone"
set "STAGE=%ROOT%out\package\%PRODUCT%"
set "ZIP=%ROOT%out\%PRODUCT%-%VERSION%-win64.zip"
set "ORIG_PATH=%PATH%"

rem Refuse to package while an app instance is running: otherwise the stage may
rem keep a stale add-on DLL and xcopy silently leaves the old file in place.
tasklist /FI "IMAGENAME eq %EXE_NAME%" /NH 2>nul | "%SystemRoot%\System32\findstr.exe" /I /C:"%EXE_NAME%" >nul
if not errorlevel 1 (
  echo %EXE_NAME% is running; close it before packaging
  exit /b 1
)
tasklist /FI "IMAGENAME eq st_agent_ui.exe" /NH 2>nul | "%SystemRoot%\System32\findstr.exe" /I /C:"st_agent_ui.exe" >nul
if not errorlevel 1 (
  echo st_agent_ui.exe is running; close it before packaging
  exit /b 1
)

if not exist "%SRC%\st_agent_ui.exe" (
  echo missing %SRC%\st_agent_ui.exe; run build.bat release first
  exit /b 1
)
if not exist "%QTDIR%\bin\windeployqt.exe" (
  echo windeployqt not found under %QTDIR%
  exit /b 1
)

if exist "%ROOT%out\package" rmdir /s /q "%ROOT%out\package"
mkdir "%STAGE%"
copy /y "%SRC%\st_agent_ui.exe" "%STAGE%\%EXE_NAME%" >nul
copy /y "%ROOT%third_party\vigem\ViGEmClient.dll" "%STAGE%\ViGEmClient.dll" >nul
if not exist "%SRC%\addons\%ADDON_ID%\negone.dll" (
  echo missing %SRC%\addons\%ADDON_ID%\negone.dll; run build.bat release first
  exit /b 1
)
xcopy /e /i /y "%SRC%\addons" "%STAGE%\addons" >nul
if errorlevel 1 (
  echo addons copy failed
  exit /b 1
)
"%SystemRoot%\System32\fc.exe" /b "%SRC%\addons\%ADDON_ID%\negone.dll" "%STAGE%\addons\%ADDON_ID%\negone.dll" >nul
if errorlevel 1 (
  echo packaged add-on DLL does not match the build; close any running app and retry
  exit /b 1
)

"%QTDIR%\bin\windeployqt.exe" --release --no-system-d3d-compiler --no-opengl-sw ^
  --compiler-runtime "%STAGE%\%EXE_NAME%"
if errorlevel 1 (
  echo windeployqt failed
  exit /b 1
)
mkdir "%STAGE%\LICENSES"
copy /y "%ROOT%LICENSES\LGPL-3.0.txt" "%STAGE%\LICENSES\LGPL-3.0.txt" >nul
copy /y "%ROOT%LICENSES\ViGEmClient.txt" "%STAGE%\LICENSES\ViGEmClient.txt" >nul
copy /y "%ROOT%LICENSES\miniz.txt" "%STAGE%\LICENSES\miniz.txt" >nul
copy /y "%ROOT%LICENSES\quickjs-ng.txt" "%STAGE%\LICENSES\quickjs-ng.txt" >nul
copy /y "%ROOT%THIRD-PARTY-NOTICES.md" "%STAGE%\THIRD-PARTY-NOTICES.md" >nul
copy /y "%ROOT%st_ui\package-readme.txt" "%STAGE%\README.txt" >nul

rem Keep only Chinese/English Qt catalogs used by the UI (size trim).
for %%F in ("%STAGE%\translations\qt_*.qm") do (
  if /I not "%%~nxF"=="qt_zh_CN.qm" if /I not "%%~nxF"=="qt_en.qm" del /q "%%F"
)

rem Keep only the SQLite driver (messages.db); drop unused SQL backends.
if exist "%STAGE%\sqldrivers" (
  for %%F in ("%STAGE%\sqldrivers\*.dll") do (
    if /I not "%%~nxF"=="qsqlite.dll" del /q "%%F"
  )
)

rem Dependency manifest (DLL list without full file hashes; release checklist artifact).
> "%STAGE%\DLL-MANIFEST.txt" (
  for %%F in ("%STAGE%\*.dll") do echo %%~nxF
  for /r "%STAGE%" %%F in (*.dll) do (
    echo %%~nxF
  )
)

rem Clean-PATH smoke: no Qt installation on PATH, local DLLs/plugins must be enough.
rem The app is a GUI-subsystem exe, so cmd does not wait for it; Start-Process -Wait
rem both waits and captures stdout reliably (start /wait loses GUI redirection).
set "PATH=C:\Windows\System32;C:\Windows"
set "PS=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
"%PS%" -NoProfile -ExecutionPolicy Bypass -Command ^
  "$p = Start-Process -FilePath '%STAGE%\%EXE_NAME%' -ArgumentList '--version' -Wait -PassThru -RedirectStandardOutput '%STAGE%\VERSION-CHECK.txt' -RedirectStandardError '%STAGE%\VERSION-CHECK-ERR.txt'; exit $p.ExitCode"
if errorlevel 1 (
  echo clean-PATH --version failed
  type "%STAGE%\VERSION-CHECK.txt"
  type "%STAGE%\VERSION-CHECK-ERR.txt"
  exit /b 1
)
type "%STAGE%\VERSION-CHECK.txt"
findstr /C:"%PRODUCT_DISPLAY%" "%STAGE%\VERSION-CHECK.txt" >nul
if errorlevel 1 (
  echo clean-PATH --version produced no output
  exit /b 1
)
del /q "%STAGE%\VERSION-CHECK-ERR.txt" >nul 2>&1

rem Add-on load smoke: isolated config dir with 负一屏 enabled. Exit code 2 means a
rem discovered add-on failed to load/activate, so a stale DLL is a packaging failure.
mkdir "%STAGE%\smoke-config" >nul 2>&1
> "%STAGE%\smoke-config\addons.json" (
  echo {
  echo   "version": 1,
  echo   "addons": {
  echo     "%ADDON_ID%": { "enabled": true }
  echo   }
  echo }
)
"%PS%" -NoProfile -ExecutionPolicy Bypass -Command ^
  "$p = Start-Process -FilePath '%STAGE%\%EXE_NAME%' -ArgumentList '--config-dir','smoke-config','--addons-check' -WorkingDirectory '%STAGE%' -Wait -PassThru -RedirectStandardOutput '%STAGE%\ADDONS-CHECK.txt' -RedirectStandardError '%STAGE%\ADDONS-CHECK-ERR.txt'; exit $p.ExitCode"
if errorlevel 1 (
  echo clean-PATH addons-check failed
  type "%STAGE%\ADDONS-CHECK.txt"
  type "%STAGE%\ADDONS-CHECK-ERR.txt"
  exit /b 1
)
type "%STAGE%\ADDONS-CHECK.txt"
del /q "%STAGE%\ADDONS-CHECK.txt" "%STAGE%\ADDONS-CHECK-ERR.txt" >nul 2>&1
rmdir /s /q "%STAGE%\smoke-config"

"%PS%" -NoProfile -ExecutionPolicy Bypass -Command ^
  "$p = Start-Process -FilePath '%STAGE%\%EXE_NAME%' -ArgumentList '--smoke','2' -Wait -PassThru -RedirectStandardOutput '%TEMP%\st-smoke-out.txt' -RedirectStandardError '%TEMP%\st-smoke-err.txt'; exit $p.ExitCode"
if errorlevel 1 (
  echo clean-PATH smoke failed
  exit /b 1
)
del /q "%TEMP%\st-smoke-out.txt" "%TEMP%\st-smoke-err.txt" >nul 2>&1
rem windeployqt/PowerShell are not on the clean PATH; restore it before packaging.
set "PATH=%ORIG_PATH%"

if exist "%ZIP%" del /q "%ZIP%"
powershell -NoProfile -Command "Compress-Archive -Path '%STAGE%\*' -DestinationPath '%ZIP%' -Force"
if errorlevel 1 (
  echo ZIP creation failed
  exit /b 1
)
powershell -NoProfile -Command "(Get-FileHash '%ZIP%' -Algorithm SHA256).Hash + '  %PRODUCT%-%VERSION%-win64.zip' | Set-Content '%ZIP%.sha256'"
if errorlevel 1 exit /b 1

for %%F in ("%ZIP%") do echo package: %%~fF (%%~zF bytes)
type "%ZIP%.sha256"
exit /b 0