//! Abre el Motor de Nora en su propio proceso y habla con él por su entrada y salida estándar.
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

/// Lo que devuelve el motor si se reinició la tarjeta gráfica.
const CARD_LOST: i32 = 3;
type Listener = Box<dyn Fn(&Value) + Send + Sync>;

pub struct Places {
    pub exe: PathBuf,
    /// Carpeta del motor y sus bibliotecas.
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
    /// La última vez terminó porque se reinició la tarjeta gráfica.
    tarjeta: AtomicBool,
    listener: Listener,
    log: Mutex<Option<std::fs::File>>,
}

impl Motor {
    /// Abre el motor y lo mantiene abierto. `listener` recibe cada aviso, siempre desde el mismo hilo.
    pub fn open(places: Places, listener: Listener) -> Arc<Self> {
        let _ = std::fs::create_dir_all(places.log.parent().unwrap_or(&places.log));
        let _ = std::fs::rename(&places.log, places.log.with_extension("anterior.txt"));
        let log = std::fs::File::create(&places.log).ok();
        let m = Arc::new(Self { places, input: Mutex::default(), child: Mutex::default(), waiting: Mutex::default(), next: AtomicU64::new(1), quit: AtomicBool::new(false), tarjeta: AtomicBool::new(false), listener, log: Mutex::new(log) });
        let me = m.clone();
        std::thread::spawn(move || {
            let (mut fails, mut espera) = (0, 0);
            while !me.quit.load(Relaxed) {
                let at = Instant::now();
                let why = me.live();
                *me.input.lock().unwrap() = None;
                me.waiting.lock().unwrap().clear(); // quien esperaba recibe un error
                if me.quit.load(Relaxed) {
                    break;
                }
                // Se reinició la tarjeta, casi siempre por instalar su controlador. Eso tarda y puede pasar varias veces: no es un fallo.
                if me.tarjeta.load(Relaxed) {
                    espera = 90;
                }
                if espera > 0 {
                    espera -= 1;
                    me.write_log(&format!("La tarjeta gráfica se está reiniciando: vuelvo a abrir el motor ({why})"));
                    (me.listener)(&json!({ "ev": "caido", "veces": 1, "texto": why, "final": false }));
                    std::thread::sleep(Duration::from_secs(1));
                    // Si aguanta un minuto abierto, ya pasó.
                    if at.elapsed() < Duration::from_secs(60) || me.tarjeta.load(Relaxed) {
                        continue;
                    }
                    espera = 0;
                }
                fails = if at.elapsed() > Duration::from_secs(60) { 1 } else { fails + 1 };
                me.write_log(&format!("El motor se cerró: {why}"));
                (me.listener)(&json!({ "ev": "caido", "veces": fails, "texto": why, "final": fails >= 4 }));
                if fails >= 4 {
                    break;
                }
                std::thread::sleep(Duration::from_millis(400 * fails));
            }
        });
        m
    }
    fn command(&self) -> Command {
        let mut c = Command::new(&self.places.exe);
        let plain = |p: &PathBuf| p.to_string_lossy().replace('\\', "/");
        c.arg(plain(&self.places.root)).arg(plain(&self.places.config));
        c.current_dir(self.places.exe.parent().unwrap_or(&self.places.root));
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            c.creation_flags(0x0800_0000 | 0x0000_0020); // sin consola y con prioridad normal
        }
        #[cfg(not(windows))]
        {
            // Las bibliotecas de FFmpeg van junto al motor.
            let lib = self.places.root.join("lib");
            let old = std::env::var("LD_LIBRARY_PATH").unwrap_or_default();
            c.env("LD_LIBRARY_PATH", if old.is_empty() { lib.display().to_string() } else { format!("{}:{old}", lib.display()) });
        }
        c.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::null());
        c
    }
    /// Vive mientras viva el proceso. Devuelve por qué terminó.
    fn live(&self) -> String {
        self.tarjeta.store(false, Relaxed);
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
                Some("registro") => self.write_log(v["texto"].as_str().unwrap_or("")),
                Some(_) => (self.listener)(&v),
            }
        }
        let status = self.child.lock().unwrap().take().and_then(|mut c| c.wait().ok());
        self.tarjeta.store(status.is_some_and(|s| s.code() == Some(CARD_LOST)), Relaxed);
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
