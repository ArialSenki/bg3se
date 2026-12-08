pushd .

cd BG3Extender

..\External\protoc\bin\protoc --cpp_out=. Extender\Shared\ExtenderProtocol.proto

popd
