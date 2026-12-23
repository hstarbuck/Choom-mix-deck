@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if %errorlevel%==0 goto usepy
where python >nul 2>nul
if %errorlevel%==0 goto usepython
echo Python 3 was not found. Install Python 3 and enable the py launcher or python command.
echo No PowerShell is required. You can also open index.html directly in a WebGPU-capable browser.
pause
exit /b 1
:usepy
start "CHOOM Wall Field Lab server" cmd /c "py -3 -m http.server 8765 --bind 127.0.0.1"
goto openbrowser
:usepython
start "CHOOM Wall Field Lab server" cmd /c "python -m http.server 8765 --bind 127.0.0.1"
:openbrowser
timeout /t 2 /nobreak >nul
start "" "http://127.0.0.1:8765/index.html"
echo CHOOM Wall Field Lab is running at http://127.0.0.1:8765/index.html
echo Close the server command window to stop it.