//! Lo que gastan la app y el equipo, y el registro de cada grabación o directo.
use crate::estudio::Estudio;
use crate::{grafica, store};
use serde_json::{json, Value};
use std::collections::{HashMap, HashSet};
use std::io::Write;
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

/// Un proceso de la app: tiempo de procesador gastado, en segundos, y memoria en bytes.
struct Uso {
    motor: bool,
    web: bool,
    segundos: f64,
    memoria: u64,
}
/// Los procesos de la app. En Windows salen de la lista del sistema, sin abrir ninguno: a los juegos con antitrampas no se les pide nada.
/// La memoria es la propia que está en uso, la misma que muestra el Administrador de tareas.
#[cfg(windows)]
fn propios() -> HashMap<u32, Uso> {
    #[link(name = "ntdll")]
    extern "system" {
        fn NtQuerySystemInformation(clase: u32, datos: *mut u64, largo: u32, usado: *mut u32) -> i32;
    }
    let (mut b, mut n) = (vec![0u64; 1 << 16], 0u32);
    // 5: los procesos. Si no cabe, dice cuánto falta.
    while unsafe { NtQuerySystemInformation(5, b.as_mut_ptr(), (b.len() * 8) as u32, &mut n) } != 0 {
        if b.len() > 1 << 22 {
            return HashMap::new();
        }
        b.resize((n as usize / 8 + 8192).max(b.len() * 2), 0);
    }
    let (mut todos, mut usos, mut en) = (HashMap::new(), HashMap::new(), 0usize);
    loop {
        let dato = |k: usize| b[(en + k) / 8];
        let (pid, padre) = (dato(80) as u32, dato(88) as u32);
        let (largo, letras) = ((dato(56) & 0xffff) as usize / 2, dato(64) as *const u16);
        let nombre = if letras.is_null() { String::new() } else { String::from_utf16_lossy(unsafe { std::slice::from_raw_parts(letras, largo) }) };
        usos.insert(pid, Uso { motor: es_motor(&nombre), web: es_web(&nombre), segundos: (dato(40) + dato(48)) as f64 / 1e7, memoria: dato(8) });
        todos.insert(pid, (padre, nombre));
        match dato(0) as u32 as usize {
            0 => break,
            x => en += x,
        }
    }
    let f = familia(&todos, std::process::id());
    usos.retain(|p, _| f.contains(p));
    usos
}
#[cfg(not(windows))]
fn propios() -> HashMap<u32, Uso> {
    let leer = |pid: u32, f: &str| std::fs::read_to_string(format!("/proc/{pid}/{f}")).ok();
    let mut todos = HashMap::new();
    for e in std::fs::read_dir("/proc").into_iter().flatten().flatten() {
        let Some(pid) = e.file_name().to_str().and_then(|x| x.parse::<u32>().ok()) else { continue };
        // El nombre va entre paréntesis y puede llevar espacios.
        let Some(t) = leer(pid, "stat") else { continue };
        let (Some(i), Some(f)) = (t.find('('), t.rfind(')')) else { continue };
        let resto: Vec<&str> = t[f + 1..].split_whitespace().collect();
        let n = |i: usize| resto.get(i).and_then(|x| x.parse::<u64>().ok()).unwrap_or(0);
        todos.insert(pid, (n(1) as u32, t[i + 1..f].to_string(), (n(11) + n(12)) as f64 / 100.0));
    }
    let padres = todos.iter().map(|(p, x)| (*p, (x.0, x.1.clone()))).collect();
    familia(&padres, std::process::id())
        .into_iter()
        .map(|pid| {
            let t = leer(pid, "smaps_rollup").unwrap_or_default();
            let kb: u64 = t.lines().filter(|l| l.starts_with("Private_")).filter_map(|l| l.split_whitespace().nth(1)?.parse::<u64>().ok()).sum();
            (pid, Uso { motor: es_motor(&todos[&pid].1), web: es_web(&todos[&pid].1), segundos: todos[&pid].2, memoria: kb * 1024 })
        })
        .collect()
}
fn es_motor(nombre: &str) -> bool {
    nombre.starts_with("nora-motor") || nombre.starts_with("nora-nucleo")
}
/// Las páginas: los adornos web y el chat de TikTok o YouTube.
fn es_web(nombre: &str) -> bool {
    nombre.starts_with("msedgewebview2") || nombre.starts_with("WebKit")
}
/// La app y todo lo que abrió: la ventana, el motor y las partes del navegador.
fn familia(todos: &HashMap<u32, (u32, String)>, yo: u32) -> HashSet<u32> {
    let mut f = HashSet::from([yo]);
    loop {
        let antes = f.len();
        f.extend(todos.iter().filter(|(_, x)| f.contains(&x.0)).map(|x| *x.0).collect::<Vec<_>>());
        if f.len() == antes {
            break;
        }
    }
    f.retain(|p| todos.contains_key(p));
    f
}

