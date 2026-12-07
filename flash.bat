@echo off
cd /d "%~dp0"

cmake --build --preset Debug
if errorlevel 1 exit /b 1

openocd -f openocd.cfg -c "program build/Debug/mini_rtos.elf verify reset exit"
