@echo off
cd /d "%~dp0"
where python >nul 2>nul
if errorlevel 1 (
  set "PY=py"
) else (
  set "PY=python"
)
if "%~1"=="" (
  echo Uso: iniciar.bat COM3
  %PY% monitor.py --list
  pause
  exit /b 1
)
%PY% monitor.py --port "%~1"
