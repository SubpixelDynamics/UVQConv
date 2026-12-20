@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if defined VCVARSALL goto build
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" goto missing
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || exit /b 1
for /f "usebackq tokens=*" %%i in (`vswhere.exe -latest -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARSALL=%%i\VC\Auxiliary\Build\vcvarsall.bat"
popd
:build
if not exist "%VCVARSALL%" goto missing
call :compile x86
if errorlevel 1 exit /b 1
call :compile x64
if errorlevel 1 exit /b 1
exit /b 0
:compile
setlocal
call "%VCVARSALL%" %1
if errorlevel 1 exit /b 1
cl /nologo /EHsc /O2 /MT /D_CRT_SECURE_NO_WARNINGS /FeUVQConv-%1.exe Src\UVQConv.cpp
if errorlevel 1 exit /b 1
echo UVQConv-%1.exe built OK.
exit /b 0
:missing
echo Install VS 2022 C++ tools or set VCVARSALL to the path of vcvarsall.bat.
exit /b 1
