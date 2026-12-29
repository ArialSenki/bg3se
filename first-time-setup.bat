@echo off
setlocal
pushd "%~dp0" || exit /b 1
call pull-externals.bat
if not "%errorlevel%"=="0" goto failed
call generate-property-maps.bat
if not "%errorlevel%"=="0" goto failed
call generate-proto.bat
if not "%errorlevel%"=="0" goto failed
popd
exit /b 0

:failed
set "rc=%errorlevel%"
popd
exit /b %rc%
