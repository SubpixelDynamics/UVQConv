@echo off
setlocal
set "PYTHONOPTIMIZE="
cd /d "%~dp0.." || exit /b 1
call BUILD-WIN10.BAT || exit /b 1
call ci\vs2022.cmd x86 || exit /b 1
cl /nologo /O2 /MT /EHsc /D_CRT_SECURE_NO_WARNINGS tests\encoder.cpp || exit /b 1
encoder.exe || exit /b 1
for %%T in (package palette paths coverage stress) do (
    python -B tests\%%T.py || exit /b 1
)
exit /b 0
