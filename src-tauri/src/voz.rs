//! Voces propias del bot. La compacta (eSpeak NG) viene incluida y habla más de 100 idiomas. Las naturales (Piper) se descargan
//! una por una. Las dos son programas aparte que se abren para cada mensaje y se cierran: callado, el bot no gasta memoria.
use crate::{natural, store};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicBool, AtomicI32, AtomicU64, Ordering::Relaxed};
use std::time::Duration;
use tauri::{AppHandle, Emitter, Manager};

/// Revisión fija de las voces: con ella y la huella de cada archivo siempre se baja lo mismo que se probó.
const VOCES: &str = "https://huggingface.co/rhasspy/piper-voices/resolve/97f2183611472245675bc257b5849a85ad0e853e/";
#[cfg(windows)]
const MOTOR: (&str, &str) = ("https://github.com/rhasspy/piper/releases/download/2023.11.14-2/piper_windows_amd64.zip", "f3c58906402b24f3a96d92145f58acba6d86c9b5db896d207f78dc80811efcea");
#[cfg(not(windows))]
const MOTOR: (&str, &str) = ("https://github.com/rhasspy/piper/releases/download/2023.11.14-2/piper_linux_x86_64.tar.gz", "a50cb45f355b7af1f6d758c1b360717877ba0a398cc8cbe6d2a7a3a26e225992");
const PIPER: &str = if cfg!(windows) { "piper.exe" } else { "piper" };
const ESPEAK: &str = if cfg!(windows) { "espeak-ng.exe" } else { "espeak-ng" };
static BAJANDO: AtomicBool = AtomicBool::new(false);

fn catalogo() -> Vec<Value> {
    serde_json::from_str(include_str!("voces.json")).unwrap_or_default()
}
/// En Windows, fuera de la carpeta que las empresas copian entre equipos: una voz pesa decenas de MB.
fn casa() -> PathBuf {
    if let Some(d) = std::env::var_os("LOCALAPPDATA").filter(|_| cfg!(windows)) {
        return PathBuf::from(d).join("app.norasbroadcaster/voces");
    }
    store::dir().join("voces")
}
fn compacta(app: &AppHandle) -> PathBuf {
    std::env::var_os("NORA_VOZ").map(PathBuf::from).unwrap_or_else(|| app.path().resource_dir().unwrap_or_default().join("voz"))
}
fn puesta(id: &str) -> bool {
    casa().join("motor").join(PIPER).is_file() && casa().join(format!("{id}.onnx")).is_file() && casa().join(format!("{id}.onnx.json")).is_file()
}
fn nuevas() -> PathBuf {
    casa().join("nuevas")
}
fn huella(b: &[u8]) -> String {
    Sha256::digest(b).iter().map(|x| format!("{x:02x}")).collect()
}

#[tauri::command]
pub fn voces(app: AppHandle) -> Value {
    let naturales: Vec<Value> = catalogo().into_iter().map(|v| json!({ "id": v["id"], "idioma": v["idioma"], "nombre": v["nombre"], "mb": v["mb"], "licencia": v["licencia"], "puesta": puesta(v["id"].as_str().unwrap_or("")) })).collect();
    json!({ "compacta": compacta(&app).join(ESPEAK).is_file(), "motor": casa().join("motor").join(PIPER).is_file(), "naturales": naturales, "nuevas": if compacta(&app).join(natural::NVOZ).is_file() { natural::lista(&nuevas()) } else { json!({}) } })
}

