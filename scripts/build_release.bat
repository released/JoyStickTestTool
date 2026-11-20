@echo off
setlocal
pushd "%~dp0.."
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" -Configuration Release -Platform x64 %*
set "RC=%ERRORLEVEL%"
popd
endlocal & exit /b %RC%
