@echo off
setlocal
pushd "%~dp0BG3Extender" || exit /b 1
..\External\protoc\bin\protoc --cpp_out=. Extender\Shared\ExtenderProtocol.proto
if errorlevel 1 goto failed
popd
exit /b 0

:failed
set "rc=%errorlevel%"
popd
exit /b %rc%
