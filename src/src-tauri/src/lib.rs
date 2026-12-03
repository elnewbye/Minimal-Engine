use portable_pty::{native_pty_system, CommandBuilder, MasterPty, PtySize};
use serde::Serialize;
use serde_json::{json, Value};
use std::fs;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::thread;
use tauri::{AppHandle, Emitter, State};
use walkdir::WalkDir;

struct PtyState {
    writer: Mutex<Option<Box<dyn Write + Send>>>,
    master: Mutex<Option<Box<dyn MasterPty + Send>>>,
}

#[derive(Serialize)]
struct FileEntry {
    name: String,
    path: String,
    is_dir: bool,
}

fn project_root() -> PathBuf {
    fs::canonicalize("../").unwrap_or_else(|_| PathBuf::from("../"))
}

// --- PROJECT FILES ---

#[tauri::command]
async fn list_project_files() -> Value {
    let root = project_root();
    let mut files = Vec::new();

    for entry in WalkDir::new(&root)
        .max_depth(3)
        .into_iter()
        .filter_entry(|e| {
            let name = e.file_name().to_string_lossy();
            name != "target"
                && name != ".git"
                && name != "vendor"
                && name != "node_modules"
                && name != "src-tauri"
        })
        .flatten()
    {
        if entry.path() == root || entry.file_type().is_dir() {
            continue;
        }
        let rel = entry
            .path()
            .strip_prefix(&root)
            .unwrap_or(entry.path())
            .to_string_lossy()
            .into_owned();
        files.push(json!({ "name": rel }));
    }

    json!({ "ok": true, "files": files })
}

