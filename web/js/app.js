/**
 * VFS Studio - Simple & Clean File Manager
 * Distraction-free file navigation, reading, editing, and terminal commands.
 */

const state = {
    currentPath: "/",
    activeFileForEdit: null,
    searchQuery: "",
    cachedEntries: []
};

document.addEventListener("DOMContentLoaded", () => {
    initEvents();
    initCommandBar();
    initDragAndDrop();
    initShortcuts();

    refreshAll();
});

function initEvents() {
    // Toolbar buttons
    document.getElementById("btn-refresh").addEventListener("click", refreshAll);

    document.getElementById("btn-new-file").addEventListener("click", () => {
        document.getElementById("input-new-filename").value = "";
        document.getElementById("input-new-filecontent").value = "";
        openModal("modal-new-file");
        setTimeout(() => document.getElementById("input-new-filename").focus(), 60);
    });

    document.getElementById("btn-new-folder").addEventListener("click", () => {
        document.getElementById("input-new-foldername").value = "";
        openModal("modal-new-folder");
        setTimeout(() => document.getElementById("input-new-foldername").focus(), 60);
    });

    document.getElementById("btn-format").addEventListener("click", () => {
        openModal("modal-format-confirm");
    });

    // Close buttons
    document.querySelectorAll(".close-modal").forEach(btn => {
        btn.addEventListener("click", closeAllModals);
    });

    // Up Directory
    document.getElementById("btn-up-dir").addEventListener("click", () => {
        if (state.currentPath === "/") return;
        const parts = state.currentPath.split("/").filter(Boolean);
        parts.pop();
        const parent = parts.length === 0 ? "/" : `/${parts.join("/")}`;
        loadDirectory(parent);
    });

    // Search filter
    document.getElementById("filter-file-input").addEventListener("input", (e) => {
        state.searchQuery = e.target.value.toLowerCase().trim();
        renderFilesTable();
    });

    // Confirm Create File
    document.getElementById("btn-confirm-new-file").addEventListener("click", async () => {
        const name = document.getElementById("input-new-filename").value.trim();
        const content = document.getElementById("input-new-filecontent").value;
        if (!name) return;

        const path = state.currentPath === "/" ? `/${name}` : `${state.currentPath}/${name}`;
        try {
            await fetch("/api/file", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ path, content, append: false })
            });
            showToast(`Created file '${name}'`, "success");
            closeAllModals();
            loadDirectory(state.currentPath);
            loadSystemInfo();
        } catch (err) {
            showToast("Failed to create file", "error");
        }
    });

    // Confirm Create Folder
    document.getElementById("btn-confirm-new-folder").addEventListener("click", async () => {
        const name = document.getElementById("input-new-foldername").value.trim();
        if (!name) return;

        const path = state.currentPath === "/" ? `/${name}` : `${state.currentPath}/${name}`;
        try {
            await fetch("/api/mkdir", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ path })
            });
            showToast(`Created folder '${name}'`, "success");
            closeAllModals();
            loadDirectory(state.currentPath);
            loadFoldersTree();
            loadSystemInfo();
        } catch (err) {
            showToast("Failed to create folder", "error");
        }
    });

    // Confirm Rename
    document.getElementById("btn-confirm-rename").addEventListener("click", async () => {
        const src = document.getElementById("input-rename-src").value.trim();
        const dest = document.getElementById("input-rename-dest").value.trim();
        if (!src || !dest) return;

        try {
            await fetch("/api/rename", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ src, dest })
            });
            showToast("Renamed successfully", "success");
            closeAllModals();
            loadDirectory(state.currentPath);
            loadFoldersTree();
        } catch (err) {
            showToast("Failed to rename", "error");
        }
    });

    // Confirm Format
    document.getElementById("btn-confirm-format").addEventListener("click", async () => {
        try {
            await fetch("/api/format", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ blocks: 2048 })
            });
            showToast("Disk formatted", "success");
            closeAllModals();
            state.currentPath = "/";
            refreshAll();
        } catch (err) {
            showToast("Format failed", "error");
        }
    });

    // Save File from Editor
    document.getElementById("btn-editor-save").addEventListener("click", async () => {
        if (!state.activeFileForEdit) return;
        const text = document.getElementById("editor-textarea").value;
        try {
            await fetch("/api/file", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ path: state.activeFileForEdit, content: text, append: false })
            });
            showToast(`Saved '${state.activeFileForEdit}'`, "success");
            closeAllModals();
            loadDirectory(state.currentPath);
            loadSystemInfo();
        } catch (err) {
            showToast("Failed to save", "error");
        }
    });

    // Editor textarea character count
    document.getElementById("editor-textarea").addEventListener("input", (e) => {
        const text = e.target.value;
        document.getElementById("editor-char-count").textContent = `${text.length} characters • ${text.split("\n").length} lines`;
    });
}