struct Medidor {
    sistema: sysinfo::System,
    antes: Option<(Instant, HashMap<u32, f64>)>,
}
impl Medidor {
    fn nuevo() -> Self {
        use sysinfo::{MemoryRefreshKind, RefreshKind, System};
        Medidor { sistema: System::new_with_specifics(RefreshKind::nothing().with_memory(MemoryRefreshKind::everything())), antes: None }
    }
    /// El motor informa lo suyo aparte, así que aquí no se suma.
    fn medir(&mut self) -> (Value, HashSet<u32>) {
        self.sistema.refresh_cpu_usage();
        self.sistema.refresh_memory();
        let (p, ahora) = (propios(), Instant::now());
        let nucleos = self.sistema.cpus().len().max(1) as f64;
        let sumar = |cual: fn(&Uso) -> bool| {
            let cuales = || p.iter().filter(|x| cual(x.1));
            let cpu = self.antes.as_ref().map_or(0.0, |(t, a)| {
                let gastado: f64 = cuales().filter_map(|(pid, u)| Some((u.segundos - a.get(pid)?).max(0.0))).sum();
                gastado / ahora.duration_since(*t).as_secs_f64().max(0.001) / nucleos * 100.0
            });
            (cpu, cuales().map(|x| x.1.memoria).sum::<u64>() as f64 / 1048576.0)
        };
        let ((cpu, ram), (cpu_web, ram_web)) = (sumar(|u| !u.motor), sumar(|u| u.web));
        self.antes = Some((ahora, p.iter().map(|(k, u)| (*k, u.segundos)).collect()));
        let s = &self.sistema;
        (json!({ "cpu_app": cpu, "ram_app": ram, "cpu_web": cpu_web, "ram_web": ram_web, "cpu": s.global_cpu_usage(), "ram": s.used_memory() as f64 / 1048576.0, "ram_total": s.total_memory() as f64 / 1048576.0 }), p.into_keys().collect())
    }
}

/// Para el panel Consumo.
pub fn equipo(carpeta: &str) -> Value {
    static M: Mutex<Option<Medidor>> = Mutex::new(None);
    let (mut v, propios) = M.lock().unwrap().get_or_insert_with(Medidor::nuevo).medir();
    let discos = sysinfo::Disks::new_with_refreshed_list();
    let libre = discos.iter().filter(|d| std::path::Path::new(carpeta).starts_with(d.mount_point())).max_by_key(|d| d.mount_point().as_os_str().len()).map(|d| d.available_space());
    v["libre_gb"] = json!(libre.map(|f| f as f64 / 1e9));
    v["grafica"] = grafica::medir(&propios);
    v["ultimo"] = ULTIMO.lock().unwrap().clone();
    v
}

// ---- Registro de cada grabación o directo
/// Resumen del último registro, para mostrarlo en el panel.
static ULTIMO: Mutex<Value> = Mutex::new(Value::Null);
const CADA: Duration = Duration::from_secs(5);
const GUARDA: usize = 40;
const COLUMNAS: [&str; 21] = ["segundo", "grafica_c", "grafica_%", "codificador_%", "vram_mb", "procesador_%", "ram_equipo_mb", "app_procesador_%", "app_ram_mb", "fps", "ms", "cuadros", "atrasados", "saltados", "motor_procesador_%", "motor_ram_mb", "web_procesador_%", "web_ram_mb", "kbps", "perdidos", "congestion_%"];

