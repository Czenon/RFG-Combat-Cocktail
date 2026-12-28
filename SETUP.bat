@echo off
title Red Faction Guerrilla mods
if not exist "%~dp0files\setup.ps1" (
    echo.
    echo   The files of the mods are missing. If this is a zip, unpack the whole folder first,
    echo   then start SETUP.bat from the unpacked folder.
    echo.
    pause
    exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0files\setup.ps1"
