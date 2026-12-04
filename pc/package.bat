@echo off
rem Build a portable SimpleTouch Agent ZIP from the release build.
rem Usage: package.bat   (run after build.bat release)
setlocal enabledelayedexpansion

set "ROOT=%~dp0"
set "QTDIR=D:\Qt\6.8.3\msvc2022_64"
set "SRC=%ROOT%out\build\release\bin"
set "STAGE=%ROOT%out\package\SimpleTouchAgent"
set "ZIP=%ROOT%out\SimpleTouchAgent-0.44.0-win64.zip"
set "ORIG_PATH=%PATH%"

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
copy /y "%SRC%\st_agent_ui.exe" "%STAGE%\SimpleTouchAgent.exe" >nul
copy /y "%ROOT%third_party\vigem\ViGEmClient.dll" "%STAGE%\ViGEmClient.dll" >nul

"%QTDIR%\bin\windeployqt.exe" --release --no-system-d3d-compiler --no-opengl-sw ^
  --compiler-runtime "%STAGE%\SimpleTouchAgent.exe"
if errorlevel 1 (
  echo windeployqt failed
  exit /b 1
)

mkdir "%STAGE%\LICENSES"
copy /y "%ROOT%LICENSES\LGPL-3.0.txt" "%STAGE%\LICENSES\LGPL-3.0.txt" >nul
copy /y "%ROOT%LICENSES\ViGEmClient.txt" "%STAGE%\LICENSES\ViGEmClient.txt" >nul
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
  "$p = Start-Process -FilePath '%STAGE%\SimpleTouchAgent.exe' -ArgumentList '--version' -Wait -PassThru -RedirectStandardOutput '%STAGE%\VERSION-CHECK.txt' -RedirectStandardError '%STAGE%\VERSION-CHECK-ERR.txt'; exit $p.ExitCode"
if errorlevel 1 (
  echo clean-PATH --version failed
  type "%STAGE%\VERSION-CHECK.txt"
  type "%STAGE%\VERSION-CHECK-ERR.txt"
  exit /b 1
)
type "%STAGE%\VERSION-CHECK.txt"
findstr /C:"SimpleTouch Agent" "%STAGE%\VERSION-CHECK.txt" >nul
if errorlevel 1 (
  echo clean-PATH --version produced no output
  exit /b 1
)
del /q "%STAGE%\VERSION-CHECK-ERR.txt" >nul 2>&1
"%PS%" -NoProfile -ExecutionPolicy Bypass -Command ^
  "$p = Start-Process -FilePath '%STAGE%\SimpleTouchAgent.exe' -ArgumentList '--smoke','2' -Wait -PassThru -RedirectStandardOutput '%TEMP%\st-smoke-out.txt' -RedirectStandardError '%TEMP%\st-smoke-err.txt'; exit $p.ExitCode"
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
powershell -NoProfile -Command "(Get-FileHash '%ZIP%' -Algorithm SHA256).Hash + '  SimpleTouchAgent-0.44.0-win64.zip' | Set-Content '%ZIP%.sha256'"
if errorlevel 1 exit /b 1

for %%F in ("%ZIP%") do echo package: %%~fF (%%~zF bytes)
type "%ZIP%.sha256"
exit /b 0