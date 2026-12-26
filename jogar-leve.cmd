@echo off
setlocal
call "%~dp0jogar.cmd" --windowed --width 1280 --height 720 --shadow 512 %*
set "LUKASX_EXIT=%ERRORLEVEL%"
if not "%LUKASX_EXIT%"=="0" if "%~1"=="" pause
exit /b %LUKASX_EXIT%
