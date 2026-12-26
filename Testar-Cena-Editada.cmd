@echo off
call "%~dp0jogar.cmd" --windowed --width 1280 --height 720 --project "%~dp0projects\Oficina-Distrito-07.lxscene" %*
exit /b %errorlevel%
