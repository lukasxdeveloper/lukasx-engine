@echo off
setlocal
if not defined LUKASX_BUILD_DIR set "LUKASX_BUILD_DIR=%~dp0build"
set "VSLANG=1033"
if /I "%VSCMD_ARG_TGT_ARCH%"=="x64" goto :configure
set "LUKASX_VS="
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -all -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "LUKASX_VS=%%I"
if not defined LUKASX_VS (
  echo Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.
  exit /b 1
)
call "%LUKASX_VS%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
:configure
cmake -S "%~dp0." -B "%LUKASX_BUILD_DIR%" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release %*
if errorlevel 1 exit /b 1
cmake --build "%LUKASX_BUILD_DIR%"
exit /b %errorlevel%