/// Si la conexión se corta a medias, prueba tres veces antes de rendirse.
async fn bajar(url: &str, sha: &str, avance: impl Fn(u64)) -> Result<Vec<u8>, String> {
    let mut r = intento(url, sha, &avance).await;
    for _ in 0..2 {
        if r.is_ok() {
            break;
        }
        let _ = tauri::async_runtime::spawn_blocking(|| std::thread::sleep(Duration::from_secs(2))).await;
        r = intento(url, sha, &avance).await;
    }
    r
}
async fn intento(url: &str, sha: &str, avance: &impl Fn(u64)) -> Result<Vec<u8>, String> {
    let red = |e: reqwest::Error| {
        eprintln!("Voz: {e:?}");
        "No se pudo descargar la voz. Revisa tu conexión y prueba otra vez.".to_string()
    };
    let c = reqwest::Client::builder().connect_timeout(Duration::from_secs(20)).read_timeout(Duration::from_secs(30)).build().map_err(red)?;
    let mut r = c.get(url).send().await.and_then(|r| r.error_for_status()).map_err(red)?;
    let mut b = Vec::new();
    while let Some(x) = r.chunk().await.map_err(red)? {
        b.extend_from_slice(&x);
        avance(b.len() as u64);
    }
    if huella(&b) != sha {
        return Err("La voz descargada no es la esperada y no se guardó. Prueba otra vez.".into());
    }
    Ok(b)
}
/// Guarda con otro nombre y lo cambia al final: un corte a medias no deja una voz rota.
fn guardar(f: &Path, b: &[u8]) -> Result<(), String> {
    let t = f.with_extension("tmp");
    std::fs::write(&t, b).and_then(|_| std::fs::rename(&t, f)).map_err(|e| format!("No pude guardar la voz: {e}"))
}
/// El motor de Piper de 2023 se cierra si la voz trae sonidos escritos con dos letras. Él nunca los usa: se quitan.
fn limpiar(b: &[u8]) -> Option<Vec<u8>> {
    let mut v: Value = serde_json::from_slice(b).ok()?;
    v["phoneme_id_map"].as_object_mut()?.retain(|k, _| k.chars().count() == 1);
    serde_json::to_vec(&v).ok()
}
fn abrir_motor(b: Vec<u8>, dir: &Path) -> Result<(), String> {
    let (tmp, e) = (dir.with_extension("tmp"), |e: String| format!("No pude abrir el motor de voz: {e}"));
    let _ = std::fs::remove_dir_all(&tmp);
    #[cfg(windows)]
    zip::ZipArchive::new(std::io::Cursor::new(b)).and_then(|mut z| z.extract(&tmp)).map_err(|x| e(x.to_string()))?;
    #[cfg(not(windows))]
    tar::Archive::new(flate2::read::GzDecoder::new(&b[..])).unpack(&tmp).map_err(|x| e(x.to_string()))?;
    let _ = std::fs::remove_dir_all(dir);
    std::fs::rename(tmp.join("piper"), dir).map_err(|x| e(x.to_string()))?;
    let _ = std::fs::remove_dir_all(tmp);
    Ok(())
}

