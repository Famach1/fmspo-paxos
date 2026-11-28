@echo off
rem ЛР № 3: воспроизводимый запуск TLC для всех конфигураций модели Paxos.
rem Использование: run_tlc.cmd [конфигурация]   (без параметра - все, кроме safety_b4)
rem Журналы: tla\logs\<конфигурация>.log
setlocal
chcp 65001 >nul
set "ROOT=%~dp0"
set "JAR=%ROOT%tools\tla2tools.jar"
pushd "%ROOT%tla"
if not exist logs mkdir logs
if not "%~1"=="" ( call :run %~1 & goto :end )
for %%c in (safety_b2 safety_b3 safety_b3_crash live_one live_nofair live_crash2 live_two mut_shared mut_shared_p3 mut_ignore mut_prepge mut_shared_ge mut_shared_ge_p3) do call :run %%c
:end
popd
exit /b 0

:run
echo === %1
rem Отдельный metadir для каждого запуска: параллельные прогоны не мешают друг другу.
java -XX:+UseParallelGC -Xmx8g -cp "%JAR%" tlc2.TLC -workers 8 -deadlock -metadir "states_%1" -config %1.cfg MC.tla > logs\%1.log 2>&1
if exist "states_%1" rmdir /s /q "states_%1"
findstr /C:"No error" /C:"violated" /C:"distinct states found, 0" /C:"depth of" logs\%1.log
exit /b 0
