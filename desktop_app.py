"""
OS Virtual File System Studio - Windows Desktop Application Launcher
Runs the FastAPI VFS backend and renders a standalone desktop window using Microsoft Edge WebView2.
"""

import sys
import os

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
os.chdir(BASE_DIR)
if BASE_DIR not in sys.path:
    sys.path.insert(0, BASE_DIR)

# Ensure valid stdout/stderr for GUI/pythonw execution
log_file = os.path.join(BASE_DIR, "vfs_studio.log")
if sys.stdout is None:
    try:
        sys.stdout = open(log_file, "a", encoding="utf-8")
    except Exception:
        sys.stdout = open(os.devnull, "w", encoding="utf-8")
if sys.stderr is None:
    try:
        sys.stderr = open(log_file, "a", encoding="utf-8")
    except Exception:
        sys.stderr = open(os.devnull, "w", encoding="utf-8")

import time
import socket
import threading
import subprocess
import urllib.request
import webview
import uvicorn
from server import app, ensure_vfs_mounted

APP_TITLE = "OS Virtual File System Studio"
WINDOW_WIDTH = 1360
WINDOW_HEIGHT = 880
MIN_WIDTH = 980
MIN_HEIGHT = 650


def find_available_port(start_port: int = 8000) -> int:
    for p in range(start_port, start_port + 50):
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
                s.bind(('127.0.0.1', p))
                return p
        except OSError:
            continue
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


class ServerThread(threading.Thread):
    def __init__(self, host: str, port: int):
        super().__init__(daemon=True)
        self.host = host
        self.port = port
        self.config = uvicorn.Config(
            app=app,
            host=host,
            port=port,
            log_level="error",
            access_log=False
        )
        self.server = uvicorn.Server(config=self.config)

    def run(self):
        try:
            self.server.run()
        except Exception as e:
            print(f"[ERROR] Uvicorn failed to run: {e}", file=sys.stderr)

    def stop(self):
        self.server.should_exit = True


def wait_for_server(url: str, timeout: float = 12.0) -> bool:
    start = time.time()
    while time.time() - start < timeout:
        try:
            req = urllib.request.Request(url, headers={'User-Agent': 'VFSStudio/1.0'})
            with urllib.request.urlopen(req, timeout=1.0) as resp:
                if resp.status == 200:
                    return True
        except Exception:
            pass
        time.sleep(0.15)
    return False


def launch_edge_app_mode(url: str):
    """Fallback if pywebview fails: run Microsoft Edge in standalone App Window mode."""
    candidates = [
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe"
    ]
    for exe in candidates:
        if os.path.exists(exe):
            cmd = [exe, f"--app={url}", f"--window-size={WINDOW_WIDTH},{WINDOW_HEIGHT}"]
            proc = subprocess.Popen(cmd)
            proc.wait()
            return True
    return False


def main():
    # 1. Ensure C backend and disk are mounted
    base_dir = os.path.dirname(os.path.abspath(__file__))
    os.chdir(base_dir)
    ensure_vfs_mounted()

    # 2. Select port and start backend server
    host = "127.0.0.1"
    port = find_available_port(8000)
    server_thread = ServerThread(host, port)
    server_thread.start()

    url = f"http://{host}:{port}"
    if not wait_for_server(url):
        print(f"Error: Server failed to start on {url}", file=sys.stderr)
        sys.exit(1)

    icon_path = os.path.join(base_dir, "vfs_studio.ico")
    if not os.path.exists(icon_path):
        icon_path = None

    # 3. Launch native desktop window
    try:
        window = webview.create_window(
            title=APP_TITLE,
            url=url,
            width=WINDOW_WIDTH,
            height=WINDOW_HEIGHT,
            min_size=(MIN_WIDTH, MIN_HEIGHT),
            text_select=True,
            zoomable=True,
            background_color="#070a12"
        )
        webview.start(icon=icon_path)
    except Exception as e:
        print(f"[WARN] Native WebView failed ({e}). Falling back to Edge App Window...", file=sys.stderr)
        if not launch_edge_app_mode(url):
            # Final fallback: default browser
            import webbrowser
            webbrowser.open(url)
            try:
                while True:
                    time.sleep(1)
            except KeyboardInterrupt:
                pass
    finally:
        server_thread.stop()
        time.sleep(0.3)
        os._exit(0)


if __name__ == "__main__":
    main()