function initCommandBar() {
    const input = document.getElementById("terminal-input");
    const send = document.getElementById("btn-term-send");
    const toggle = document.getElementById("btn-toggle-cmd-output");
    const closeOut = document.getElementById("btn-close-cmd-output");
    const drawer = document.getElementById("cmd-output-drawer");
    const outText = document.getElementById("cmd-output-text");

    const runCmd = async () => {
        const cmd = input.value.trim();
        if (!cmd) return;
        input.value = "";

        drawer.style.display = "flex";
        outText.textContent = `Running: ${cmd}...`;

        try {
            const res = await fetch("/api/cmd", {
                method: "POST",
                headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ command: cmd })
            });
            const data = await res.json();
            outText.textContent = data.output || "(no output)";
            refreshAll();
        } catch (err) {
            outText.textContent = "Error executing command.";
        }
    };

    send.addEventListener("click", runCmd);
    input.addEventListener("keydown", (e) => {
        if (e.key === "Enter") runCmd();
    });

    toggle.addEventListener("click", () => {
        drawer.style.display = drawer.style.display === "none" ? "flex" : "none";
    });

    closeOut.addEventListener("click", () => {
        drawer.style.display = "none";
    });
}

function initDragAndDrop() {
    const dropPane = document.getElementById("drop-zone-pane");
    const overlay = document.getElementById("drag-drop-overlay");

    ["dragenter", "dragover"].forEach(evt => {
        dropPane.addEventListener(evt, (e) => {
            e.preventDefault();
            overlay.classList.add("active");
        });
    });

    ["dragleave", "drop"].forEach(evt => {
        dropPane.addEventListener(evt, (e) => {
            e.preventDefault();
            overlay.classList.remove("active");
        });
    });

    dropPane.addEventListener("drop", (e) => {
        const files = e.dataTransfer.files;
        if (files && files.length > 0) {
            const file = files[0];
            const reader = new FileReader();
            const target = state.currentPath === "/" ? `/${file.name}` : `${state.currentPath}/${file.name}`;
            reader.onload = async (evt) => {
                const content = evt.target.result;
                try {
                    await fetch("/api/upload", {
                        method: "POST",
                        headers: { "Content-Type": "application/json" },
                        body: JSON.stringify({ path: target, content: content })
                    });
                    showToast(`Imported '${file.name}'`, "success");
                    loadDirectory(state.currentPath);
                    loadSystemInfo();
                } catch (err) {
                    showToast("Failed to upload file", "error");
                }
            };
            reader.readAsText(file);
        }
    });
}

function initShortcuts() {
    window.addEventListener("keydown", (e) => {
        if (e.key === "F5" || (e.ctrlKey && e.key.toLowerCase() === "r")) {
            e.preventDefault();
            refreshAll();
        } else if (e.ctrlKey && !e.shiftKey && e.key.toLowerCase() === "n") {
            e.preventDefault();
            document.getElementById("btn-new-file").click();
        } else if (e.ctrlKey && e.shiftKey && e.key.toLowerCase() === "n") {
            e.preventDefault();
            document.getElementById("btn-new-folder").click();
        } else if (e.key === "Escape") {
            closeAllModals();
        }
    });
}

