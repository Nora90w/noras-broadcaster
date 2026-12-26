//! Voces propias del bot. La compacta (eSpeak NG) viene incluida y habla más de 100 idiomas. Las naturales (Piper) se descargan
//! una por una. Son programas aparte que se abren para cada mensaje y se cierran. El de las voces nuevas queda abierto mientras el
//! chat habla. Callado, el bot no gasta memoria.
use crate::{natural, store};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Child, ChildStdin, ChildStdout, Command, Stdio};
use std::sync::atomic::{AtomicBool, AtomicI32, AtomicU64, Ordering::Relaxed};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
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
/// Los diccionarios que trae el motor de Piper. Con menos quedó a medias: borrar la carpeta mientras hablaba quitaba una parte.
const DICCIONARIOS: usize = 113;
fn motor_sano() -> bool {
    let datos = casa().join("motor/espeak-ng-data");
    casa().join("motor").join(PIPER).is_file()
        && ["intonations", "phondata", "phonindex", "phontab"].iter().all(|x| datos.join(x).is_file())
        && std::fs::read_dir(&datos).is_ok_and(|d| d.flatten().filter(|x| x.file_name().to_string_lossy().ends_with("_dict")).count() >= DICCIONARIOS)
}
/// Quita el motor entero o nada: si está hablando, Windows no deja cambiarle el nombre y queda como estaba.
fn quitar_motor() {
    let (dir, viejo) = (casa().join("motor"), casa().join("motor.viejo"));
    let _ = std::fs::remove_dir_all(&viejo);
    if std::fs::rename(&dir, &viejo).is_ok() {
        let _ = std::fs::remove_dir_all(viejo);
    }
}
fn puesta(id: &str) -> bool {
    casa().join(format!("{id}.onnx")).is_file() && casa().join(format!("{id}.onnx.json")).is_file()
}
fn nuevas() -> PathBuf {
    casa().join("nuevas")
}
fn huella(b: &[u8]) -> String {
    Sha256::digest(b).iter().map(|x| format!("{x:02x}")).collect()
}

