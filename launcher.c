#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    // 1. Get Application Directory
    wchar_t exePath[MAX_PATH];
    if (!GetModuleFileNameW(NULL, exePath, MAX_PATH)) {
        MessageBoxW(NULL, L"Failed to determine application path.", L"VFS Studio Error", MB_ICONERROR);
        return 1;
    }

    wchar_t *lastSlash = wcsrchr(exePath, L'\\');
    if (lastSlash) {
        *lastSlash = L'\0';
    }
    SetCurrentDirectoryW(exePath);

    // 2. Locate Python executable (pythonw.exe preferred)
    wchar_t pythonExe[MAX_PATH] = L"";
    if (SearchPathW(NULL, L"pythonw.exe", NULL, MAX_PATH, pythonExe, NULL) == 0) {
        if (SearchPathW(NULL, L"python.exe", NULL, MAX_PATH, pythonExe, NULL) == 0) {
            wchar_t localApp[MAX_PATH] = L"";
            if (GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH) > 0) {
                const wchar_t *pyVersions[] = { L"Python314", L"Python313", L"Python312", L"Python311" };
                for (size_t i = 0; i < sizeof(pyVersions) / sizeof(pyVersions[0]); i++) {
                    wchar_t candidate[MAX_PATH];
                    swprintf(candidate, MAX_PATH, L"%s\\Programs\\Python\\%s\\pythonw.exe", localApp, pyVersions[i]);
                    if (GetFileAttributesW(candidate) != INVALID_FILE_ATTRIBUTES) {
                        wcscpy(pythonExe, candidate);
                        break;
                    }
                    swprintf(candidate, MAX_PATH, L"%s\\Programs\\Python\\%s\\python.exe", localApp, pyVersions[i]);
                    if (GetFileAttributesW(candidate) != INVALID_FILE_ATTRIBUTES) {
                        wcscpy(pythonExe, candidate);
                        break;
                    }
                }
            }

            if (wcslen(pythonExe) == 0) {
                const wchar_t *fallbackPaths[] = {
                    L"C:\\Program Files\\Python314\\pythonw.exe",
                    L"C:\\Program Files\\Python313\\pythonw.exe",
                    L"C:\\Program Files\\Python312\\pythonw.exe",
                    L"C:\\Program Files\\Python311\\pythonw.exe",
                    L"C:\\Program Files\\Python314\\python.exe",
                    L"C:\\Program Files\\Python313\\python.exe",
                    L"C:\\Program Files\\Python312\\python.exe"
                };
                for (size_t i = 0; i < sizeof(fallbackPaths) / sizeof(fallbackPaths[0]); i++) {
                    if (GetFileAttributesW(fallbackPaths[i]) != INVALID_FILE_ATTRIBUTES) {
                        wcscpy(pythonExe, fallbackPaths[i]);
                        break;
                    }
                }
            }
        }
    }

    if (wcslen(pythonExe) == 0) {
        MessageBoxW(NULL, L"Could not locate pythonw.exe or python.exe.\nPlease ensure Python is installed and added to PATH.", L"VFS Studio Launch Error", MB_ICONERROR);
        return 1;
    }

    // 3. Prepare command line
    wchar_t scriptPath[MAX_PATH];
    swprintf(scriptPath, MAX_PATH, L"%s\\desktop_app.py", exePath);

    wchar_t cmdLine[2048];
    swprintf(cmdLine, 2048, L"\"%s\" \"%s\"", pythonExe, scriptPath);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    ZeroMemory(&pi, sizeof(pi));

    // Determine creation flags
    DWORD creationFlags = 0;
    // Only pass CREATE_NO_WINDOW if falling back to python.exe (console), not pythonw.exe
    if (wcsstr(pythonExe, L"pythonw.exe") == NULL) {
        creationFlags = CREATE_NO_WINDOW;
    }

    BOOL success = CreateProcessW(
        pythonExe,
        cmdLine,
        NULL,
        NULL,
        FALSE,
        creationFlags,
        NULL,
        exePath,
        &si,
        &pi
    );

    if (!success) {
        // Fallback without lpApplicationName
        success = CreateProcessW(
            NULL,
            cmdLine,
            NULL,
            NULL,
            FALSE,
            creationFlags,
            NULL,
            exePath,
            &si,
            &pi
        );
    }

    if (!success) {
        wchar_t errMsg[256];
        swprintf(errMsg, 256, L"Failed to start desktop app. (Error code: %lu)", GetLastError());
        MessageBoxW(NULL, errMsg, L"VFS Studio Launch Error", MB_ICONERROR);
        return 1;
    }

    // Detach and close handles so launcher exits cleanly
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    return 0;
}
