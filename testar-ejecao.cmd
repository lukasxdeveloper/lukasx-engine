@echo off
call "%~dp0jogar.cmd" --scene crash --slow %*
exit /b %errorlevel%
