@echo off
if defined VCVARSALL goto build
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" goto missing
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || exit /b 1
for /f "usebackq tokens=*" %%i in (`vswhere.exe -latest -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARSALL=%%i\VC\Auxiliary\Build\vcvarsall.bat"
popd
:build
if not exist "%VCVARSALL%" goto missing
call "%VCVARSALL%" x86
exit /b %errorlevel%
:missing
echo Install VS 2022 C++ tools or set VCVARSALL to the path of vcvarsall.bat.
exit /b 1