#[tauri::command]
pub fn voces(app: AppHandle) -> Value {
    let (sano, con_nuevas) = (motor_sano(), compacta(&app).join(natural::NVOZ).is_file());
    let naturales: Vec<Value> = catalogo().into_iter().filter(|v| {
        // Las nuevas hablan mejor esos idiomas: una de las viejas solo se muestra a quien ya la bajó.
        !con_nuevas || !natural::IDIOMAS.contains(&&v["idioma"].as_str().unwrap_or("")[..2]) || puesta(v["id"].as_str().unwrap_or(""))
    }).map(|v| json!({ "id": v["id"], "idioma": v["idioma"], "nombre": v["nombre"], "mb": v["mb"], "licencia": v["licencia"], "puesta": sano && puesta(v["id"].as_str().unwrap_or("")) })).collect();
    json!({ "compacta": compacta(&app).join(ESPEAK).is_file(), "motor": sano, "naturales": naturales, "nuevas": if con_nuevas { natural::lista(&nuevas()) } else { json!({}) } })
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
    quitar_motor();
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
    let falta = !motor_sano();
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
        if !natural::esta(&dir, a) {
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
        *MOTOR_NUEVAS.lock().unwrap() = None;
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
        quitar_motor();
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
    let texto: String = texto.split_whitespace().collect::<Vec<_>>().join(" ").chars().take(1200).collect::<String>() + "\n";
    let vel = vel.clamp(0.5, 2.0);
    let c = match voz.split_once(':') {
        Some(("compacta", v)) if !v.is_empty() && v.chars().all(|c| c.is_ascii_alphanumeric() || c == '-') => {
            let dir = compacta(&app);
            let mut c = Command::new(dir.join(ESPEAK));
            c.args(["--path=.", "-v", v, "-s", &((165.0 * vel) as i32).to_string(), "--stdin", "--stdout"]).current_dir(dir);
            c
        }
        Some(("natural", v)) if catalogo().iter().any(|x| x["id"] == v) && puesta(v) && motor_sano() => {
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
            let texto = natural::numeros(&texto, idioma, &indice);
            // Apurado, el modelo se come sílabas y los mensajes cortos no se entienden: habla a su ritmo y después se acelera el sonido.
            let pide = format!("{v}.bin {:.2} {}\n{}\n", vel.min(1.0), texto.trim_end().lines().count(), texto.trim_end());
            let programa = compacta(&app).join(natural::NVOZ);
            return tauri::async_runtime::spawn_blocking(move || {
                let mut b = de_nuevas(&programa, &pide)?;
                acelerar(&mut b, vel);
                nivel(&mut b);
                Ok(b)
            }).await.map_err(|e| e.to_string())?;
        }
        _ => return Err("Esa voz no está instalada.".into()),
    };
    tauri::async_runtime::spawn_blocking(move || sacar(callado(c), &texto)).await.map_err(|e| e.to_string())?
}
/// En Windows, sin ventana negra. Con la prioridad de siempre: con menos, un juego que ocupa el procesador hacía hablar al bot varios
/// segundos tarde. Son trabajos cortos, de dos hilos.
#[cfg_attr(not(windows), allow(unused_mut))]
fn callado(mut c: Command) -> Command {
    #[cfg(windows)]
    std::os::windows::process::CommandExt::creation_flags(&mut c, 0x0800_0000);
    c
}
/// El programa de las voces nuevas, abierto. Abrirlo tarda más que decir un mensaje corto, así que se queda un rato por si llega otro.
struct Motor {
    hijo: Arc<Mutex<Child>>,
    entra: ChildStdin,
    sale: ChildStdout,
    usado: Instant,
}
impl Drop for Motor {
    fn drop(&mut self) {
        let mut h = self.hijo.lock().unwrap();
        let _ = h.kill();
        let _ = h.wait();
    }
}
static MOTOR_NUEVAS: Mutex<Option<Motor>> = Mutex::new(None);
/// Con 30 segundos, en un chat tranquilo casi cada mensaje esperaba a que se abriera de nuevo.
const CALLADO: Duration = Duration::from_secs(300);
/// Lo deja abierto antes de que llegue un mensaje, y lo mantiene así. Se pide cada tanto mientras se transmite con el bot leyendo.
pub fn calentar(app: &AppHandle) -> Result<(), String> {
    let programa = compacta(app).join(natural::NVOZ);
    if !programa.is_file() || !natural::puestas(&nuevas()) {
        return Ok(());
    }
    let mut m = MOTOR_NUEVAS.lock().unwrap_or_else(|e| e.into_inner());
    match m.as_mut() {
        Some(m) => m.usado = Instant::now(),
        None => *m = Some(abrir_nuevas(&programa)?),
    }
    Ok(())
}

fn de_nuevas(programa: &Path, pide: &str) -> Result<Vec<u8>, String> {
    let mut m = MOTOR_NUEVAS.lock().unwrap_or_else(|e| e.into_inner());
    // Si el que estaba abierto se cerró, se prueba una vez con otro.
    let mut r = Err(String::new());
    for _ in 0..if m.is_some() { 2 } else { 1 } {
        if m.is_none() {
            *m = Some(abrir_nuevas(programa)?);
        }
        r = pedir(m.as_mut().unwrap(), pide);
        if r.is_ok() {
            return r;
        }
        *m = None;
    }
    r
}
fn abrir_nuevas(programa: &Path) -> Result<Motor, String> {
    // Una sola vez, un par de segundos: convierte los modelos recién bajados, o los que dejó una versión anterior, para que hablar
    // ocupe diez veces menos memoria.
    if natural::por_preparar(&nuevas()) {
        let mut c = Command::new(programa);
        c.args([".", "preparar"]).current_dir(nuevas()).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null());
        // Si se queda pegado (un antivirus, por ejemplo) no puede dejar mudo al bot: sin esto habla igual, con más memoria.
        if let Ok(mut p) = callado(c).spawn() {
            let tope = Instant::now() + Duration::from_secs(20);
            while Instant::now() < tope && matches!(p.try_wait(), Ok(None)) {
                std::thread::sleep(Duration::from_millis(50));
            }
            let _ = p.kill();
            let _ = p.wait();
        }
    }
    let mut c = Command::new(programa);
    // Rutas relativas, por lo mismo que Piper.
    c.args([".", natural::PASOS]).current_dir(nuevas()).stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::null());
    let mut hijo = callado(c).spawn().map_err(|e| format!("No se pudo abrir la voz: {e}"))?;
    let (entra, sale) = (hijo.stdin.take().unwrap(), hijo.stdout.take().unwrap());
    std::thread::spawn(|| loop {
        std::thread::sleep(Duration::from_secs(5));
        let mut m = MOTOR_NUEVAS.lock().unwrap_or_else(|e| e.into_inner());
        if m.as_ref().is_none_or(|m| m.usado.elapsed() > CALLADO) {
            *m = None;
            return;
        }
    });
    Ok(Motor { hijo: Arc::new(Mutex::new(hijo)), entra, sale, usado: Instant::now() })
}
fn pedir(m: &mut Motor, pide: &str) -> Result<Vec<u8>, String> {
    let (avisa, espera) = std::sync::mpsc::channel::<()>();
    let hijo = m.hijo.clone();
    // Si se queda pegado, se cierra y la app usa otra voz.
    let vigila = std::thread::spawn(move || {
        if espera.recv_timeout(Duration::from_secs(25)) == Err(std::sync::mpsc::RecvTimeoutError::Timeout) {
            let _ = hijo.lock().unwrap().kill();
        }
    });
    let mut b = vec![0; 44];
    let r = m.entra.write_all(pide.as_bytes()).and_then(|_| m.entra.flush()).and_then(|_| m.sale.read_exact(&mut b)).and_then(|_| {
        b.resize(44 + u32::from_le_bytes([b[40], b[41], b[42], b[43]]) as usize, 0);
        m.sale.read_exact(&mut b[44..])
    });
    drop(avisa);
    let _ = vigila.join();
    m.usado = Instant::now();
    if r.is_err() || b.len() <= 44 { Err("La voz no respondió.".into()) } else { Ok(b) }
}
/// Hace más rápido un WAV de 16 bits y un canal sin cambiar el tono: junta trozos de 30 ms donde la onda calza mejor.
fn acelerar(b: &mut Vec<u8>, vel: f32) {
    if vel < 1.02 || b.len() <= 44 {
        return;
    }
    let hz = u32::from_le_bytes([b[24], b[25], b[26], b[27]]) as usize;
    let x: Vec<f32> = b[44..].chunks_exact(2).map(|s| i16::from_le_bytes([s[0], s[1]]) as f32).collect();
    let (medio, busca) = (hz * 15 / 1000, hz * 12 / 1000);
    let largo = medio * 2;
    if x.len() < largo * 3 {
        return;
    }
    let peso: Vec<f32> = (0..largo).map(|i| 0.5 - 0.5 * (i as f32 / largo as f32 * std::f32::consts::TAU).cos()).collect();
    let mut y = vec![0f32; (x.len() as f32 / vel) as usize + largo];
    // El primer medio trozo no tiene con qué juntarse: va entero.
    y[..medio].copy_from_slice(&x[..medio]);
    y[medio..largo].iter_mut().enumerate().for_each(|(i, v)| *v = x[medio + i] * peso[medio + i]);
    let (mut antes, mut k) = (0, 1);
    loop {
        let (ideal, sale) = ((k as f32 * medio as f32 * vel) as usize, k * medio);
        if ideal + busca + largo > x.len() || antes + medio + largo > x.len() || sale + largo > y.len() {
            // Lo que queda, tal cual.
            let sigue = antes + medio;
            y.truncate(sale + medio);
            for i in 0..medio.min(x.len() - sigue) {
                y[sale + i] += x[sigue + i] * peso[i];
            }
            break;
        }
        let sigue = &x[antes + medio..antes + medio + largo];
        let calza = |q: usize| {
            let (mut junto, mut fuerza) = (0f32, 1f32);
            for i in (0..largo).step_by(3) {
                junto += x[q + i] * sigue[i];
                fuerza += x[q + i] * x[q + i];
            }
            junto / fuerza.sqrt()
        };
        let mut mejor = (f32::MIN, ideal);
        for q in (ideal.saturating_sub(busca)..ideal + busca).step_by(4) {
            let c = calza(q);
            if c > mejor.0 {
                mejor = (c, q);
            }
        }
        antes = mejor.1;
        for i in 0..largo {
            y[sale + i] += x[antes + i] * peso[i];
        }
        k += 1;
    }
    b.truncate(44);
    b.extend(y.iter().flat_map(|v| (v.clamp(-32767.0, 32767.0) as i16).to_le_bytes()));
    medida(b);
}
/// Todas las voces al mismo volumen y con aire arriba. Las de Piper llegaban pegadas al máximo y, junto al juego, sonaban saturadas.
fn nivel(b: &mut [u8]) {
    if b.len() <= 44 {
        return;
    }
    let (mut suma, mut n, mut pico) = (0f64, 0u32, 0f64);
    for x in b[44..].chunks_exact(2) {
        let v = i16::from_le_bytes([x[0], x[1]]) as f64 / 32768.0;
        pico = pico.max(v.abs());
        if v.abs() > 0.02 {
            suma += v * v;
            n += 1;
        }
    }
    if n == 0 {
        return;
    }
    let g = (0.11 / (suma / n as f64).sqrt()).min(0.7 / pico).min(4.0);
    for x in b[44..].chunks_exact_mut(2) {
        let v = (i16::from_le_bytes([x[0], x[1]]) as f64 * g) as i16;
        x.copy_from_slice(&v.to_le_bytes());
    }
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
            let turno = TURNO.load(Relaxed);
            return tauri::async_runtime::spawn_blocking(move || sonar_vigilado(b, turno)).await.map_err(|e| e.to_string())?;
        }
    }
    crate::chat::speak(texto.into(), vel, vol, Some(elegida.to_string())).await
}
/// Los sonidos preparados que esperan su turno. Así el bot hace el próximo mensaje mientras suena el de ahora.
static LISTOS: Mutex<Vec<(u64, Vec<u8>)>> = Mutex::new(Vec::new());
/// Hace el sonido y lo guarda. Entrega el número con que se pide.
pub async fn preparar(app: &AppHandle, voz: String, texto: String, vel: f32, vol: f32) -> Result<u64, String> {
    static NUMERO: AtomicU64 = AtomicU64::new(1);
    let turno = TURNO.load(Relaxed);
    let mut b = wav(app.clone(), voz, texto, vel).await?;
    volumen(&mut b, vol);
    let n = NUMERO.fetch_add(1, Relaxed);
    if turno == TURNO.load(Relaxed) {
        let mut l = LISTOS.lock().unwrap();
        // Nunca hay más de uno o dos; el tope es por si alguno no se llega a pedir.
        if l.len() >= 4 {
            l.remove(0);
        }
        l.push((n, b));
    }
    Ok(n)
}
/// Toca un sonido preparado y espera a que termine. Si lo callaron antes, no suena.
pub async fn tocar(n: u64) -> Result<(), String> {
    let turno = TURNO.load(Relaxed);
    let b = {
        let mut l = LISTOS.lock().unwrap();
        l.iter().position(|x| x.0 == n).map(|i| l.remove(i).1)
    };
    let Some(b) = b else { return Ok(()) };
    tauri::async_runtime::spawn_blocking(move || sonar_vigilado(b, turno)).await.map_err(|e| e.to_string())?
}
fn segundos(b: &[u8]) -> f32 {
    let n = |i: usize| u32::from_le_bytes([b[i], b[i + 1], b[i + 2], b[i + 3]]) as f32;
    if b.len() > 44 { (b.len() - 44) as f32 / n(28).max(1.0) } else { 0.0 }
}
/// Si el equipo de sonido se queda pegado (por ejemplo, al desconectar los audífonos), el bot no espera para siempre: sigue con el próximo.
fn sonar_vigilado(b: Vec<u8>, turno: u64) -> Result<(), String> {
    let tope = Duration::from_secs_f32(segundos(&b) + 5.0);
    let (avisa, espera) = std::sync::mpsc::channel();
    std::thread::spawn(move || avisa.send(if turno == TURNO.load(Relaxed) { sonar(&b, turno) } else { Ok(()) }));
    espera.recv_timeout(tope).unwrap_or_else(|_| {
        std::thread::spawn(cortar);
        Err("El sonido del equipo no respondió.".into())
    })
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
    nivel(&mut b);
    volumen(&mut b, vol);
    sonar_vigilado(b, turno)
}
static TURNO: AtomicU64 = AtomicU64::new(0);
/// Corta la voz que esté sonando.
pub fn parar() {
    TURNO.fetch_add(1, Relaxed);
    LISTOS.lock().unwrap().clear();
    cortar();
}
fn cortar() {
    // En Windows, el que suena mira TURNO y se corta solo.
    #[cfg(not(windows))]
    if let Some(p) = SUENA.lock().unwrap().as_mut() {
        let _ = p.kill();
    }
}
/// El programa que está sonando, para poder cortarlo.
#[cfg(not(windows))]
static SUENA: Mutex<Option<Child>> = Mutex::new(None);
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
fn sonar(b: &[u8], turno: u64) -> Result<(), String> {
    // Cada mensaje abre su propia salida. Con PlaySound había una sola para toda la app: callar al bot mientras hablaba tenía que
    // esperar a que terminara, y si una se quedaba pegada no volvía a sonar ninguna.
    use windows::Win32::Media::Audio::{waveOutClose, waveOutOpen, waveOutPrepareHeader, waveOutReset, waveOutUnprepareHeader, waveOutWrite, CALLBACK_NULL, HWAVEOUT, WAVEFORMATEX, WAVEHDR, WAVE_FORMAT_PCM, WAVE_MAPPER, WHDR_DONE};
    if b.len() <= 44 {
        return Ok(());
    }
    let n = |i: usize| u16::from_le_bytes([b[i], b[i + 1]]);
    let hz = u32::from_le_bytes([b[24], b[25], b[26], b[27]]);
    let (canales, bits) = (n(22), n(34));
    let junto = canales * bits / 8;
    let formato = WAVEFORMATEX { wFormatTag: WAVE_FORMAT_PCM as u16, nChannels: canales, nSamplesPerSec: hz, nAvgBytesPerSec: hz * junto as u32, nBlockAlign: junto, wBitsPerSample: bits, cbSize: 0 };
    let (mut h, medida) = (HWAVEOUT::default(), std::mem::size_of::<WAVEHDR>() as u32);
    unsafe {
        if waveOutOpen(Some(&mut h), WAVE_MAPPER, &formato, 0, 0, CALLBACK_NULL) != 0 {
            return Err("No pude reproducir la voz.".into());
        }
        let mut c = WAVEHDR { lpData: windows::core::PSTR(b[44..].as_ptr() as *mut u8), dwBufferLength: (b.len() - 44) as u32, ..Default::default() };
        let bien = waveOutPrepareHeader(h, &mut c, medida) == 0 && waveOutWrite(h, &mut c, medida) == 0;
        // Si se desconecta el equipo de sonido, no avisa que terminó: se deja de esperar.
        let tope = Instant::now() + Duration::from_secs_f32(segundos(b) + 4.0);
        while bien && Instant::now() < tope && std::ptr::read_volatile(&raw const c.dwFlags) & WHDR_DONE == 0 && turno == TURNO.load(Relaxed) {
            std::thread::sleep(Duration::from_millis(20));
        }
        // Devuelve el sonido que quede sin tocar: después de esto Windows ya no lo lee.
        waveOutReset(h);
        waveOutUnprepareHeader(h, &mut c, medida);
        waveOutClose(h);
        if bien { Ok(()) } else { Err("No pude reproducir la voz.".into()) }
    }
}
#[cfg(not(windows))]
fn sonar(b: &[u8], _: u64) -> Result<(), String> {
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
    nivel(&mut b);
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
    /// Callar corta el sonido al momento y el próximo suena entero. Pide un equipo de sonido:
    /// cargo test callar_corta -- --ignored
    #[test]
    #[ignore]
    fn callar_corta_y_el_proximo_suena() {
        let tono = |s: usize| con_cabecera(&(0..22050 * s).flat_map(|i| (((i as f32 * 0.12).sin() * 3000.0) as i16).to_le_bytes()).collect::<Vec<_>>(), 22050);
        let suena = |s: usize| { let (b, t) = (tono(s), TURNO.load(Relaxed)); std::thread::spawn(move || { let a = Instant::now(); (sonar_vigilado(b, t), a.elapsed()) }) };
        for _ in 0..5 {
            let h = suena(4);
            std::thread::sleep(Duration::from_millis(500));
            let a = Instant::now();
            parar();
            assert!(a.elapsed() < Duration::from_millis(200), "callar espera: {:?}", a.elapsed());
            let (r, d) = h.join().unwrap();
            assert!(r.is_ok() && d < Duration::from_millis(900), "no se cortó: {r:?} {d:?}");
            let (r, d) = suena(1).join().unwrap();
            assert!(r.is_ok() && d > Duration::from_millis(900) && d < Duration::from_millis(2500), "no sonó: {r:?} {d:?}");
        }
    }
    /// Baja todas las voces como lo hace la app y las hace hablar una por una. Tarda y usa internet, por eso se pide aparte:
    /// NORA_VOZ=<carpeta voz> PRUEBA_VOCES=<frases.json> xvfb-run cargo test todas_las_voces -- --ignored --nocapture
    /// `frases.json` es { idioma: frase }. Deja un WAV por voz e idioma junto a ese archivo.
    #[test]
    #[ignore]
    #[cfg(target_os = "linux")]
    fn todas_las_voces() {
        let lista = PathBuf::from(std::env::var("PRUEBA_VOCES").unwrap());
        let frases: Value = serde_json::from_slice(&std::fs::read(&lista).unwrap()).unwrap();
        let carpeta = lista.parent().unwrap().to_path_buf();
        store::abrir(carpeta.join("config"));
        let app = tauri::Builder::default().any_thread().build(tauri::generate_context!()).unwrap();
        let h = app.handle().clone();
        let mut mal = vec![];
        let mut bajar: Vec<String> = catalogo().iter().map(|v| v["id"].as_str().unwrap().into()).collect();
        bajar.insert(0, "nuevas".into());
        for id in &bajar {
            if let Err(e) = tauri::async_runtime::block_on(voz_bajar(h.clone(), id.clone())) {
                mal.push(format!("bajar {id}: {e}"));
            }
        }
        let mut decir: Vec<(String, String)> = vec![];
        for v in natural::VOCES {
            decir.extend(natural::IDIOMAS.iter().map(|i| (format!("nueva:{}@{i}", v.0), i.to_string())));
        }
        decir.extend(catalogo().iter().map(|v| (format!("natural:{}", v["id"].as_str().unwrap()), v["idioma"].as_str().unwrap()[..2].to_string())));
        for (v, i) in &decir {
            let Some(t) = frases[i].as_str() else { mal.push(format!("sin frase: {i}")); continue };
            match tauri::async_runtime::block_on(wav(h.clone(), v.clone(), t.into(), 1.0)) {
                Ok(b) => std::fs::write(carpeta.join(format!("{}.wav", v.replace(':', "_"))), b).unwrap(),
                Err(e) => mal.push(format!("{v}: {e}")),
            }
        }
        println!("{} voces e idiomas, {} fallas", decir.len(), mal.len());
        assert!(mal.is_empty(), "{mal:#?}");
    }
    /// Cuánto tarda en estar listo un mensaje con la voz cerrada y con la voz ya abierta. Pide las voces nuevas en XDG_CONFIG_HOME.
    /// NORA_VOZ=<carpeta voz> PRUEBA_CASA=<carpeta con voces/nuevas> xvfb-run cargo test voz_a_tiempo -- --ignored --nocapture
    #[test]
    #[ignore]
    #[cfg(target_os = "linux")]
    fn voz_a_tiempo() {
        store::abrir(std::env::var("PRUEBA_CASA").unwrap().into());
        let app = tauri::Builder::default().any_thread().build(tauri::generate_context!()).unwrap();
        let h = app.handle().clone();
        let decir = |t: &str| {
            let a = Instant::now();
            tauri::async_runtime::block_on(wav(h.clone(), "nueva:M2@es".into(), t.into(), 1.65)).unwrap();
            a.elapsed()
        };
        let t = "Pedro90 dice: qué juego es ese, se ve muy bueno";
        let cerrada = decir(t);
        *MOTOR_NUEVAS.lock().unwrap() = None;
        calentar(&h).unwrap();
        assert!(MOTOR_NUEVAS.lock().unwrap().is_some());
        std::thread::sleep(Duration::from_secs(8));
        let abierta = decir(t);
        println!("cerrada {cerrada:?}, abierta {abierta:?}");
        assert!(abierta < cerrada);
    }
    /// Mensajes de chat cortos con la velocidad alta, en todas las voces nuevas y las descargadas, y un motor de Piper a medias.
    /// Usa la carpeta que dejó `todas_las_voces`; deja los WAV en `cortos`.
    #[test]
    #[ignore]
    #[cfg(target_os = "linux")]
    fn mensajes_cortos() {
        let carpeta = PathBuf::from(std::env::var("PRUEBA_VOCES").unwrap()).parent().unwrap().to_path_buf();
        store::abrir(carpeta.join("config"));
        let app = tauri::Builder::default().any_thread().build(tauri::generate_context!()).unwrap();
        let h = app.handle().clone();
        std::fs::create_dir_all(carpeta.join("cortos")).unwrap();
        let mut decir: Vec<String> = natural::VOCES.iter().map(|v| format!("nueva:{}@es", v.0)).collect();
        decir.extend(catalogo().iter().map(|v| format!("natural:{}", v["id"].as_str().unwrap())).filter(|v| v.contains(":es_")));
        for v in &decir {
            for (i, t) in ["wenas.", "Pedro dice: hola.", "Ana dice: qué juego es ese.", "Lucho dice: buenas noches a todos."].iter().enumerate() {
                for vel in [1.0, 1.65, 1.98] {
                    let ya = Instant::now();
                    let b = tauri::async_runtime::block_on(wav(h.clone(), v.clone(), t.to_string(), vel)).unwrap();
                    println!("{v} {i} {vel}: {:.2} s para {:.2} s de voz", ya.elapsed().as_secs_f32(), segundos(&b));
                    assert!(b[44..].chunks_exact(2).all(|x| i16::from_le_bytes([x[0], x[1]]).unsigned_abs() < 23100), "saturada");
                    std::fs::write(carpeta.join(format!("cortos/{}_{i}_{vel}.wav", v.replace(':', "_"))), b).unwrap();
                }
            }
        }
        let falta = casa().join("motor/espeak-ng-data/es_dict");
        std::fs::remove_file(&falta).unwrap();
        assert!(!motor_sano() && !voces(h.clone())["naturales"].as_array().unwrap().iter().any(|v| v["puesta"] == true));
        tauri::async_runtime::block_on(voz_bajar(h.clone(), "ca_ES-upc_ona-x_low".into())).unwrap();
        assert!(motor_sano() && falta.is_file());
        std::thread::sleep(CALLADO + Duration::from_secs(6));
        assert!(MOTOR_NUEVAS.lock().unwrap().is_none(), "callado no gasta memoria");
    }
    /// Un tono de 220 Hz a 44.100, tan fuerte como se pida.
    fn tono(seg: f32, fuerza: f32) -> Vec<u8> {
        let b: Vec<u8> = (0..(44100.0 * seg) as usize).flat_map(|i| (((i as f32 * 220.0 / 44100.0 * std::f32::consts::TAU).sin() * fuerza * 32767.0) as i16).to_le_bytes()).collect();
        con_cabecera(&b, 44100)
    }
    #[test]
    fn acelera_sin_cambiar_el_tono() {
        for vel in [1.3, 1.65, 2.0] {
            let mut b = tono(1.5, 0.5);
            acelerar(&mut b, vel);
            assert!((segundos(&b) - 1.5 / vel).abs() < 0.06, "{vel}: {}", segundos(&b));
            assert_eq!(u32::from_le_bytes(b[40..44].try_into().unwrap()) as usize, b.len() - 44);
            let x: Vec<i16> = b[44..].chunks_exact(2).map(|s| i16::from_le_bytes([s[0], s[1]])).collect();
            let cruces = x.windows(2).filter(|w| w[0] < 0 && w[1] >= 0).count() as f32 / segundos(&b);
            assert!((cruces - 220.0).abs() < 8.0, "{vel}: {cruces} Hz");
        }
        let mut corto = tono(0.05, 0.5);
        acelerar(&mut corto, 2.0);
        assert_eq!(corto, tono(0.05, 0.5));
    }
    #[test]
    fn empareja_el_volumen() {
        let pico = |b: &[u8]| b[44..].chunks_exact(2).map(|s| i16::from_le_bytes([s[0], s[1]]).unsigned_abs()).max().unwrap();
        let (mut fuerte, mut bajo) = (tono(0.5, 1.0), tono(0.5, 0.06));
        nivel(&mut fuerte);
        nivel(&mut bajo);
        assert!(pico(&fuerte) < 7000 && pico(&bajo).abs_diff(pico(&fuerte)) < 700, "{} {}", pico(&fuerte), pico(&bajo));
        let mut mudo = tono(0.1, 0.0);
        nivel(&mut mudo);
        assert_eq!(pico(&mudo), 0);
    }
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
        assert!(c.len() >= 39);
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
