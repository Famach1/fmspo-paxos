@echo off
rem ЛР № 2: воспроизводимый запуск статических проверок прототипа Paxos.
rem Использование: run_static.cmd [каталог_отчетов]   (по умолчанию reports)
setlocal
chcp 65001 >nul
set "ROOT=%~dp0"
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%ROOT%reports"
if not exist "%OUT%" mkdir "%OUT%"

set "VSROOT=C:\Program Files\Microsoft Visual Studio\18\Insiders"
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "TIDY=%VSROOT%\VC\Tools\Llvm\x64\bin\clang-tidy.exe"

pushd "%ROOT%"
if not exist build mkdir build

echo [1/3] Сборка: cl /std:c++20 /W4 /permissive- /EHsc
cl /nologo /std:c++20 /W4 /permissive- /EHsc /Fo:build\ /Fe:build\paxos.exe src\main.cpp > "%OUT%\build.log" 2>&1
set BUILD_RC=%ERRORLEVEL%

echo [2/3] MSVC Code Analysis + C++ Core Check (rules: config\paxos.ruleset)
cl /nologo /std:c++20 /W4 /permissive- /EHsc /c /Fo:build\ src\main.cpp ^
   /analyze /analyze:plugin EspXEngine.dll /analyze:ruleset "%ROOT%config\paxos.ruleset" ^
   /analyze:rulesetdirectory "%VSROOT%\Team Tools\Static Analysis Tools\Rule Sets" ^
   /external:anglebrackets /external:W0 /analyze:external- ^
   /analyze:log:format:sarif /analyze:log "%OUT%\msvc.sarif" > "%OUT%\msvc_analyze.log" 2>&1

echo [3/3] clang-tidy (rules: .clang-tidy)
"%TIDY%" src\main.cpp -- -std=c++20 --target=x86_64-pc-windows-msvc -fms-compatibility > "%OUT%\clang_tidy.log" 2>&1

popd
echo Отчеты: %OUT%
exit /b %BUILD_RC%
