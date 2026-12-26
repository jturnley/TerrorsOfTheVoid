@echo off
rem Builds TerrorsOfTheVoid.dll and the offline tests, and runs the tests. VCPKG_ROOT must point to a vcpkg checkout.
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -version [17.0^,18.0^) -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH (
	echo Visual Studio 2022 C++ build tools not found.
	exit /b 1
)
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if defined TERRORS_VCPKG_ROOT set "VCPKG_ROOT=%TERRORS_VCPKG_ROOT%"
if not defined VCPKG_ROOT set "VCPKG_ROOT=%VSPATH%\VC\vcpkg"
cmake -S . -B build\release -G Ninja -DCMAKE_BUILD_TYPE=Release ^
	"-DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" ^
	-DVCPKG_TARGET_TRIPLET=x64-windows-static-md -DVCPKG_HOST_TRIPLET=x64-windows-static-md ^
	-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL %* || exit /b 1
cmake --build build\release -j 10 || exit /b 1
ctest --test-dir build\release --output-on-failure || exit /b 1
