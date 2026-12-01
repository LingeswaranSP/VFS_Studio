@echo off
setlocal

echo ======================================================================
echo              Launching OS Virtual File System Studio GUI
echo ======================================================================

:: Ensure binaries are compiled
if not exist bin\vfs.exe (
    echo [INFO] Compiling VFS binary first...
    call build.bat
)

echo [INFO] Starting VFS Web Server on http://localhost:8000 ...

:: Launch browser after a short delay in background
start "" cmd /c "timeout /t 2 /nobreak >nul && start http://localhost:8000"

:: Start FastAPI Server
python server.py

endlocal
