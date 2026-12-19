use portable_pty::{CommandBuilder, MasterPty, PtySize, native_pty_system};
use serde::Serialize;
use serde_json::{Value, json};
use std::fs;
use std::io::{Read, Write};
use std::path::{Component, Path, PathBuf};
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

fn resolve_fs_path(path: &str) -> PathBuf {
    let p = Path::new(path);
    if p.is_absolute() {
        p.to_path_buf()
    } else {
        project_root().join(p)
    }
}

// Un nombre "simple": un solo segmento, sin rutas ni "..".
fn is_plain_name(name: &str) -> bool {
    !name.trim().is_empty()
        && name != "."
        && name != ".."
        && !name.contains('/')
        && !name.contains('\\')
        && !name.contains('\0')
}

// Ruta relativa al proyecto: permite subcarpetas, pero no escapar con ".." ni rutas absolutas.
fn is_safe_relative(name: &str) -> bool {
    !name.trim().is_empty()
        && !Path::new(name).components().any(|c| {
            matches!(
                c,
                Component::ParentDir | Component::RootDir | Component::Prefix(_)
            )
        })
}

// Crea el archivo vacío SOLO si no existe (fs::write lo truncaría si ya existía).
fn create_empty_new(target: &Path) -> Value {
    match fs::OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(target)
    {
        Ok(_) => json!({ "ok": true, "path": target.to_string_lossy() }),
        Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => {
            json!({ "ok": false, "error": "El archivo ya existe." })
        }
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

fn encode_base64(bytes: &[u8]) -> String {
    const TABLE: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = String::with_capacity(((bytes.len() + 2) / 3) * 4);
    let mut i = 0;

    while i + 2 < bytes.len() {
        let n = ((bytes[i] as u32) << 16) | ((bytes[i + 1] as u32) << 8) | (bytes[i + 2] as u32);
        out.push(TABLE[((n >> 18) & 0x3f) as usize] as char);
        out.push(TABLE[((n >> 12) & 0x3f) as usize] as char);
        out.push(TABLE[((n >> 6) & 0x3f) as usize] as char);
        out.push(TABLE[(n & 0x3f) as usize] as char);
        i += 3;
    }

    let rem = bytes.len() - i;
    if rem == 1 {
        let n = (bytes[i] as u32) << 16;
        out.push(TABLE[((n >> 18) & 0x3f) as usize] as char);
        out.push(TABLE[((n >> 12) & 0x3f) as usize] as char);
        out.push('=');
        out.push('=');
    } else if rem == 2 {
        let n = ((bytes[i] as u32) << 16) | ((bytes[i + 1] as u32) << 8);
        out.push(TABLE[((n >> 18) & 0x3f) as usize] as char);
        out.push(TABLE[((n >> 12) & 0x3f) as usize] as char);
        out.push(TABLE[((n >> 6) & 0x3f) as usize] as char);
        out.push('=');
    }

    out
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
    if !is_safe_relative(&name) {
        return json!({ "ok": false, "error": "Nombre no válido." });
    }
    let target = project_root().join(&name);
    if let Some(parent) = target.parent() {
        let _ = fs::create_dir_all(parent);
    }
    create_empty_new(&target)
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
async fn fs_src_dir() -> Value {
    let root = project_root();
    let target = if root.file_name().and_then(|n| n.to_str()) == Some("src") {
        root
    } else if root.join("src").is_dir() {
        root.join("src")
    } else {
        root
    };
    let canonical = fs::canonicalize(&target).unwrap_or(target);
    json!({ "ok": true, "path": canonical.to_string_lossy() })
}

#[tauri::command]
async fn list_asset_files(subdir: String, exts: Vec<String>) -> Value {
    let root = project_root();
    let trimmed = subdir.trim_start_matches("./").trim_end_matches('/');
    let mut dir = root.join(trimmed);

    if !dir.is_dir() {
        if let Some(stripped) = trimmed.strip_prefix("src/") {
            let alt = root.join(stripped);
            if alt.is_dir() {
                dir = alt;
            }
        }
    }

    let rd = match fs::read_dir(&dir) {
        Ok(d) => d,
        Err(e) => return json!({ "ok": false, "error": e.to_string(), "files": [] }),
    };

    let exts_lower: Vec<String> = exts.into_iter().map(|s| s.to_lowercase()).collect();
    let mut files = Vec::new();

    for entry in rd.flatten() {
        let p = entry.path();
        if !p.is_file() {
            continue;
        }
        let ok_ext = p
            .extension()
            .and_then(|s| s.to_str())
            .map(|e| exts_lower.iter().any(|a| a == &e.to_lowercase()))
            .unwrap_or(false);
        if !ok_ext {
            continue;
        }

        let name = entry.file_name().to_string_lossy().into_owned();
        let rel = format!(
            "{}/{}",
            dir.file_name().and_then(|s| s.to_str()).unwrap_or(trimmed),
            name
        );
        files.push(json!({ "name": name, "path": rel }));
    }

    files.sort_by(|a, b| a["name"].as_str().cmp(&b["name"].as_str()));
    json!({ "ok": true, "files": files })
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
    let target = resolve_fs_path(&path);
    match fs::read_to_string(&target) {
        Ok(text) => json!({ "ok": true, "text": text }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_read_base64(path: String) -> Value {
    let target = resolve_fs_path(&path);
    match fs::read(&target) {
        Ok(bytes) => json!({ "ok": true, "base64": encode_base64(&bytes) }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_write_file(path: String, text: String) -> Value {
    let target = resolve_fs_path(&path);
    if let Some(parent) = target.parent() {
        let _ = fs::create_dir_all(parent);
    }
    match fs::write(&target, text) {
        Ok(_) => json!({ "ok": true }),
        Err(e) => json!({ "ok": false, "error": e.to_string() }),
    }
}

#[tauri::command]
async fn fs_create_file(dir: String, name: String) -> Value {
    if !is_plain_name(&name) {
        return json!({ "ok": false, "error": "Nombre no válido (sin rutas)." });
    }
    create_empty_new(&PathBuf::from(&dir).join(&name))
}

#[tauri::command]
async fn fs_create_folder(dir: String, name: String) -> Value {
    if !is_plain_name(&name) {
        return json!({ "ok": false, "error": "Nombre no válido (sin rutas)." });
    }
    let target = PathBuf::from(&dir).join(&name);
    match fs::create_dir(&target) {
        Ok(_) => json!({ "ok": true, "path": target.to_string_lossy() }),
        Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => {
            json!({ "ok": false, "error": "La carpeta ya existe." })
        }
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
        if let Err(e) = writer
            .write_all(data.as_bytes())
            .and_then(|_| writer.flush())
        {
            return Ok(json!({ "ok": false, "error": e.to_string() }));
        }
    }
    Ok(json!({ "ok": true }))
}

#[tauri::command]
async fn terminal_resize(
    state: State<'_, PtyState>,
    rows: u16,
    cols: u16,
) -> Result<Value, String> {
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
            fs_src_dir,
            list_asset_files,
            fs_list_dir,
            fs_read_file,
            fs_read_base64,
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
