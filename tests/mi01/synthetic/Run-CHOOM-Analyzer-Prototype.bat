@echo off
setlocal
title CHOOM MI-01 Analyzer Prototype
cd /d "%~dp0"
echo CHOOM MI-01 Analyzer Prototype
echo ==============================
echo Running generated-signal tests. No music files are opened.
echo.

if not exist "%~dp0mi01_synthetic_baseline.exe" (
  echo ERROR: The test executable is missing.
  echo Make sure you extracted the entire ZIP, not just this BAT file.
  echo.
  goto finished
)

"%~dp0mi01_synthetic_baseline.exe"
set "test_exit=%errorlevel%"
echo.
if not "%test_exit%"=="0" (
  echo ERROR: The test executable exited with code %test_exit%.
  echo If Windows showed a missing DLL or security warning, note the exact message.
) else (
  echo Test executable finished successfully.
)

:finished
echo.
echo Press any key to close this window.
pause >nul
endlocal
