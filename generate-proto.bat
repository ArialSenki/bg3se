pushd .

cd BG3Extender\Extender\Shared
..\..\..\External\protoc\bin\protoc --cpp_out=. ExtenderProtocol.proto

popd
