@echo off
setlocal

echo ======================================================================
echo              Operating Systems: Virtual File System Build
echo ======================================================================

if not exist bin mkdir bin

echo [1/3] Compiling Virtual File System Shell (bin\vfs.exe)...
gcc -Wall -Wextra -std=c99 -Iinclude -O2 src\disk.c src\bitmap.c src\vfs.c src\allocation_sim.c src\shell.c src\main.c -o bin\vfs.exe
if %ERRORLEVEL% neq 0 (
    echo [ERROR] Compilation of vfs.exe failed!
    exit /b %ERRORLEVEL%
)

echo [2/3] Compiling Test Suite (bin\test_fs.exe)...
gcc -Wall -Wextra -std=c99 -Iinclude -O2 src\disk.c src\bitmap.c src\vfs.c src\allocation_sim.c tests\test_fs.c -o bin\test_fs.exe
if %ERRORLEVEL% neq 0 (
    echo [ERROR] Compilation of test_fs.exe failed!
    exit /b %ERRORLEVEL%
)

echo [3/3] Compiling Windows App Launcher (VFS_Studio.exe)...
windres launcher.rc -O coff -o launcher.res 2>nul
if exist launcher.res (
    gcc -Wall -Wextra -O2 -mwindows launcher.c launcher.res -o VFS_Studio.exe
    del launcher.res >nul 2>&1
) else (
    gcc -Wall -Wextra -O2 -mwindows launcher.c -o VFS_Studio.exe
)
if %ERRORLEVEL% neq 0 (
    echo [WARN] Compilation of VFS_Studio.exe failed, you can still run via desktop_app.py.
)

echo [SUCCESS] All binaries compiled successfully!

if "%1"=="test" (
    echo.
    echo Running automated test suite:
    bin\test_fs.exe
) else if "%1"=="demo" (
    echo.
    echo Running automated demo:
    bin\vfs.exe tests\demo_script.txt
) else (
    echo.
    echo Usage:
    echo   build.bat          - Build all executables
    echo   build.bat test     - Build and execute test suite
    echo   build.bat demo     - Build and run batch demonstration
    echo   bin\vfs.exe        - Launch interactive shell
)

endlocal