#[tauri::command]
pub async fn voz_bajar(app: AppHandle, id: String) -> Result<(), String> {
    if BAJANDO.swap(true, Relaxed) {
        return Err("Ya se está descargando una voz. Espera a que termine.".into());
    }
    let r = if id == "nuevas" { traer_nuevas(&app).await } else { traer(&app, &id).await };
    BAJANDO.store(false, Relaxed);
    let _ = app.emit("voces", ());
    r
}
async fn traer(app: &AppHandle, id: &str) -> Result<(), String> {
    let v = catalogo().into_iter().find(|v| v["id"] == id).ok_or("No conozco esa voz.")?;
    let t = |k: &str| v[k].as_str().unwrap_or("").to_string();
    std::fs::create_dir_all(casa()).map_err(|e| format!("No pude guardar la voz: {e}"))?;
    let falta = !casa().join("motor").join(PIPER).is_file();
    let (motor, voz) = (if falta { 24.0 } else { 0.0 }, v["mb"].as_f64().unwrap_or(60.0));
    let ultimo = AtomicI32::new(0);
    let avance = |mb: f64| {
        let p = (mb / (motor + voz) * 100.0).min(99.0) as i32;
        if ultimo.swap(p, Relaxed) != p {
            let _ = app.emit("bajando-voz", json!({ "id": id, "parte": p }));
        }
    };
    if falta {
        let b = bajar(MOTOR.0, MOTOR.1, |n| avance(n as f64 / 1e6)).await?;
        let dir = casa().join("motor");
        tauri::async_runtime::spawn_blocking(move || abrir_motor(b, &dir)).await.map_err(|e| e.to_string())??;
    }
    let url = format!("{VOCES}{}", t("ruta").replace('ã', "%C3%A3"));
    let datos = bajar(&format!("{url}.json"), &t("sha_json"), |_| {}).await?;
    let modelo = bajar(&url, &t("sha"), |n| avance(motor + n as f64 / 1e6)).await?;
    guardar(&casa().join(format!("{id}.onnx.json")), &limpiar(&datos).ok_or("Esa voz no se puede usar.")?)?;
    guardar(&casa().join(format!("{id}.onnx")), &modelo)
}
/// Las diez voces nuevas comparten los mismos archivos: se bajan juntas. Si se corta, la próxima vez sigue con los que faltan.
async fn traer_nuevas(app: &AppHandle) -> Result<(), String> {
    let dir = nuevas();
    std::fs::create_dir_all(&dir).map_err(|e| format!("No pude guardar la voz: {e}"))?;
    for (v, _, sha) in natural::VOCES {
        let f = dir.join(format!("{v}.bin"));
        if !f.is_file() {
            let b = bajar(&format!("{}voice_styles/{v}.json", natural::BASE), sha, |_| {}).await?;
            guardar(&f, &natural::compactar(&b).ok_or("Esa voz no se puede usar.")?)?;
        }
    }
    let ultimo = AtomicI32::new(-1);
    let mut listo = 0.0;
    for (a, sha, mb) in natural::ARCHIVOS {
        let f = dir.join(a);
        if !f.is_file() {
            let b = bajar(&format!("{}onnx/{a}", natural::BASE), sha, |n| {
                let p = ((listo + n as f64 / 1e6) / natural::MB * 100.0).min(99.0) as i32;
                if ultimo.swap(p, Relaxed) != p {
                    let _ = app.emit("bajando-voz", json!({ "id": "nuevas", "parte": p }));
                }
            }).await?;
            guardar(&f, &b)?;
        }
        listo += mb;
    }
    Ok(())
}
/// Borra una voz. Con la última se va también su motor.
#[tauri::command]
pub fn voz_quitar(app: AppHandle, id: String) -> Result<(), String> {
    if id == "nuevas" {
        std::fs::remove_dir_all(nuevas()).map_err(|e| format!("No pude borrar la voz: {e}"))?;
        let _ = app.emit("voces", ());
        return Ok(());
    }
    if !catalogo().iter().any(|v| v["id"] == id.as_str()) {
        return Err("No conozco esa voz.".into());
    }
    std::fs::remove_file(casa().join(format!("{id}.onnx"))).map_err(|e| format!("No pude borrar la voz: {e}"))?;
    let _ = std::fs::remove_file(casa().join(format!("{id}.onnx.json")));
    if !catalogo().iter().any(|v| puesta(v["id"].as_str().unwrap_or(""))) {
        let _ = std::fs::remove_dir_all(casa().join("motor"));
    }
    let _ = app.emit("voces", ());
    Ok(())
}

