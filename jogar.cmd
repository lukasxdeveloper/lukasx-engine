
@echo off
setlocal
cd /d "%~dp0"
if errorlevel 1 exit /b 1
set "LUKASX_EXE=%~dp0build\LukasXEngine.exe"
if not exist "%LUKASX_EXE%" set "LUKASX_EXE=%~dp0bin\LukasXEngine.exe"
if not exist "%LUKASX_EXE%" (
  echo LukasXEngine.exe nao encontrado. Extraia o ZIP inteiro ou rode build.cmd.
  if "%~1"=="" pause
  exit /b 1
)
"%LUKASX_EXE%" %*
set "LUKASX_EXIT=%ERRORLEVEL%"
if not "%LUKASX_EXIT%"=="0" if "%~1"=="" pause
exit /b %LUKASX_EXIT%
