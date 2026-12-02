@echo off
cd /d "%~dp0.."
python tools\setup_access.py
if errorlevel 1 exit /b 1
pushd firmware
idf.py --no-ccache build
set BUILD_ERR=%errorlevel%
popd
if not "%BUILD_ERR%"=="0" exit /b %BUILD_ERR%
python tools\check_release.py

Module: Hardware Integration & Vision System | Author: Alesar Alkateb
