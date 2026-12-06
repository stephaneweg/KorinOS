@echo off
rem Cortex : l'installer pour ce compte, sans droits d'administrateur (install.ps1 ; voir LISEZMOI.txt).
rem Desinstaller : Parametres de Windows, Applications installees, Cortex.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
if errorlevel 1 pause
