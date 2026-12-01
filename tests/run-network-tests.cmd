@echo off
setlocal
if not defined VSCMD_VER (
  echo Run this script from a Visual Studio Developer Command Prompt.
  exit /b 1
)
pushd "%~dp0.."
if not exist tests\bin mkdir tests\bin
cl /nologo /std:c++17 /EHsc /W4 /WX tests\network_traffic_tests.cpp /Fo:tests\bin\network_traffic_tests.obj /Fe:tests\bin\network_traffic_tests.exe
if errorlevel 1 (popd & exit /b 1)
tests\bin\network_traffic_tests.exe
set "test_result=%errorlevel%"
popd
exit /b %test_result%
