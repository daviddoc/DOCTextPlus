@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0medir-memoria.ps1" %*
pause
