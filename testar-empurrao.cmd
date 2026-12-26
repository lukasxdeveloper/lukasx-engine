@echo off
call "%~dp0jogar.cmd" --scene push %*
exit /b %errorlevel%
