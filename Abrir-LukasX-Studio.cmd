@echo off
setlocal
cd /d "%~dp0"
if errorlevel 1 exit /b 1
set "LUKASX_EDITOR=%~dp0LukasXStudio.exe"
if not exist "%LUKASX_EDITOR%" set "LUKASX_EDITOR=%~dp0build\LukasXStudio.exe"
if not exist "%LUKASX_EDITOR%" (
  echo LukasXStudio.exe nao encontrado. Extraia o ZIP inteiro ou rode build.cmd.
  if "%~1"=="" pause
  exit /b 1
)
start "" /wait "%LUKASX_EDITOR%" %*
set "LUKASX_EXIT=%ERRORLEVEL%"
if not "%LUKASX_EXIT%"=="0" if "%~1"=="" pause
exit /b %LUKASX_EXIT%
