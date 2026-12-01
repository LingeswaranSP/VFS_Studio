# VFS Studio

VFS Studio is a Windows-based operating systems project for exploring how a Unix-style file system stores files. Its C engine creates and mounts a disk image, manages inodes and free blocks, and supports hierarchical directories. Use the interactive shell, desktop app, or local browser interface to inspect the file system.

The disk image uses inode-based allocation. Separate shell demos compare contiguous, linked, and indexed allocation.

[Quickstart](#quickstart-on-windows) · [Shell commands](#interactive-shell-commands) · [Tests](#automated-test-suite)

## Quickstart on Windows

Install a Windows GCC toolchain such as MinGW-w64 and make sure `gcc` is on `PATH`. The build also uses `windres` when available to embed the launcher icon. The desktop and browser interfaces also need Python 3 on `PATH`.

Open Command Prompt and run the following commands.

```cmd
git clone https://github.com/LingeswaranSP/VFS_Studio.git
cd VFS_Studio
build.bat
```

### Interactive shell

```cmd
bin\vfs.exe
```

The shell creates `fs_disk.bin` on first run and mounts it automatically on subsequent runs. These commands create a directory and a file, show their metadata, and inspect disk usage.

```text
mkdir /notes
touch /notes/hello.txt
write /notes/hello.txt "Hello from VFS Studio"
cat /notes/hello.txt
stat /notes/hello.txt
tree /
df
exit
```

From the repository root, `build.bat test` builds and runs the automated tests. `build.bat demo` runs the [demo script](tests/demo_script.txt) on the current `fs_disk.bin`. Use a fresh checkout or a separate working directory with its own disk image for a clean demo.

### Desktop app

Install the Python dependencies and launch the app from the repository root.

```cmd
python -m pip install fastapi uvicorn pywebview
VFS_Studio.exe
```

`build.bat` generates `VFS_Studio.exe`. If the launcher fails to build or you installed the dependencies in a virtual environment, run `python desktop_app.py` with the Python interpreter that has the dependencies installed.

### Browser interface

```cmd
python -m pip install fastapi uvicorn
run_ui.bat
```

The server binds to [localhost:8000](http://localhost:8000). Reformatting resets the contents of the virtual disk.

## 🖥️ Windows Desktop GUI Features

1. **Native Windows Styling**:
   - Dark theme inspired by Windows 11 Fluent Design with system typography (`Segoe UI Variable` and `Cascadia Code`).
   - 100% self-contained with offline embedded SVG icons.

2. **File Explorer**:
   - Left sidebar with expandable folder hierarchy.
   - Breadcrumb navigation and parent directory jump.
   - Live search filter for instant matching.
   - File actions: Create, Rename, Delete, and Text Editor modal.
   - **Drag & Drop Host File Import**: Drag files from Windows Explorer directly into the VFS window.

3. **Integrated Shell Bar**:
   - Shell command input at the bottom to execute engine commands directly (`ls`, `df`, `tree`, `cat`, `alloc-demo`, `alloc-compare`).
   - Collapsible command output drawer.

4. **Disk Management**:
   - Real-time disk capacity, used bytes, and percentage usage in status bar.
   - One-click disk reformatting.

---

## 🎯 Project Objectives & Concepts Covered

1. **File Management**:
   - File Control Block (**FCB / Inode**): File attributes, file type (Regular File vs Directory), permissions, file size, timestamps, and block mapping pointers.
   - Core File Operations: `create`, `read`, `write`, `append`, `delete` (unlink), `stat`, `copy`, and `move`.
   - Free Space Management: Dedicated **Inode Bitmap** and **Data Block Bitmap** for tracking available storage.

2. **Directory Structure**:
   - **Hierarchical Tree Directory Structure**: Full path navigation with root directory (`/`) and arbitrarily deep nested subdirectories (`/users/alice/docs`).
   - Directory Entries (`dirent`): Mapping of filenames to Inode numbers.
   - Built-in support for relative paths, `.` (current directory), and `..` (parent directory).
   - Operations: `mkdir`, `rmdir`, `rm -r` (recursive removal), `cd`, `pwd`, `ls -l`, and `tree` (directory tree).

3. **File Allocation Methods**:
   - **Contiguous Allocation**: Sequential block runs, $O(1)$ direct access, external fragmentation, compaction/defragmentation.
   - **Linked Allocation (FAT)**: Block chaining via File Allocation Table, zero external fragmentation, $O(N)$ random seek overhead.
   - **Indexed Allocation (Unix Inode)**: Direct pointers (8) and Single Indirect pointers (128), $O(1)$ index lookup, scalable file growth without external fragmentation.
   - Interactive shell simulator & automated benchmark suite (`alloc-demo`, `alloc-compare`, `alloc-theory`).

---

## 🧱 Disk Architecture & Layout

The simulated virtual disk uses a fixed sector size of **512 bytes**. The default 1 MiB disk image contains 2,048 blocks.

```
+---------------+---------------+---------------+-----------------------+-----------------------------+
|  Superblock   | Inode Bitmap  |  Data Bitmap  |      Inode Table      |         Data Blocks         |
|   (Block 0)   |   (Block 1)   |   (Block 2)   |    (Blocks 3 - 18)    |      (Blocks 19 - 2047)     |
+---------------+---------------+---------------+-----------------------+-----------------------------+
```

### 1. Superblock (Block 0 - 512 bytes)
Contains disk geometry, magic number (`0x56465331`), total blocks, free block count, total inodes (128), free inode count, and layout boundary offsets.

### 2. Free Space Bitmaps (Blocks 1 & 2)
- **Inode Bitmap**: 1 bit per Inode (tracks free vs allocated Inodes).
- **Data Block Bitmap**: 1 bit per data block (tracks free vs allocated disk sectors).

### 3. Inode Table (Blocks 3 to 18)
- 128 Inodes $\times$ 64 bytes = 8192 bytes (16 blocks).
- Exactly 8 Inodes per 512-byte block.
- Each Inode contains:
  - `inode_id`: 32-bit unique identifier
  - `type`: `FS_TYPE_FILE` (1) or `FS_TYPE_DIR` (2)
  - `permissions`: 16-bit Unix mode (e.g. `0644`, `0755`)
  - `size`: file size in bytes
  - `blocks_count`: number of disk blocks allocated
  - `direct_blocks[8]`: eight direct pointers covering the first 4 KiB of file data
  - `indirect_block`: one pointer to a block that holds 128 data block pointers (64 KiB of file data)
  - `created_at` & `modified_at`: Unix timestamps

The 136 data block pointers allow up to **68 KiB per file**, subject to available space.

### 4. Data Blocks (Block 19 onwards)
- Stores file payloads and directory entry tables (`DirectoryEntry` = 32 bytes, 16 entries per block).

---

## Interactive shell commands

| Category | Command | Description |
|---|---|---|
| **Disk Management** | `mkfs <disk_path> [blocks]` | Format a new virtual disk image |
| | `mount <disk_path>` | Mount an existing virtual disk |
| | `unmount` | Safely flush buffers and unmount |
| | `df` | Display disk space, block usage, and inode stats |
| | `map` | Visual ASCII disk block allocation map |
| | `stats` | Display cumulative disk I/O operations |
| **Directory Hierarchy** | `mkdir <path>` | Create a new directory |
| | `rmdir <path>` | Remove an empty directory |
| | `cd <path>` | Change current working directory |
| | `pwd` | Print working directory path |
| | `ls [-l] [path]` | List files (`-l` for permissions, size, blocks, timestamps) |
| | `tree [path]` | Display recursive ASCII directory tree |
| **File Management** | `touch <path>` | Create a new empty file |
| | `write <path> "<text>"` | Write text string to file |
| | `append <path> "<text>"` | Append text string to file |
| | `cat <path>` | Read and display file contents |
| | `rm <path>` | Delete a file and free its blocks |
| | `rm -r <path>` | Recursively delete a directory tree |
| | `cp <src> <dest>` | Copy a file |
| | `mv <src> <dest>` | Move or rename a file |
| | `stat <path>` | View Inode details and block pointers |
| **Allocation Sim** | `alloc-demo` | Step-by-step visual walkthrough of 3 allocation methods |
| | `alloc-compare` | Side-by-side benchmark & metrics table |
| | `alloc-theory` | In-depth OS notes on allocation methods |
| **Host Interop** | `import <host> <vfs>` | Import a real file from host OS into VFS |
| | `export <vfs> <host>` | Export a file from VFS to host OS |
| **General** | `batch <script>` | Run commands from a text script file |
| | `help` | Show command reference |
| | `exit` | Exit the shell |

---

## File allocation methods comparison

The simulator uses simplified layouts to illustrate the trade-offs between allocation methods.

| Feature | Contiguous Allocation | Linked Allocation (FAT) | Indexed allocation |
|---|---|---|---|
| **Block Storage** | Sequential, adjacent blocks | Chained list via next pointers | Index block with pointer table |
| **Directory Entry** | `[Start Block, Length]` | `[Start Block, End Block]` | `[Inode / Index Block #]` |
| **Random Access** | $O(1)$ (Address = Start + $k$) | $O(k)$ to reach block $k$ | $O(1)$ (Index array lookup) |
| **Sequential access** | Adjacent blocks favor sequential reads | Follow the chain one block at a time | Read blocks in pointer order |
| **External Fragmentation** | **High** (Creates unusable holes) | **None (0%)** | **None (0%)** |
| **Internal Fragmentation** | In last block only | In last block only | In last block only |
| **Dynamic File Growth** | Difficult (Requires relocation/compaction) | Very Easy (Append any free block) | Easy (Direct & Indirect pointers) |
| **Pointer overhead** | Start block and length | One table entry per block | One index block per file in the simulator |

---

## Automated test suite

Run `build.bat test`. The test suite validates:
1. `test_disk_layer`: Low-level block read/write and boundary checks.
2. `test_format_and_mount`: Superblock integrity, bitmaps, and root Inode initialization.
3. `test_file_crud_operations`: Creation, multi-block writes, reading, appending, and deletion.
4. `test_block_recycling`: Verifies that deleting files reclaims 100% of blocks and Inodes.
5. `test_large_file_indirect_indexing`: Allocates files $> 4\text{ KB}$ (using single indirect blocks) and verifies data integrity.
6. `test_hierarchical_directory_tree`: Deeply nested directories (`/docs/os/lab`), path resolution (`.`, `..`), and recursive deletion.
