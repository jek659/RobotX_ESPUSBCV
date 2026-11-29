@echo off
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 goto python
py -3 package_release.py %*
goto done
:python
python package_release.py %*
:done
pause
