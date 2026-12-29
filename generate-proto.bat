@echo off
setlocal
pushd "%~dp0BG3Extender" || exit /b 1
..\External\protoc\bin\protoc --proto_path=Extender\Shared --cpp_out=Extender\Shared Extender\Shared\ExtenderProtocol.proto
if not "%errorlevel%"=="0" goto failed
popd
exit /b 0

:failed
set "rc=%errorlevel%"
popd
exit /b %rc%
