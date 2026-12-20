@echo off
setlocal
cd /d "%~dp0" || exit /b 1
call :compile x86
if errorlevel 1 exit /b 1
call :compile x64
if errorlevel 1 exit /b 1
exit /b 0
:compile
setlocal
call ci\vs2022.cmd %1
if errorlevel 1 exit /b 1
cl /nologo /EHsc /O2 /MT /D_CRT_SECURE_NO_WARNINGS /FeUVQConv-%1.exe Src\UVQConv.cpp
if errorlevel 1 exit /b 1
echo UVQConv-%1.exe built OK.
exit /b 0
