//! Abre el motor (el de OBS o el de Nora, en su propio proceso) y habla con él por su entrada y salida estándar.
//! Si el motor se cae, lo vuelve a abrir y repone lo que estaba en marcha.
use serde_json::{json, Value};
use std::collections::HashMap;
use std::io::{BufRead, BufReader, Write};
use std::path::PathBuf;
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::Relaxed};
use std::sync::mpsc::{channel, Sender};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

type Listener = Box<dyn Fn(&Value) + Send + Sync>;

pub struct Places {
    /// Idioma de los formularios que declara libobs.
    pub idioma: &'static str,
    pub exe: PathBuf,
    /// El motor propio, si vino con la app. Habla igual que el otro.
    pub propio: PathBuf,
    /// Carpeta con los módulos y datos de libobs.
    pub root: PathBuf,
    pub config: PathBuf,
    pub log: PathBuf,
}
pub struct Motor {
    places: Places,
    input: Mutex<Option<ChildStdin>>,
    child: Mutex<Option<Child>>,
    waiting: Mutex<HashMap<u64, Sender<Value>>>,
    next: AtomicU64,
    quit: AtomicBool,
    /// Cuál se usa, y si se está cambiando de uno a otro.
    own: AtomicBool,
    changing: AtomicBool,
    listener: Listener,
    log: Mutex<Option<std::fs::File>>,
}

/// Agrega al registro qué significa un error conocido y, si la persona puede hacer algo, el aviso para la pantalla.
fn explicar(t: &str) -> (String, Option<&'static str>) {
    static ULTIMO: Mutex<Option<std::time::Instant>> = Mutex::new(None);
    if t.contains("init_pipe: failed") {
        // libobs reintenta cada pocos segundos: con un aviso por minuto basta.
        let mut u = ULTIMO.lock().unwrap();
        let toca = u.is_none_or(|x| x.elapsed() > Duration::from_secs(60));
        if toca {
            *u = Some(std::time::Instant::now());
        }
        return (format!("{t} (otra captura ya está conectada a ese juego)"), toca.then_some("Otro programa u otra fuente ya está capturando ese juego. Cierra la captura de juego de OBS o Streamlabs, o usa captura de ventana."));
    }
    let nota = [
        ("RTWQ setup failed", "no afecta: el sonido se captura con el método clásico"),
        ("CoInitializeEx failed: 0x80010106", "no afecta: el motor ya lo había iniciado"),
        ("obs2_update/win-capture", "a propósito: la app no consulta los servidores de OBS"),
        ("to non-texture encoder", "gasta más: el video pasa por el procesador antes de comprimirse"),
        ("Failed to initialize module 'obs-nvenc", "normal si el equipo no tiene NVIDIA"),
    ];
    if let Some((_, n)) = nota.iter().find(|(k, _)| t.contains(k)) {
        return (format!("{t} ({n})"), None);
    }
    (t.into(), None)
}

