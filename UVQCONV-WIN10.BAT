@echo off
setlocal
set "BIN=UVQConv-x86.exe"
if /I "%PROCESSOR_ARCHITECTURE%"=="AMD64" set "BIN=UVQConv-x64.exe"
if /I "%PROCESSOR_ARCHITEW6432%"=="AMD64" set "BIN=UVQConv-x64.exe"
if not exist "%~dp0%BIN%" set "BIN=UVQConv-x86.exe"
"%~dp0%BIN%" %*
exit /b %ERRORLEVEL%