function openModal(id) {
    document.getElementById(id).classList.add("active");
}

function closeAllModals() {
    document.querySelectorAll(".modal-overlay").forEach(m => m.classList.remove("active"));
    state.activeFileForEdit = null;
}

// ==========================================================================
// Data Refresh & Loading
// ==========================================================================
function refreshAll() {
    loadDirectory(state.currentPath);
    loadFoldersTree();
    loadSystemInfo();
}

async function loadSystemInfo() {
    try {
        const res = await fetch("/api/info");
        const info = await res.json();
        const usedKb = (info.used_bytes / 1024).toFixed(1);
        const totalKb = (info.total_bytes / 1024).toFixed(0);
        document.getElementById("sb-storage").textContent = `Disk: ${usedKb} KB / ${totalKb} KB used (${info.used_percent}%)`;
    } catch (err) {
        // ignore
    }
}

async function loadFoldersTree() {
    const list = document.getElementById("folders-tree-list");
    try {
        const res = await fetch("/api/list?path=/");
        const data = await res.json();
        const dirs = (data.entries || []).filter(e => e.is_dir);

        let html = `
            <div class="folder-item ${state.currentPath === '/' ? 'active' : ''}" onclick="loadDirectory('/')">
                <svg class="icon sm" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/></svg>
                <span>/ (Root)</span>
            </div>
        `;

        dirs.forEach(d => {
            const isActive = state.currentPath === d.path;
            html += `
                <div class="folder-item ${isActive ? 'active' : ''}" onclick="loadDirectory('${d.path}')" style="padding-left: 20px;">
                    <svg class="icon sm" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/></svg>
                    <span>${d.name}</span>
                </div>
            `;
        });

        list.innerHTML = html;
    } catch (err) {
        list.innerHTML = `<div class="loading-text">Unable to read folders</div>`;
    }
}

async function loadDirectory(path) {
    state.currentPath = path;
    document.getElementById("sb-path").textContent = `Location: ${path}`;
    renderBreadcrumbs(path);

    const tbody = document.getElementById("file-table-body");
    tbody.innerHTML = `<tr><td colspan="5" style="text-align: center; color: var(--text-muted); padding: 20px;">Loading...</td></tr>`;

    try {
        const res = await fetch(`/api/list?path=${encodeURIComponent(path)}`);
        const data = await res.json();
        state.cachedEntries = data.entries || [];
        document.getElementById("sb-file-count").textContent = `${state.cachedEntries.length} items`;
        renderFilesTable();
    } catch (err) {
        tbody.innerHTML = `<tr><td colspan="5" style="text-align: center; color: #ef4444; padding: 20px;">Error reading folder.</td></tr>`;
    }
}

function renderFilesTable() {
    const tbody = document.getElementById("file-table-body");
    tbody.innerHTML = "";

    const entries = state.cachedEntries.filter(entry => {
        if (!state.searchQuery) return true;
        return entry.name.toLowerCase().includes(state.searchQuery);
    });

    if (entries.length === 0) {
        tbody.innerHTML = `<tr><td colspan="5" style="text-align: center; color: var(--text-muted); padding: 30px;">This folder is empty.</td></tr>`;
        return;
    }

    // Sort folders first, then files
    entries.sort((a, b) => (b.is_dir ? 1 : 0) - (a.is_dir ? 1 : 0));

    entries.forEach(entry => {
        const tr = document.createElement("tr");

        let iconSvg = entry.is_dir
            ? `<svg class="icon folder" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/></svg>`
            : `<svg class="icon file" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/></svg>`;

        const nameHtml = `
            <div class="file-row-name" onclick="handleItemClick('${entry.path}', ${entry.is_dir})">
                ${iconSvg}
                <span>${entry.name}</span>
            </div>
        `;

        const sizeStr = entry.is_dir ? "—" : `${entry.size} B`;
        const typeStr = entry.is_dir ? `<span class="type-pill dir">Folder</span>` : `<span class="type-pill file">File</span>`;

        let actions = `
            <div class="actions-wrap">
                <button class="btn-icon" onclick="openRenameModal('${entry.path}')" title="Rename">
                    <svg class="icon sm" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M17 3a2.828 2.828 0 1 1 4 4L7.5 20.5 2 22l1.5-5.5L17 3z"/></svg>
                </button>
                <button class="btn-icon" onclick="deleteItem('${entry.path}', ${entry.is_dir})" title="Delete" style="color: #f87171;">
                    <svg class="icon sm" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 6h18M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6"/></svg>
                </button>
            </div>
        `;

        tr.innerHTML = `
            <td>${nameHtml}</td>
            <td>${typeStr}</td>
            <td>${sizeStr}</td>
            <td style="color: var(--text-muted); font-size: 11.5px;">${entry.modified}</td>
            <td>${actions}</td>
        `;

        tbody.appendChild(tr);
    });
}

