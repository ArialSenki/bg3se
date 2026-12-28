@echo off
setlocal
pushd "%~dp0BG3Extender" || exit /b 1
python make_enumerations.py
if errorlevel 1 goto failed
python make_events.py
if errorlevel 1 goto failed
python make_property_map.py
if errorlevel 1 goto failed
popd
exit /b 0

:failed
set "rc=%errorlevel%"
popd
exit /b %rc%
