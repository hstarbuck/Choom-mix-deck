@echo off
title CHOOM MI-01 Analyzer Prototype
cd /d "%~dp0"
echo CHOOM MI-01 Analyzer Prototype
echo ==============================
echo Running generated-signal tests. No music files are opened.
echo.
mi01_synthetic_baseline.exe
echo.
echo Test process finished. Press any key to close this window.
pause >nul
