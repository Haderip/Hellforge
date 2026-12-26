@echo off
setlocal EnableExtensions

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Release"

set "SCRIPT_DIR=%~dp0"
if "%SCRIPT_DIR:~-1%"=="\" set "SCRIPT_DIR=%SCRIPT_DIR:~0,-1%"

set "VS_ROOT="
if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" (
    set "VS_ROOT=C:\Program Files\Microsoft Visual Studio\2022\Community"
)
if not defined VS_ROOT if exist "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvarsall.bat" (
    set "VS_ROOT=C:\Program Files\Microsoft Visual Studio\2022\Professional"
)
if not defined VS_ROOT if exist "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat" (
    set "VS_ROOT=C:\Program Files\Microsoft Visual Studio\2022\Enterprise"
)
if not defined VS_ROOT if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" (
    set "VS_ROOT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
)

if not defined VS_ROOT (
    echo [ERROR] Could not locate Visual Studio 2022 with vcvarsall.bat.
    exit /b 1
)

set "VCVARS=%VS_ROOT%\VC\Auxiliary\Build\vcvarsall.bat"

set "CMAKE_EXE="
where cmake >nul 2>nul
if not errorlevel 1 (
    for /f "delims=" %%I in ('where cmake') do (
        if not defined CMAKE_EXE set "CMAKE_EXE=%%I"
    )
)
if not defined CMAKE_EXE if exist "%VS_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" (
    set "CMAKE_EXE=%VS_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
)
if not defined CMAKE_EXE (
    echo [ERROR] Could not locate cmake.exe on PATH or inside Visual Studio 2022.
    exit /b 1
)

set "NINJA_EXE="
if exist "%VS_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" (
    set "NINJA_EXE=%VS_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
)
if not defined NINJA_EXE (
    where ninja >nul 2>nul
    if not errorlevel 1 (
        for /f "delims=" %%I in ('where ninja') do (
            if not defined NINJA_EXE set "NINJA_EXE=%%I"
        )
    )
)
if not defined NINJA_EXE (
    echo [ERROR] Could not locate ninja.exe inside Visual Studio 2022 or on PATH.
    exit /b 1
)

echo [INFO] Initializing MSVC x64_x86 ^(Win32 target^) environment from "%VS_ROOT%"...
call "%VCVARS%" x64_x86
if errorlevel 1 (
    echo [ERROR] Failed to initialize MSVC x64_x86 environment.
    exit /b 1
)

echo [INFO] Using CMake: "%CMAKE_EXE%"
echo [INFO] Using Ninja: "%NINJA_EXE%"
echo [INFO] Configuring Win32 ^(x86^) project ^(%CONFIG%^)...
"%CMAKE_EXE%" -S "%SCRIPT_DIR%" -B "%SCRIPT_DIR%\build" -G Ninja -DCMAKE_MAKE_PROGRAM="%NINJA_EXE%" -DCMAKE_BUILD_TYPE=%CONFIG% -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_POLICY_DEFAULT_CMP0141=NEW -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    exit /b 1
)

echo [INFO] Building Hellforge ^(%CONFIG%, Win32^)...
"%CMAKE_EXE%" --build "%SCRIPT_DIR%\build" --parallel
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

echo [OK] Build succeeded: "%SCRIPT_DIR%\build\bin\%CONFIG%\Hellforge.dll"
echo [OK] Config copied to: "%SCRIPT_DIR%\build\bin\%CONFIG%\config\"
exit /b 0
