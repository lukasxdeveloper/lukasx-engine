@echo off
setlocal
cd /d "%~dp0"
if errorlevel 1 exit /b 1

set "FRAMES=%~1"
if not defined FRAMES set "FRAMES=900"
set "GAME=build\LukasXEngine.exe"
if not exist "%GAME%" set "GAME=bin\LukasXEngine.exe"
if not exist "%GAME%" (
    echo LukasXEngine.exe nao encontrado. Execute build.cmd primeiro.
    exit /b 1
)

if not exist "benchmarks\" mkdir "benchmarks"
if not exist "benchmarks\" exit /b 1

set "WINDOW="
if /I "%~2"=="--windowed" set "WINDOW=--windowed"
if /I "%~2"=="--hidden" set "WINDOW=--hidden"
for %%S in (city pursuit blast rollover crash push coast lake weight boat) do (
    echo Medindo %%S...
    "%GAME%" --benchmark "%FRAMES%" --scene %%S %WINDOW% --report "benchmarks\%%S.txt"
    if errorlevel 1 exit /b 1
)
echo Relatorios: "%CD%\benchmarks"
