@echo off
setlocal
pushd "%~dp0" || exit /b 1
call pull-externals.bat
if errorlevel 1 goto failed
call generate-property-maps.bat
if errorlevel 1 goto failed
call generate-proto.bat
if errorlevel 1 goto failed
popd
pause
exit /b 0

:failed
set "rc=%errorlevel%"
popd
exit /b %rc%