impl Motor {
    /// Abre el motor y lo mantiene abierto. `listener` recibe cada aviso, siempre desde el mismo hilo.
    pub fn open(places: Places, own: bool, listener: Listener) -> Arc<Self> {
        let _ = std::fs::create_dir_all(places.log.parent().unwrap_or(&places.log));
        let _ = std::fs::rename(&places.log, places.log.with_extension("anterior.txt"));
        let log = std::fs::File::create(&places.log).ok();
        let own = AtomicBool::new(own && places.propio.exists());
        let m = Arc::new(Self { places, own, changing: AtomicBool::new(false), input: Mutex::default(), child: Mutex::default(), waiting: Mutex::default(), next: AtomicU64::new(1), quit: AtomicBool::new(false), listener, log: Mutex::new(log) });
        let me = m.clone();
        std::thread::spawn(move || {
            let mut fails = 0;
            while !me.quit.load(Relaxed) {
                let at = Instant::now();
                let why = me.live();
                *me.input.lock().unwrap() = None;
                me.waiting.lock().unwrap().clear(); // quien esperaba recibe un error
                if me.quit.load(Relaxed) {
                    break;
                }
                if me.changing.swap(false, Relaxed) {
                    fails = 0;
                    continue;
                }
                fails = if at.elapsed() > Duration::from_secs(60) { 1 } else { fails + 1 };
                me.write_log(&format!("El motor se cerró: {why}"));
                if fails >= 2 && me.own.swap(false, Relaxed) {
                    // El propio no abre en este equipo: se sigue con el de siempre, sin tocar lo que la persona eligió.
                    me.write_log("Sigo con el motor de OBS.");
                    (me.listener)(&json!({ "ev": "caido", "cambio": true, "texto": why }));
                    (me.listener)(&json!({ "ev": "aviso", "texto": "El motor de Nora no pudo abrir en este equipo. Sigo con el de OBS." }));
                    fails = 0;
                    continue;
                }
                (me.listener)(&json!({ "ev": "caido", "veces": fails, "texto": why, "final": fails >= 4 }));
                if fails >= 4 {
                    break;
                }
                std::thread::sleep(Duration::from_millis(400 * fails));
            }
        });
        m
    }
    /// Cambia de motor. El que está abierto se cierra bien y el otro abre con las mismas escenas.
    pub fn usar(&self, own: bool) {
        let own = own && self.places.propio.exists();
        if self.own.swap(own, Relaxed) == own {
            return;
        }
        self.changing.store(true, Relaxed);
        (self.listener)(&json!({ "ev": "caido", "cambio": true }));
        *self.input.lock().unwrap() = None;
    }
    fn command(&self) -> Command {
        let mut c = Command::new(if self.own.load(Relaxed) { &self.places.propio } else { &self.places.exe });
        let plain = |p: &PathBuf| p.to_string_lossy().replace('\\', "/");
        c.arg(plain(&self.places.root)).arg(plain(&self.places.config)).arg(self.places.idioma);
        c.current_dir(self.places.exe.parent().unwrap_or(&self.places.root));
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            c.creation_flags(0x0800_0000 | 0x0000_0020); // sin consola y con prioridad normal
        }
        #[cfg(not(windows))]
        {
            // libobs busca sus propias bibliotecas junto al motor.
            let lib = self.places.root.join("lib");
            let old = std::env::var("LD_LIBRARY_PATH").unwrap_or_default();
            c.env("LD_LIBRARY_PATH", if old.is_empty() { lib.display().to_string() } else { format!("{}:{old}", lib.display()) });
        }
        c.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::null());
        c
    }
    /// Vive mientras viva el proceso. Devuelve por qué terminó.
    fn live(&self) -> String {
        let mut child = match self.command().spawn() {
            Ok(c) => c,
            Err(e) => return format!("no pude abrirlo ({e})"),
        };
        *self.input.lock().unwrap() = child.stdin.take();
        let out = child.stdout.take().unwrap();
        *self.child.lock().unwrap() = Some(child);
        for line in BufReader::new(out).split(b'\n').map_while(Result::ok) {
            let Ok(v) = serde_json::from_slice::<Value>(&line) else { continue };
            match v["ev"].as_str() {
                None => {
                    if let Some(s) = v["id"].as_u64().and_then(|id| self.waiting.lock().unwrap().remove(&id)) {
                        let _ = s.send(v);
                    }
                }
                Some("registro") => {
                    let (t, avisar) = explicar(v["texto"].as_str().unwrap_or(""));
                    self.write_log(&t);
                    if let Some(texto) = avisar {
                        (self.listener)(&json!({ "ev": "aviso", "texto": texto }));
                    }
                }
                Some(_) => (self.listener)(&v),
            }
        }
        let status = self.child.lock().unwrap().take().and_then(|mut c| c.wait().ok());
        status.map_or("sin datos".into(), |s| s.to_string())
    }
    pub fn write_log(&self, text: &str) {
        if let Some(f) = self.log.lock().unwrap().as_mut() {
            let _ = writeln!(f, "{} {}", chrono::Local::now().format("%H:%M:%S%.3f"), text.trim_end());
        }
    }
    /// Envía una orden y espera su respuesta.
    pub fn ask(&self, mut order: Value) -> Result<Value, String> {
        let id = self.next.fetch_add(1, Relaxed);
        order["id"] = id.into();
        let (tx, rx) = channel();
        self.waiting.lock().unwrap().insert(id, tx);
        let sent = match self.input.lock().unwrap().as_mut() {
            Some(i) => i.write_all(format!("{order}\n").as_bytes()).and_then(|_| i.flush()).is_ok(),
            None => false,
        };
        if !sent {
            self.waiting.lock().unwrap().remove(&id);
            return Err("El motor todavía no está listo.".into());
        }
        let r = rx.recv_timeout(Duration::from_secs(40)).map_err(|_| {
            self.waiting.lock().unwrap().remove(&id);
            "El motor no respondió.".to_string()
        })?;
        match r["error"].as_str() {
            Some(e) => Err(e.into()),
            None => Ok(r),
        }
    }
    /// Cierra el motor: al cerrar su entrada termina bien los archivos y sale solo.
    pub fn close(&self) {
        self.quit.store(true, Relaxed);
        *self.input.lock().unwrap() = None;
        for _ in 0..150 {
            match self.child.lock().unwrap().as_mut().map(|c| c.try_wait()) {
                Some(Ok(None)) => {}
                _ => return,
            }
            std::thread::sleep(Duration::from_millis(100));
        }
        if let Some(c) = self.child.lock().unwrap().as_mut() {
            let _ = c.kill();
        }
    }
}
