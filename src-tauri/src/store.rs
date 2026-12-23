//! Documento en disco. Las claves de transmisión van aparte: en el Administrador de credenciales de Windows o en el llavero de Linux.
use serde_json::{json, Value};
use std::path::{Path, PathBuf};
use std::sync::OnceLock;

static DIR: OnceLock<PathBuf> = OnceLock::new();
pub fn abrir(dir: PathBuf) {
    let _ = std::fs::create_dir_all(&dir);
    let _ = DIR.set(dir);
}
pub fn dir() -> &'static Path {
    DIR.get().map(PathBuf::as_path).unwrap_or(Path::new("."))
}
fn leer(p: PathBuf) -> Value {
    std::fs::read_to_string(p).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or(Value::Null)
}
/// El documento y, la primera vez, la configuración de la versión anterior para traer sus cosas.
pub fn cargar() -> Value {
    let mut doc = leer(dir().join("estudio.json"));
    if !doc.is_object() {
        // Un corte de luz pudo dañar el archivo: usa la copia más nueva que se pueda leer.
        doc = copias().into_iter().rev().map(leer).find(Value::is_object).unwrap_or(Value::Null);
    }
    json!({ "estudio": doc, "anterior": Some(leer(dir().join("config.json"))).filter(Value::is_object).unwrap_or_else(|| leer(dir().join("anterior/config.json"))), "guardados": guardados() })
}
/// Los perfiles y colecciones que no están en uso. El que está en uso vive en `estudio.json`.
pub fn guardados() -> Value {
    leer(dir().join("guardados.json"))
}
pub fn guardar_guardados(v: &Value) -> Result<(), String> {
    let f = dir().join("guardados.json");
    let tmp = f.with_extension("tmp");
    std::fs::write(&tmp, serde_json::to_string(v).unwrap()).and_then(|_| std::fs::rename(tmp, f)).map_err(|e| format!("No pude guardar tus perfiles: {e}"))
}
fn copias() -> Vec<PathBuf> {
    let mut v: Vec<_> = std::fs::read_dir(dir().join("copias")).into_iter().flatten().flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x == "json")).collect();
    v.sort();
    v
}
pub fn guardar(doc: &Value) -> Result<(), String> {
    let f = dir().join("estudio.json");
    let tmp = f.with_extension("tmp");
    let err = |e: std::io::Error| format!("No pude guardar tu configuración: {e}");
    // Una copia por día, y se conservan las últimas siete.
    let day = dir().join("copias").join(format!("{}.json", chrono::Local::now().format("%Y-%m-%d")));
    if f.exists() && !day.exists() {
        let _ = std::fs::create_dir_all(day.parent().unwrap());
        let _ = std::fs::copy(&f, &day);
        let all = copias();
        all.iter().take(all.len().saturating_sub(7)).for_each(|p| drop(std::fs::remove_file(p)));
    }
    std::fs::write(&tmp, serde_json::to_string_pretty(doc).unwrap()).map_err(err)?;
    std::fs::rename(tmp, f).map_err(err)?;
    // La configuración de la versión 0.2 ya se trajo a estudio.json. Se aparta para que no parezcan dos en uso.
    let old = dir().join("config.json");
    if old.exists() {
        let _ = std::fs::create_dir_all(dir().join("anterior"));
        let _ = std::fs::rename(old, dir().join("anterior/config.json"));
    }
    Ok(())
}

#[cfg(windows)]
pub fn set_key(id: &str, key: &str) -> Result<(), String> {
    let e = keyring::Entry::new("noras-broadcaster", id).map_err(|e| e.to_string())?;
    if key.trim().is_empty() {
        let _ = e.delete_credential();
        return Ok(());
    }
    e.set_password(key.trim()).map_err(|e| e.to_string())
}
#[cfg(windows)]
pub fn get_key(id: &str) -> String {
    keyring::Entry::new("noras-broadcaster", id).and_then(|e| e.get_password()).unwrap_or_default()
}

#[cfg(windows)]
pub fn has_key(id: &str) -> bool {
    !get_key(id).is_empty()
}

