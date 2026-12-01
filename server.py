"""
Virtual File System (VFS) Web Server & REST API (Windows Version)
Bridges the C VFS engine & binary disk image to the native Windows GUI.
"""

import os
import struct
import subprocess
from fastapi import FastAPI, HTTPException, Query
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse, HTMLResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel

app = FastAPI(title="OS Virtual File System Studio", version="1.0.0")

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
WEB_DIR = os.path.join(BASE_DIR, "web")
DISK_PATH = os.path.join(BASE_DIR, "fs_disk.bin")
VFS_EXE = os.path.join(BASE_DIR, "bin", "vfs.exe")

FS_MAGIC = 0x56465331
FS_BLOCK_SIZE = 512


def ensure_vfs_mounted():
    """Ensure disk exists and vfs executable is available."""
    if not os.path.exists(VFS_EXE):
        subprocess.run(["build.bat"], cwd=BASE_DIR, shell=True)
    if not os.path.exists(DISK_PATH):
        subprocess.run([VFS_EXE], input=b"mkfs fs_disk.bin 2048\nexit\n", cwd=BASE_DIR)


def execute_vfs_command(cmd_string: str) -> str:
    """Execute one or more commands inside vfs engine and return stdout."""
    ensure_vfs_mounted()
    payload = f"{cmd_string}\nexit\n".encode("utf-8")
    proc = subprocess.run(
        [VFS_EXE],
        input=payload,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        cwd=BASE_DIR
    )
    output = proc.stdout.decode("utf-8", errors="replace")

    # Strip the shell banner if present
    lines = output.splitlines()
    clean_lines = []
    capture = False
    for line in lines:
        if "Type 'help'" in line:
            capture = True
            continue
        if not capture:
            continue
        if "[Auto-Init]" in line or "Exiting VFS" in line:
            continue
        stripped = line
        if stripped.startswith("vfs:"):
            idx = stripped.find("$ ")
            if idx != -1:
                stripped = stripped[idx + 2:].strip()
                if not stripped:
                    continue
        clean_lines.append(stripped)
    return "\n".join(clean_lines).strip()


def read_disk_metadata():
    """Read superblock metadata from the binary disk image."""
    if not os.path.exists(DISK_PATH):
        ensure_vfs_mounted()

    with open(DISK_PATH, "rb") as f:
        sb_data = f.read(FS_BLOCK_SIZE)
        if len(sb_data) < 52:
            return None

        magic, block_size, total_blocks, free_blocks, total_inodes, free_inodes, \
        in_bm_blk, dt_bm_blk, in_tbl_start, in_tbl_blks, dt_blk_start, dt_blk_cnt, root_in = \
            struct.unpack("<13I", sb_data[:52])

        if magic != FS_MAGIC:
            return None

        return {
            "magic": hex(magic),
            "block_size": block_size,
            "total_blocks": total_blocks,
            "free_blocks": free_blocks,
            "used_blocks": dt_blk_cnt - free_blocks,
            "total_inodes": total_inodes,
            "free_inodes": free_inodes,
            "used_inodes": total_inodes - free_inodes,
            "data_blocks_start": dt_blk_start,
            "data_blocks_count": dt_blk_cnt,
        }


# Request models
class FileWriteRequest(BaseModel):
    path: str
    content: str
    append: bool = False

class MkdirRequest(BaseModel):
    path: str

class RenameRequest(BaseModel):
    src: str
    dest: str

class UploadRequest(BaseModel):
    path: str
    content: str

class CommandRequest(BaseModel):
    command: str

class FormatRequest(BaseModel):
    blocks: int = 2048


# REST API Endpoints
@app.get("/api/info")
def get_info():
    meta = read_disk_metadata()
    if not meta:
        raise HTTPException(status_code=500, detail="Unable to read disk metadata")

    used_bytes = meta["used_blocks"] * meta["block_size"]
    total_bytes = meta["total_blocks"] * meta["block_size"]

    return {
        "status": "mounted",
        "block_size": meta["block_size"],
        "total_blocks": meta["total_blocks"],
        "used_blocks": meta["used_blocks"],
        "free_blocks": meta["free_blocks"],
        "used_bytes": used_bytes,
        "total_bytes": total_bytes,
        "used_percent": round((meta["used_blocks"] / meta["data_blocks_count"]) * 100, 2),
        "total_inodes": meta["total_inodes"],
        "used_inodes": meta["used_inodes"],
        "free_inodes": meta["free_inodes"],
    }