function renderBreadcrumbs(path) {
    const container = document.getElementById("breadcrumb-container");
    container.innerHTML = "";

    const rootCrumb = document.createElement("span");
    rootCrumb.className = `crumb ${path === "/" ? 'active' : ''}`;
    rootCrumb.textContent = "/ root";
    rootCrumb.onclick = () => loadDirectory("/");
    container.appendChild(rootCrumb);

    if (path === "/") return;

    const parts = path.split("/").filter(Boolean);
    let accum = "";
    parts.forEach((p, idx) => {
        accum += `/${p}`;
        const target = accum;
        const isLast = idx === parts.length - 1;

        const sep = document.createElement("span");
        sep.className = "crumb-sep";
        sep.textContent = "›";
        container.appendChild(sep);

        const crumb = document.createElement("span");
        crumb.className = `crumb ${isLast ? 'active' : ''}`;
        crumb.textContent = p;
        crumb.onclick = () => loadDirectory(target);
        container.appendChild(crumb);
    });
}

window.handleItemClick = function(path, isDir) {
    if (isDir) {
        loadDirectory(path);
    } else {
        openFileEditor(path);
    }
};

window.openFileEditor = async function(path) {
    state.activeFileForEdit = path;
    document.getElementById("editor-filename").textContent = path;

    try {
        const res = await fetch(`/api/file?path=${encodeURIComponent(path)}`);
        const data = await res.json();
        const content = data.content || "";
        const textarea = document.getElementById("editor-textarea");
        textarea.value = content;
        document.getElementById("editor-char-count").textContent = `${content.length} characters • ${content.split("\n").length} lines`;
        openModal("editor-modal");
        setTimeout(() => textarea.focus(), 60);
    } catch (err) {
        showToast("Error opening file", "error");
    }
};

window.openRenameModal = function(path) {
    document.getElementById("input-rename-src").value = path;
    document.getElementById("input-rename-dest").value = path;
    openModal("modal-rename");
    setTimeout(() => document.getElementById("input-rename-dest").focus(), 60);
};

window.deleteItem = async function(path, isDir) {
    const promptText = isDir ? `Delete folder '${path}' and all contents?` : `Delete file '${path}'?`;
    if (confirm(promptText)) {
        try {
            const url = isDir ? `/api/dir?path=${encodeURIComponent(path)}&recursive=true` : `/api/file?path=${encodeURIComponent(path)}`;
            await fetch(url, { method: "DELETE" });
            showToast(`Deleted ${path}`, "success");
            loadDirectory(state.currentPath);
            loadFoldersTree();
            loadSystemInfo();
        } catch (err) {
            showToast("Failed to delete", "error");
        }
    }
};

function showToast(message, type = "info") {
    const container = document.getElementById("toast-container");
    const toast = document.createElement("div");
    toast.className = `toast ${type}`;
    toast.textContent = message;
    container.appendChild(toast);

    setTimeout(() => {
        toast.style.opacity = "0";
        setTimeout(() => toast.remove(), 200);
    }, 2500);
}