// En Linux van en el llavero del sistema (GNOME, KDE…). Si no hay uno abierto, en un archivo que solo tu usuario puede leer.
// El archivo también anota, con un texto vacío, qué claves están en el llavero: así se sabe cuáles hay sin tener que abrirlo.
#[cfg(not(windows))]
static ARCHIVO: std::sync::Mutex<()> = std::sync::Mutex::new(());
#[cfg(not(windows))]
fn keys_file() -> PathBuf {
    let base = std::env::var_os("XDG_CONFIG_HOME").map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".config"));
    base.join("app.norasbroadcaster/claves.json")
}
#[cfg(not(windows))]
fn read_keys() -> std::collections::BTreeMap<String, String> {
    std::fs::read_to_string(keys_file()).ok().and_then(|s| serde_json::from_str(&s).ok()).unwrap_or_default()
}
#[cfg(not(windows))]
fn write_key(id: &str, v: Option<&str>) -> Result<(), String> {
    use std::{io::Write, os::unix::fs::OpenOptionsExt};
    let _l = ARCHIVO.lock().unwrap();
    let mut k = read_keys();
    match v {
        Some(v) => k.insert(id.into(), v.into()),
        None => k.remove(id),
    };
    let f = keys_file();
    let tmp = f.with_extension("tmp");
    std::fs::create_dir_all(f.parent().unwrap()).map_err(|e| e.to_string())?;
    let _ = std::fs::remove_file(&tmp);
    std::fs::OpenOptions::new().write(true).create_new(true).mode(0o600).open(&tmp)
        .and_then(|mut x| x.write_all(serde_json::to_string(&k).unwrap().as_bytes()))
        .and_then(|_| std::fs::rename(&tmp, f)).map_err(|e| e.to_string())
}
#[cfg(not(windows))]
pub fn set_key(id: &str, key: &str) -> Result<(), String> {
    let key = key.trim();
    let antes = read_keys().get(id).is_some_and(String::is_empty);
    if key.is_empty() {
        if antes {
            let _ = llavero::borrar(id);
        }
        return write_key(id, None);
    }
    // La del control remoto se lee al abrir la app: no debe esperar a que se abra el llavero.
    let en_llavero = id != "control-remoto" && llavero::guardar(id, key).is_ok();
    if antes && !en_llavero {
        let _ = llavero::borrar(id);
    }
    write_key(id, Some(if en_llavero { "" } else { key }))
}
#[cfg(not(windows))]
pub fn get_key(id: &str) -> String {
    match read_keys().remove(id) {
        Some(k) if k.is_empty() => llavero::leer(id).unwrap_or_default(),
        k => k.unwrap_or_default(),
    }
}
/// Si hay una clave guardada, sin abrir el llavero.
#[cfg(not(windows))]
pub fn has_key(id: &str) -> bool {
    read_keys().contains_key(id)
}
/// Dónde quedó: «llavero» o «archivo».
pub fn donde(id: &str) -> &'static str {
    #[cfg(not(windows))]
    if read_keys().get(id).is_some_and(|k| !k.is_empty()) {
        return "archivo";
    }
    let _ = id;
    "llavero"
}

/// El llavero del sistema, por el servicio de secretos de freedesktop.
#[cfg(not(windows))]
mod llavero {
    use secret_service::{blocking::SecretService, EncryptionType, Error};
    use std::collections::HashMap;

    fn datos(id: &str) -> HashMap<&str, &str> {
        HashMap::from([("application", "noras-broadcaster"), ("destino", id)])
    }
    /// Guarda y vuelve a leer: solo cuenta si de verdad quedó. Con el llavero cerrado no molesta con preguntas.
    pub fn guardar(id: &str, key: &str) -> Result<(), Error> {
        let s = SecretService::connect(EncryptionType::Dh)?;
        let c = s.get_default_collection()?;
        if c.is_locked()? {
            return Err(Error::Locked);
        }
        let i = c.create_item("Nora's Broadcaster: clave de transmisión", datos(id), key.as_bytes(), true, "text/plain")?;
        if i.get_secret()? == key.as_bytes() { Ok(()) } else { Err(Error::NoResult) }
    }
    /// Si está cerrado, el sistema le pide a la persona que lo abra.
    pub fn leer(id: &str) -> Result<String, Error> {
        let s = SecretService::connect(EncryptionType::Dh)?;
        let r = s.search_items(datos(id))?;
        let i = match (r.unlocked.first(), r.locked.first()) {
            (Some(i), _) => i,
            (None, Some(i)) => {
                i.unlock()?;
                i
            }
            _ => return Err(Error::NoResult),
        };
        String::from_utf8(i.get_secret()?).map_err(|_| Error::NoResult)
    }
    pub fn borrar(id: &str) -> Result<(), Error> {
        let s = SecretService::connect(EncryptionType::Dh)?;
        for i in s.search_items(datos(id))?.unlocked {
            i.delete()?;
        }
        Ok(())
    }
}

#[cfg(all(test, not(windows)))]
mod tests {
    use super::*;
    /// Con un llavero abierto la clave no queda en el archivo; sin llavero, sí, y se lee igual.
    #[test]
    fn claves_en_linux() {
        let dir = std::env::temp_dir().join(format!("nora-claves-{}", std::process::id()));
        std::env::set_var("XDG_CONFIG_HOME", &dir);
        let llavero = std::env::var_os("NORA_LLAVERO").is_some();
        set_key("prueba", " secreta-1 ").unwrap();
        let archivo = || std::fs::read_to_string(keys_file()).unwrap();
        assert_eq!((has_key("prueba"), get_key("prueba").as_str()), (true, "secreta-1"));
        assert_eq!((donde("prueba"), archivo().contains("secreta-1")), if llavero { ("llavero", false) } else { ("archivo", true) });
        set_key("prueba", "secreta-2").unwrap();
        assert_eq!(get_key("prueba"), "secreta-2");
        // Una clave guardada por la 0.3.1 se sigue leyendo.
        write_key("vieja", Some("de-antes")).unwrap();
        assert_eq!(get_key("vieja"), "de-antes");
        set_key("control-remoto", "remota").unwrap();
        assert!(archivo().contains("remota"));
        set_key("prueba", "").unwrap();
        assert_eq!((has_key("prueba"), get_key("prueba").as_str()), (false, ""));
        use std::os::unix::fs::PermissionsExt;
        assert_eq!(std::fs::metadata(keys_file()).unwrap().permissions().mode() & 0o777, 0o600);
        let _ = std::fs::remove_dir_all(dir);
    }
}