/// Convierte el texto en sonido WAV. `voz` es «compacta:es-419», «natural:es_ES-davefx-medium» o «nueva:M2@es».
#[tauri::command]
pub async fn voz_wav(app: AppHandle, voz: String, texto: String, vel: f32) -> Result<tauri::ipc::Response, String> {
    wav(app, voz, texto, vel).await.map(tauri::ipc::Response::new)
}
async fn wav(app: AppHandle, voz: String, texto: String, vel: f32) -> Result<Vec<u8>, String> {
    let mut texto: String = texto.split_whitespace().collect::<Vec<_>>().join(" ").chars().take(1200).collect::<String>() + "\n";
    let vel = vel.clamp(0.5, 2.0);
    let c = match voz.split_once(':') {
        Some(("compacta", v)) if !v.is_empty() && v.chars().all(|c| c.is_ascii_alphanumeric() || c == '-') => {
            let dir = compacta(&app);
            let mut c = Command::new(dir.join(ESPEAK));
            c.args(["--path=.", "-v", v, "-s", &((165.0 * vel) as i32).to_string(), "--stdin", "--stdout"]).current_dir(dir);
            c
        }
        Some(("natural", v)) if catalogo().iter().any(|x| x["id"] == v) && puesta(v) => {
            // Las rutas van relativas: en Windows, Piper no entiende una carpeta de usuario con tildes o eñes.
            let dir = casa().join("motor");
            let mut c = Command::new(dir.join(PIPER));
            c.args(["-q", "--model", &format!("../{v}.onnx"), "--espeak_data", "espeak-ng-data", "--tashkeel_model", "libtashkeel_model.ort", "--length_scale", &format!("{:.2}", 1.0 / vel), "--output_file", "-"]);
            c.env("LD_LIBRARY_PATH", &dir).current_dir(dir);
            c
        }
        Some(("nueva", v)) if natural::puestas(&nuevas()) => {
            let (v, idioma) = v.split_once('@').filter(|(v, i)| natural::VOCES.iter().any(|x| x.0 == *v) && natural::IDIOMAS.contains(i)).ok_or("Esa voz no está instalada.")?;
            let indice: Vec<i32> = std::fs::read(nuevas().join("unicode_indexer.json")).ok().and_then(|b| serde_json::from_slice(&b).ok()).ok_or("Esa voz no se puede usar.")?;
            texto = natural::numeros(&texto, idioma, &indice);
            // Rutas relativas, por lo mismo que Piper.
            let mut c = Command::new(compacta(&app).join(natural::NVOZ));
            c.args([".", &format!("{v}.bin"), natural::PASOS, &format!("{vel:.2}")]).current_dir(nuevas());
            c
        }
        _ => return Err("Esa voz no está instalada.".into()),
    };
    #[cfg(windows)]
    let c = {
        use std::os::windows::process::CommandExt;
        let mut c = c;
        c.creation_flags(0x0800_4000); // sin ventana negra y con menos prioridad que el juego
        c
    };
    tauri::async_runtime::spawn_blocking(move || sacar(c, &texto)).await.map_err(|e| e.to_string())?
}
/// Dice una prueba con la voz elegida, o con la mejor que haya. Es lo que se oye al elegir voz sin ningún chat conectado.
pub async fn probar(app: &AppHandle, bot: &Value, idioma: &str, texto: &str) -> Result<(), String> {
    let (elegida, vel, vol) = (bot["voz"].as_str().unwrap_or(""), bot["vel"].as_f64().unwrap_or(1.0) as f32, bot["vol"].as_f64().unwrap_or(1.0) as f32);
    let nueva = if elegida.starts_with("nueva:") { elegida } else { "nueva:M2" };
    let mut l = vec![format!("{nueva}@{idioma}"), format!("compacta:{}", match idioma { "es" => "es-419", "pt" => "pt-br", "fr" => "fr-fr", "en" => "en-us", i => i })];
    if elegida.contains(':') && !elegida.starts_with("nueva:") {
        l.insert(0, elegida.into());
    } else if !elegida.is_empty() && !elegida.contains(':') {
        l.clear(); // una voz de Windows
    }
    for v in l {
        if let Ok(mut b) = wav(app.clone(), v, texto.into(), vel).await {
            volumen(&mut b, vol);
            return tauri::async_runtime::spawn_blocking(move || sonar(&b)).await.map_err(|e| e.to_string())?;
        }
    }
    crate::chat::speak(texto.into(), vel, vol, Some(elegida.to_string())).await
}
/// Dice algo con una voz de la app y espera a que termine.
pub async fn decir(app: &AppHandle, voz: String, texto: String, vel: f32, vol: f32) -> Result<(), String> {
    let turno = TURNO.load(Relaxed);
    let mut b = wav(app.clone(), voz, texto, vel).await?;
    if turno != TURNO.load(Relaxed) {
        return Ok(()); // la callaron mientras se preparaba
    }
    volumen(&mut b, vol);
    tauri::async_runtime::spawn_blocking(move || sonar(&b)).await.map_err(|e| e.to_string())?
}
/// Quita el silencio de los extremos de un sonido de 16 bits y un canal, y deja un respiro al final.
#[cfg_attr(not(windows), allow(dead_code))]
pub fn recortar(b: &[u8], hz: u32) -> &[u8] {
    let suena = |x: &[u8]| i16::from_le_bytes([x[0], x[1]]).unsigned_abs() > 90;
    let n = b.len() / 2;
    let (Some(i), Some(f)) = (b.chunks_exact(2).position(suena), b.chunks_exact(2).rposition(suena)) else { return &[] };
    let ms = |x: u32| (hz * x / 1000) as usize;
    &b[i.saturating_sub(ms(20)) * 2..(f + ms(120)).min(n) * 2]
}
#[cfg_attr(not(windows), allow(dead_code))]
pub fn con_cabecera(b: &[u8], hz: u32) -> Vec<u8> {
    let mut w = Vec::with_capacity(44 + b.len());
    let n = |x: u32| x.to_le_bytes();
    for x in [&b"RIFF"[..], &n(36 + b.len() as u32), b"WAVEfmt ", &n(16), &[1, 0, 1, 0], &n(hz), &n(hz * 2), &[2, 0, 16, 0], b"data", &n(b.len() as u32), b] {
        w.extend_from_slice(x);
    }
    w
}
/// Dice algo con una voz de Windows.
#[cfg(windows)]
pub fn de_windows(texto: &str, vel: f32, vol: f32, voz: Option<&str>) -> Result<(), String> {
    let turno = TURNO.load(Relaxed);
    let mut b = crate::sapi::wav(texto, vel, voz)?;
    if turno != TURNO.load(Relaxed) || b.len() <= 44 {
        return Ok(());
    }
    volumen(&mut b, vol);
    sonar(&b)
}
static TURNO: AtomicU64 = AtomicU64::new(0);
/// Corta la voz que esté sonando.
pub fn parar() {
    TURNO.fetch_add(1, Relaxed);
    #[cfg(windows)]
    unsafe {
        let _ = windows::Win32::Media::Audio::PlaySoundA(None, None, Default::default());
    }
    #[cfg(not(windows))]
    if let Some(p) = SUENA.lock().unwrap().as_mut() {
        let _ = p.kill();
    }
}
/// El programa que está sonando, para poder cortarlo.
#[cfg(not(windows))]
static SUENA: std::sync::Mutex<Option<std::process::Child>> = std::sync::Mutex::new(None);
/// Baja el volumen de un WAV de 16 bits.
fn volumen(b: &mut [u8], v: f32) {
    if v < 1.0 && b.len() > 44 {
        for x in b[44..].chunks_exact_mut(2) {
            let n = (i16::from_le_bytes([x[0], x[1]]) as f32 * v.max(0.0)) as i16;
            x.copy_from_slice(&n.to_le_bytes());
        }
    }
}
#[cfg(windows)]
fn sonar(b: &[u8]) -> Result<(), String> {
    use windows::Win32::Media::Audio::{PlaySoundA, SND_MEMORY, SND_NODEFAULT, SND_SYNC};
    let bien = unsafe { PlaySoundA(windows::core::PCSTR(b.as_ptr()), None, SND_MEMORY | SND_NODEFAULT | SND_SYNC) };
    if bien.as_bool() { Ok(()) } else { Err("No pude reproducir la voz.".into()) }
}
#[cfg(not(windows))]
fn sonar(b: &[u8]) -> Result<(), String> {
    for (que, args) in [("paplay", &[][..]), ("pw-play", &["-"][..]), ("aplay", &["-q"][..])] {
        let Ok(mut p) = Command::new(que).args(args).stdin(Stdio::piped()).stderr(Stdio::null()).spawn() else { continue };
        let entra = p.stdin.take();
        *SUENA.lock().unwrap() = Some(p);
        let _ = entra.map(|mut e| e.write_all(b));
        // Se espera de a poco: así se puede cortar.
        let bien = loop {
            match SUENA.lock().unwrap().as_mut().map(|p| p.try_wait()) {
                Some(Ok(None)) => {}
                // Si la cortaron no es una falla: no se prueba con otro programa.
                Some(Ok(Some(s))) => break s.success() || s.code().is_none(),
                _ => break false,
            }
            std::thread::sleep(Duration::from_millis(40));
        };
        *SUENA.lock().unwrap() = None;
        if bien {
            return Ok(());
        }
    }
    Err("No pude reproducir la voz.".into())
}
fn sacar(mut c: Command, texto: &str) -> Result<Vec<u8>, String> {
    let mal = |e: std::io::Error| format!("No se pudo abrir la voz: {e}");
    let mut p = c.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::null()).spawn().map_err(mal)?;
    let (mut entra, mut sale) = (p.stdin.take().unwrap(), p.stdout.take().unwrap());
    let _ = entra.write_all(texto.as_bytes());
    drop(entra);
    // Si se queda pegada, se cierra y la app usa otra voz.
    let (avisa, espera) = std::sync::mpsc::channel::<()>();
    let vigila = std::thread::spawn(move || {
        if espera.recv_timeout(Duration::from_secs(25)).is_err() {
            let _ = p.kill();
        }
        p.wait().is_ok_and(|s| s.success())
    });
    let mut b = Vec::new();
    let leido = sale.read_to_end(&mut b);
    let _ = avisa.send(());
    let bien = vigila.join().unwrap_or(false);
    leido.map_err(mal)?;
    if !bien || b.len() <= 44 {
        return Err("La voz no respondió.".into());
    }
    medida(&mut b);
    Ok(b)
}
/// Al escribir de corrido no se sabe cuánto va a durar, y la cabecera del WAV queda con un largo falso.
fn medida(b: &mut [u8]) {
    let n = b.len() as u32;
    if b.len() > 44 && &b[..4] == b"RIFF" && &b[36..40] == b"data" {
        b[4..8].copy_from_slice(&(n - 8).to_le_bytes());
        b[40..44].copy_from_slice(&(n - 44).to_le_bytes());
    }
}

