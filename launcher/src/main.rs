#![windows_subsystem = "windows"]

use std::{
    env,
    ffi::{OsStr, OsString},
    fs::{self, File},
    io::{self, Cursor},
    process::ExitCode,
    path::{Path, PathBuf},
    process::{Command, ExitStatus, Stdio},
    time::{SystemTime, UNIX_EPOCH},
};
use zip::ZipArchive;
use std::os::windows::process::CommandExt;

const PAYLOAD: &[u8] = include_bytes!("../payload.zip");
const CREATE_NO_WINDOW: u32 = 0x0800_0000;

#[link(name = "user32")]
extern "system" {
    fn MessageBoxW(hwnd: isize, text: *const u16, caption: *const u16, flags: u32) -> i32;
}

fn show_error(message: &str) {
    if env::var_os("XOURNALAI_PORTABLE_NO_DIALOG").is_some() {
        return;
    }
    let text: Vec<u16> = message.encode_utf16().chain(std::iter::once(0)).collect();
    let title: Vec<u16> = "XournalAI".encode_utf16().chain(std::iter::once(0)).collect();
    unsafe {
        MessageBoxW(0, text.as_ptr(), title.as_ptr(), 0x10);
    }
}

fn unique_temp_root() -> io::Result<PathBuf> {
    let base = env::temp_dir();
    for attempt in 0..100u32 {
        let nonce = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap_or_default()
            .as_nanos();
        let path = base.join(format!(
            "XournalAI-{}-{}-{}",
            std::process::id(),
            nonce,
            attempt
        ));
        match fs::create_dir(&path) {
            Ok(()) => return Ok(path),
            Err(e) if e.kind() == io::ErrorKind::AlreadyExists => continue,
            Err(e) => return Err(e),
        }
    }
    Err(io::Error::new(
        io::ErrorKind::AlreadyExists,
        "Could not allocate a private temporary runtime directory",
    ))
}

fn extract_payload(root: &Path) -> Result<(), String> {
    let mut archive = ZipArchive::new(Cursor::new(PAYLOAD))
        .map_err(|e| format!("The embedded application archive is invalid: {e}"))?;

    for index in 0..archive.len() {
        let mut entry = archive
            .by_index(index)
            .map_err(|e| format!("Could not read application archive entry: {e}"))?;
        let relative = entry
            .enclosed_name()
            .ok_or_else(|| "The application archive contains an unsafe path".to_string())?
            .to_owned();
        let destination = root.join(relative);

        if entry.is_dir() {
            fs::create_dir_all(&destination)
                .map_err(|e| format!("Could not create runtime directory: {e}"))?;
        } else {
            if let Some(parent) = destination.parent() {
                fs::create_dir_all(parent)
                    .map_err(|e| format!("Could not create runtime directory: {e}"))?;
            }
            let mut output = File::create(&destination)
                .map_err(|e| format!("Could not create an application file: {e}"))?;
            io::copy(&mut entry, &mut output)
                .map_err(|e| format!("Could not extract an application file: {e}"))?;
        }
    }
    Ok(())
}

fn prepend_path(existing: Option<OsString>, bin: &Path) -> OsString {
    let mut paths = vec![bin.to_path_buf()];
    if let Some(value) = existing {
        paths.extend(env::split_paths(&value));
    }
    env::join_paths(paths).unwrap_or_else(|_| bin.as_os_str().to_owned())
}