/// Anota el consumo mientras se graba o se transmite. Uno solo a la vez: un directo con grabación es un mismo registro.
pub fn anotar(e: Arc<Estudio>) {
    static CORRE: AtomicBool = AtomicBool::new(false);
    if CORRE.swap(true, Relaxed) {
        return;
    }
    std::thread::spawn(move || {
        if let Err(x) = registrar(&e) {
            eprintln!("No pude guardar el registro de consumo: {x}");
        }
        CORRE.store(false, Relaxed);
    });
}
fn en_uso(e: &Estudio) -> bool {
    e.en_marcha("directo:") || e.en_marcha("grabar:")
}
fn registrar(e: &Arc<Estudio>) -> std::io::Result<()> {
    let carpeta = store::dir().join("consumo");
    std::fs::create_dir_all(&carpeta)?;
    let mut viejos: Vec<_> = std::fs::read_dir(&carpeta)?.flatten().map(|x| x.path()).filter(|p| p.extension().is_some_and(|x| x == "csv")).collect();
    viejos.sort();
    for p in viejos.iter().rev().skip(GUARDA - 1) {
        let _ = std::fs::remove_file(p);
    }
    let clase = if e.en_marcha("directo:") { "directo" } else { "grabacion" };
    let mut f = std::fs::File::create(carpeta.join(format!("{} {clase}.csv", chrono::Local::now().format("%Y-%m-%d %H-%M-%S"))))?;
    writeln!(f, "{}", COLUMNAS.join(","))?;
    let (inicio, mut m, mut filas) = (Instant::now(), Medidor::nuevo(), vec![]);
    m.medir();
    grafica::ligero();
    loop {
        // Se mira seguido si ya terminó, pero se mide cada cinco segundos.
        let hasta = Instant::now() + CADA;
        while Instant::now() < hasta && en_uso(e) {
            std::thread::sleep(Duration::from_millis(500));
        }
        if !en_uso(e) {
            break;
        }
        let (v, _) = m.medir();
        let fila = fila(inicio.elapsed().as_secs_f64(), &v, &grafica::ligero(), &e.datos.lock().unwrap());
        writeln!(f, "{}", fila.iter().map(|x| x.map_or(String::new(), |x| format!("{:.1}", x))).collect::<Vec<_>>().join(","))?;
        filas.push(fila);
    }
    *ULTIMO.lock().unwrap() = resumir(&filas);
    Ok(())
}
type Fila = [Option<f64>; COLUMNAS.len()];
fn fila(seg: f64, equipo: &Value, g: &Value, motor: &Value) -> Fila {
    let suma = |k: &str, j: &str| Some(motor[k].as_f64().unwrap_or(0.0) + equipo[j].as_f64().unwrap_or(0.0));
    let (n, q, d) = (|k: &str| equipo[k].as_f64(), |k: &str| g[k].as_f64(), |k: &str| motor[k].as_f64());
    // Lo que sube, sumando los directos, y el que peor va.
    let red = |k: &'static str| motor["salidas"].as_array().into_iter().flatten().filter(|x| x["salida"].as_str().is_some_and(|x| x.starts_with("directo:"))).filter_map(move |x| x[k].as_f64());
    [Some(seg), q("temp"), q("total"), q("video"), q("vram"), n("cpu"), n("ram"), suma("cpu", "cpu_app"), suma("ram", "ram_app"), d("fps"), d("ms"), d("cuadros"), d("atrasados"), d("saltados"), d("cpu"), d("ram"), n("cpu_web"), n("ram_web"), Some(red("kbps").sum()), Some(red("perdidos").sum()), Some(red("congestion").fold(0.0, f64::max) * 100.0)]
}
/// Lo más alto y lo habitual de un registro.
fn resumir(filas: &[Fila]) -> Value {
    let col = |n: &str| {
        let i = COLUMNAS.iter().position(|c| *c == n).unwrap();
        filas.iter().filter_map(move |f| f[i])
    };
    let max = |n: &str| col(n).reduce(f64::max);
    let media = |n: &str| Some(col(n).count()).filter(|c| *c > 0).map(|c| col(n).sum::<f64>() / c as f64);
    if filas.is_empty() {
        return Value::Null;
    }
    json!({ "temp_max": max("grafica_c"), "temp": media("grafica_c"), "grafica": media("grafica_%"), "cpu": media("app_procesador_%"), "ram": max("app_ram_mb") })
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn junta_a_los_hijos_y_nietos() {
        let t = [(1, 0, "x"), (10, 1, "app"), (11, 10, "nora-nucleo"), (12, 11, "a"), (20, 1, "juego")].map(|(p, q, n)| (p, (q, n.to_string()))).into();
        assert_eq!(familia(&t, 10), HashSet::from([10, 11, 12]));
    }
    #[test]
    fn resume_sin_inventar_temperatura() {
        let m = json!({ "cpu": 2.0, "ram": 200.0, "fps": 60.0 });
        let a = fila(5.0, &json!({ "cpu_app": 1.0, "ram_app": 100.0 }), &json!({ "temp": 60.0, "total": 50.0 }), &m);
        let b = fila(10.0, &json!({ "cpu_app": 3.0, "ram_app": 120.0 }), &json!({ "temp": 70.0, "total": 90.0 }), &m);
        let r = resumir(&[a, b]);
        assert_eq!((&r["temp_max"], &r["temp"], &r["grafica"], &r["cpu"], &r["ram"]), (&json!(70.0), &json!(65.0), &json!(70.0), &json!(4.0), &json!(320.0)));
        let red = json!({ "salidas": [{ "salida": "directo:a", "kbps": 6000, "perdidos": 2, "congestion": 0.5 }, { "salida": "directo:b", "kbps": 4000 }, { "salida": "grabar:h:mkv", "kbps": 40000 }] });
        assert_eq!(fila(5.0, &Value::Null, &Value::Null, &red)[18..], [Some(10_000.0), Some(2.0), Some(50.0)]);
        assert!(resumir(&[fila(5.0, &Value::Null, &Value::Null, &m)])["temp_max"].is_null());
        assert!(resumir(&[]).is_null());
    }
    #[test]
    fn mide_este_proceso() {
        let mut m = Medidor::nuevo();
        let (v, p) = m.medir();
        assert!(p.contains(&std::process::id()) && v["ram_app"].as_f64().unwrap() > 0.5);
    }
}