@app.get("/api/list")
def list_directory(path: str = "/"):
    """Get contents of a directory."""
    raw = execute_vfs_command(f"ls -l {path}")
    lines = raw.splitlines()

    entries = []
    header_found = False
    for line in lines:
        if "--------------------------------------------------" in line:
            header_found = True
            continue
        if header_found and line.strip() and not line.startswith("Total entries"):
            parts = line.split(maxsplit=6)
            if len(parts) >= 7:
                iid, perm, size, blocks, mod_date, mod_time, name = parts
                clean_name = name.strip().rstrip("/")
                if clean_name in (".", ".."):
                    continue
                is_dir = perm.startswith("d")
                entries.append({
                    "inode": int(iid) if iid.isdigit() else 0,
                    "permissions": perm,
                    "size": int(size) if size.isdigit() else 0,
                    "blocks": int(blocks) if blocks.isdigit() else 0,
                    "modified": f"{mod_date} {mod_time}",
                    "name": clean_name,
                    "is_dir": is_dir,
                    "path": f"{path.rstrip('/')}/{clean_name}" if path != "/" else f"/{clean_name}"
                })

    return {"path": path, "entries": entries}


@app.get("/api/file")
def read_file(path: str):
    """Read file content and metadata."""
    stat_out = execute_vfs_command(f"stat {path}")
    cat_out = execute_vfs_command(f"cat {path}")
    return {"path": path, "content": cat_out, "stat": stat_out}


@app.post("/api/file")
def write_file(req: FileWriteRequest):
    """Create or write to a file."""
    safe_content = req.content.replace('"', '\\"')
    cmd = "append" if req.append else "write"
    output = execute_vfs_command(f'{cmd} {req.path} "{safe_content}"')
    return {"status": "success", "output": output}


@app.post("/api/mkdir")
def make_directory(req: MkdirRequest):
    """Create a new directory."""
    output = execute_vfs_command(f"mkdir {req.path}")
    return {"status": "success", "output": output}


@app.post("/api/rename")
def rename_item(req: RenameRequest):
    """Move or rename a file or directory."""
    output = execute_vfs_command(f'mv "{req.src}" "{req.dest}"')
    return {"status": "success", "output": output}


@app.post("/api/upload")
def upload_file(req: UploadRequest):
    """Write an uploaded host file into VFS."""
    safe_content = req.content.replace('"', '\\"')
    output = execute_vfs_command(f'write "{req.path}" "{safe_content}"')
    return {"status": "success", "output": output}


@app.delete("/api/file")
def delete_file(path: str = Query(...)):
    """Delete a regular file."""
    output = execute_vfs_command(f"rm {path}")
    return {"status": "success", "output": output}


@app.delete("/api/dir")
def delete_directory(path: str = Query(...), recursive: bool = False):
    """Delete a directory."""
    cmd = f"rm -r {path}" if recursive else f"rmdir {path}"
    output = execute_vfs_command(cmd)
    return {"status": "success", "output": output}


@app.post("/api/cmd")
def run_command(req: CommandRequest):
    """Run an arbitrary VFS shell command."""
    output = execute_vfs_command(req.command)
    return {"command": req.command, "output": output}


@app.post("/api/format")
def format_disk(req: FormatRequest):
    """Reformat virtual disk."""
    output = execute_vfs_command(f"mkfs fs_disk.bin {req.blocks}")
    return {"status": "formatted", "blocks": req.blocks, "output": output}


# Serve static web frontend
if os.path.exists(WEB_DIR):
    app.mount("/static", StaticFiles(directory=WEB_DIR), name="static")

@app.get("/")
def serve_index():
    index_path = os.path.join(WEB_DIR, "index.html")
    if os.path.exists(index_path):
        return FileResponse(index_path)
    return HTMLResponse("<h2>Frontend building in progress...</h2>")


if __name__ == "__main__":
    import uvicorn
    ensure_vfs_mounted()
    print("\n=======================================================")
    print("   OS Virtual File System Studio GUI Server Started!   ")
    print("   Open your browser at: http://localhost:8000         ")
    print("=======================================================\n")
    uvicorn.run("server:app", host="127.0.0.1", port=8000, reload=False)