fn configure_runtime(root: &Path) -> Result<(), String> {
    let bin = root.join("bin");
    let pixbuf_dir = root.join("lib/gdk-pixbuf-2.0/2.10.0/loaders");
    let pixbuf_cache = root.join("lib/gdk-pixbuf-2.0/2.10.0/loaders.cache");
    let query_tool = bin.join("gdk-pixbuf-query-loaders.exe");

    if !query_tool.is_file() {
        return Err("The bundled GdkPixbuf loader-query tool is missing.".to_string());
    }

    let mut loaders: Vec<PathBuf> = fs::read_dir(&pixbuf_dir)
        .map_err(|e| format!("Could not read bundled image codecs: {e}"))?
        .filter_map(Result::ok)
        .map(|entry| entry.path())
        .filter(|path| path.extension().and_then(OsStr::to_str).is_some_and(|ext| ext.eq_ignore_ascii_case("dll")))
        .collect();
    loaders.sort();

    let output = Command::new(&query_tool)
        .args(&loaders)
        .current_dir(root)
        .env("PATH", prepend_path(env::var_os("PATH"), &bin))
        .creation_flags(CREATE_NO_WINDOW)
        .output()
        .map_err(|e| format!("Could not prepare the image codec cache: {e}"))?;

    if !output.status.success() || output.stdout.is_empty() {
        return Err(format!(
            "GdkPixbuf could not prepare its image codec cache (exit {}).",
            output.status
        ));
    }
    fs::write(&pixbuf_cache, output.stdout)
        .map_err(|e| format!("Could not write the image codec cache: {e}"))?;

    env::set_var("PATH", prepend_path(env::var_os("PATH"), &bin));
    env::set_var("GTK_DATA_PREFIX", root);
    env::set_var("GTK_EXE_PREFIX", root);
    env::set_var("GTK_PATH", root.join("lib/gtk-3.0"));
    env::set_var("GSETTINGS_SCHEMA_DIR", root.join("share/glib-2.0/schemas"));
    env::set_var("GDK_PIXBUF_MODULEDIR", &pixbuf_dir);
    env::set_var("GDK_PIXBUF_MODULE_FILE", &pixbuf_cache);
    env::set_var("GI_TYPELIB_PATH", root.join("lib/girepository-1.0"));
    env::set_var("GIO_EXTRA_MODULES", root.join("lib/gio/modules"));
    env::set_var(
        "LUA_PATH",
        format!(
            "{};{};;",
            root.join("share/lua/5.5/?.lua").display(),
            root.join("share/lua/5.5/?/init.lua").display()
        ),
    );
    env::set_var(
        "LUA_CPATH",
        format!(
            "{};{};;",
            root.join("lib/lua/5.5/?.dll").display(),
            root.join("lib/lua/5.5/?/?.dll").display()
        ),
    );

    let mut data_dirs = vec![root.join("share")];
    if let Some(existing) = env::var_os("XDG_DATA_DIRS") {
        data_dirs.extend(env::split_paths(&existing));
    }
    if let Ok(joined) = env::join_paths(data_dirs) {
        env::set_var("XDG_DATA_DIRS", joined);
    }
    Ok(())
}

fn run_application(root: &Path, args: Vec<OsString>) -> io::Result<ExitStatus> {
    let executable = root.join("bin/xournalpp.exe");
    if !executable.is_file() {
        return Err(io::Error::new(
            io::ErrorKind::NotFound,
            "The embedded XournalAI executable is missing",
        ));
    }

    let mut command = Command::new(executable);
    command
        .args(args)
        .current_dir(root)
        .stdin(Stdio::inherit())
        .stdout(Stdio::inherit())
        .stderr(Stdio::inherit())
        .creation_flags(CREATE_NO_WINDOW);
    command.status()
}

fn main() -> ExitCode {
    let root = match unique_temp_root() {
        Ok(path) => path,
        Err(e) => {
            show_error(&format!("Could not prepare the private runtime folder:\n{e}"));
            return ExitCode::FAILURE;
        }
    };

    let result = (|| -> Result<ExitStatus, String> {
        extract_payload(&root)?;
        configure_runtime(&root)?;
        run_application(&root, env::args_os().skip(1).collect())
            .map_err(|e| format!("XournalAI could not start:\n{e}"))
    })();

    let cleanup = fs::remove_dir_all(&root);
    let exit_code = match result {
        Ok(status) if status.success() => ExitCode::SUCCESS,
        Ok(status) => {
            show_error(&format!("XournalAI closed with exit code: {status}"));
            ExitCode::from(status.code().unwrap_or(1).clamp(1, 255) as u8)
        }
        Err(error) => {
            show_error(&error);
            ExitCode::FAILURE
        }
    };
    if let Err(error) = cleanup {
        // Do not hide the primary application result; a later OS temp cleanup may
        // remove files still held by antivirus or Windows indexing services.
        let _ = error;
    }
    exit_code
}
