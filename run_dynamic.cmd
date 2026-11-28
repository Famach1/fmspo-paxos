@echo off
rem ЛР № 4: динамический анализ. Сборка (Release и AddressSanitizer), серии
rem запусков всех сценариев и характерные трассы. Результаты: reports\dynamic
setlocal
chcp 65001 >nul
set "ROOT=%~dp0"
set "OUT=%ROOT%reports\dynamic"
set "RUNS=%~1"
if "%RUNS%"=="" set "RUNS=10000"
set "VSROOT=C:\Program Files\Microsoft Visual Studio\18\Insiders"
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 || exit /b 1
pushd "%ROOT%"
if not exist build\asan mkdir build\asan
if not exist "%OUT%" mkdir "%OUT%"

echo [1/4] Release: /O2
cl /nologo /std:c++20 /W4 /permissive- /EHsc /O2 /Fo:build\ /Fe:build\paxos_sim.exe src\main.cpp > "%OUT%\build_release.log" 2>&1 || exit /b 1
echo [2/4] ASan: /fsanitize=address /Zi /Od
cl /nologo /std:c++20 /W4 /permissive- /EHsc /fsanitize=address /Zi /Od /Fo:build\asan\ /Fd:build\asan\ /Fe:build\asan\paxos_sim_asan.exe src\main.cpp > "%OUT%\build_asan.log" 2>&1 || exit /b 1

echo [3/4] Серии: %RUNS% запусков на сценарий (Release), 1000 (ASan)
build\paxos_sim.exe --runs %RUNS% --seed 1 > "%OUT%\series.csv"
build\asan\paxos_sim_asan.exe --runs 1000 --seed 1 > "%OUT%\series_asan.csv" 2> "%OUT%\asan_stderr.log"
echo ASan exit code: %ERRORLEVEL% >> "%OUT%\asan_stderr.log"

echo [4/4] Трассы
build\paxos_sim.exe --trace N1 1 "%OUT%\trace_N1_seed1.txt"
build\paxos_sim.exe --trace B2 1 "%OUT%\trace_B2_seed1.txt"
build\paxos_sim.exe --trace S1 1 "%OUT%\trace_S1_seed1.txt"
for /f "tokens=1,12 delims=;" %%a in ('findstr /b "X2 X4 X5" "%OUT%\series.csv"') do (
  for /f "tokens=1" %%s in ("%%b") do build\paxos_sim.exe --trace %%a %%s "%OUT%\trace_%%a_seed%%s.txt"
)
popd
type "%OUT%\series.csv"
exit /b 0