#[cfg(test)]
mod pruebas {
    use super::*;
    #[test]
    fn recorta_el_silencio() {
        let mut b = vec![0u8; 22050 * 2];
        b[22050..22054].copy_from_slice(&[0, 40, 0, 40]);
        let r = recortar(&b, 22050);
        assert!(r.len() > 4 && r.len() < 22050 * 2 / 5, "{}", r.len());
        assert!(recortar(&b[..1000], 22050).is_empty());
        let w = con_cabecera(r, 22050);
        assert_eq!((&w[..4], w.len(), u32::from_le_bytes(w[4..8].try_into().unwrap()) as usize), (&b"RIFF"[..], 44 + r.len(), 36 + r.len()));
    }
    #[test]
    fn el_catalogo_esta_completo() {
        let c = catalogo();
        assert!(c.len() >= 40);
        for v in c {
            let t = |k: &str| v[k].as_str().unwrap().to_string();
            assert!(t("sha").len() == 64 && t("sha_json").len() == 64 && t("ruta").ends_with(&format!("{}.onnx", t("id"))) && !t("licencia").is_empty() && v["mb"].as_u64().unwrap() > 5);
            assert!(t("ruta").replace('ã', "").is_ascii() && !t("licencia").contains("NC"), "{}", t("id"));
        }
    }
    #[test]
    fn quita_los_sonidos_de_dos_letras() {
        let v: Value = serde_json::from_slice(&limpiar("{\"phoneme_id_map\":{\"a\":[1],\"aɪ\":[2],\"ɪ\":[3]}}".as_bytes()).unwrap()).unwrap();
        assert_eq!(v["phoneme_id_map"], json!({ "a": [1], "ɪ": [3] }));
    }
    #[test]
    fn corrige_el_largo_del_wav() {
        let mut b = [b"RIFF".as_slice(), &[255; 4], &[0; 28], b"data", &[255; 4], &[0; 10]].concat();
        medida(&mut b);
        assert_eq!((b[4], b[40]), (46, 10));
    }
}