#[tauri::command]
async fn read_project_file(name: String) -> Value {
    let target = if Path::new(&name).is_absolute() {
        PathBuf::from(&name)
    } else {
        project_root().join(&name)
    };
    match fs::read_to_string(&target) {
        Ok(text) => json!({ "ok": true, "text": text }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn save_project_file(name: String, text: String) -> Value {
    let target = if Path::new(&name).is_absolute() {
        PathBuf::from(&name)
    } else {
        project_root().join(&name)
    };
    match fs::write(&target, text) {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn create_project_file(name: String) -> Value {
    let target = project_root().join(&name);
    if let Some(parent) = target.parent() {
        let _ = fs::create_dir_all(parent);
    }
    match fs::write(&target, "") {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn delete_project_file(name: String) -> Value {
    let target = project_root().join(&name);
    let res = if target.is_dir() {
        fs::remove_dir_all(&target)
    } else {
        fs::remove_file(&target)
    };
    match res {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

// --- SYSTEM EXPLORER (FS) ---

#[tauri::command]
async fn fs_home_dir() -> Value {
    match std::env::var("HOME") {
        Ok(path) => json!({ "ok": true, "path": path }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_list_dir(path: String) -> Value {
    let raw = if path.is_empty() {
        project_root()
    } else {
        PathBuf::from(&path)
    };
    let target = fs::canonicalize(&raw).unwrap_or(raw);
    let parent = target.parent().map(|p| p.to_string_lossy().into_owned());

    let read_dir = match fs::read_dir(&target) {
        Ok(rd) => rd,
        Err(e) => return json!({ "ok": false, "error": e.to_string() }),
    };

    let mut entries = Vec::new();
    for entry in read_dir.flatten() {
        let p = entry.path();
        entries.push(FileEntry {
            name: entry.file_name().to_string_lossy().into_owned(),
            path: p.to_string_lossy().into_owned(),
            is_dir: p.is_dir(),
        });
    }
    entries.sort_by(|a, b| b.is_dir.cmp(&a.is_dir).then_with(|| a.name.cmp(&b.name)));

    json!({
        "ok": true,
        "path": target.to_string_lossy(),
        "parent": parent,
        "entries": entries
    })
}

#[tauri::command]
async fn fs_read_file(path: String) -> Value {
    match fs::read_to_string(&path) {
        Ok(text) => json!({ "ok": true, "text": text }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_write_file(path: String, text: String) -> Value {
    match fs::write(&path, text) {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_create_file(dir: String, name: String) -> Value {
    match fs::write(PathBuf::from(&dir).join(&name), "") {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_create_folder(dir: String, name: String) -> Value {
    match fs::create_dir_all(PathBuf::from(&dir).join(&name)) {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_delete_path(path: String) -> Value {
    let target = PathBuf::from(&path);
    let res = if target.is_dir() {
        fs::remove_dir_all(&target)
    } else {
        fs::remove_file(&target)
    };
    match res {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

// --- TERMINAL PTY ---

#[tauri::command]
async fn terminal_start(app: AppHandle, state: State<'_, PtyState>) -> Result<Value, String> {
    if state.writer.lock().unwrap().is_some() {
        return Ok(json!({ "ok": true }));
    }

    let pty_system = native_pty_system();
    let pair = match pty_system.openpty(PtySize {
        rows: 24,
        cols: 80,
        pixel_width: 0,
        pixel_height: 0,
    }) {
        Ok(p) => p,
        Err(e) => return Ok(json!({ "ok": false, "error": e.to_string() })),
    };

    let shell = std::env::var("SHELL").unwrap_or_else(|_| "/bin/bash".to_string());
    let mut cmd = CommandBuilder::new(shell);
    cmd.cwd(project_root());

    if let Err(e) = pair.slave.spawn_command(cmd) {
        return Ok(json!({ "ok": false, "error": e.to_string() }));
    }
    let mut reader = match pair.master.try_clone_reader() {
        Ok(r) => r,
        Err(e) => return Ok(json!({ "ok": false, "error": e.to_string() })),
    };
    let writer = match pair.master.take_writer() {
        Ok(w) => w,
        Err(e) => return Ok(json!({ "ok": false, "error": e.to_string() })),
    };

    *state.writer.lock().unwrap() = Some(writer);
    *state.master.lock().unwrap() = Some(pair.master);

    thread::spawn(move || {
        let mut buf = [0u8; 4096];
        loop {
            match reader.read(&mut buf) {
                Ok(0) | Err(_) => break,
                Ok(n) => {
                    let output = String::from_utf8_lossy(&buf[..n]).to_string();
                    let _ = app.emit("terminal-output", output);
                }
            }
        }
    });

    Ok(json!({ "ok": true }))
}

#[tauri::command]
async fn terminal_write(state: State<'_, PtyState>, data: String) -> Result<Value, String> {
    if let Some(writer) = state.writer.lock().unwrap().as_mut() {
        if let Err(e) = writer.write_all(data.as_bytes()).and_then(|_| writer.flush()) {
            return Ok(json!({ "ok": false, "error": e.to_string() }));
        }
    }
    Ok(json!({ "ok": true }))
}

#[tauri::command]
async fn terminal_resize(state: State<'_, PtyState>, rows: u16, cols: u16) -> Result<Value, String> {
    if let Some(master) = state.master.lock().unwrap().as_ref() {
        if let Err(e) = master.resize(PtySize {
            rows,
            cols,
            pixel_width: 0,
            pixel_height: 0,
        }) {
            return Ok(json!({ "ok": false, "error": e.to_string() }));
        }
    }
    Ok(json!({ "ok": true }))
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .manage(PtyState {
            writer: Mutex::new(None),
            master: Mutex::new(None),
        })
        .invoke_handler(tauri::generate_handler![
            list_project_files,
            read_project_file,
            save_project_file,
            create_project_file,
            delete_project_file,
            fs_home_dir,
            fs_list_dir,
            fs_read_file,
            fs_write_file,
            fs_create_file,
            fs_create_folder,
            fs_delete_path,
            terminal_start,
            terminal_write,
            terminal_resize
        ])
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}
