//! Uso de la tarjeta gráfica, para el panel de rendimiento. Solo se mide mientras ese panel está a la vista.
use serde_json::{json, Value};
use std::collections::{HashMap, HashSet};

/// Si Windows tiene encendida la programación de GPU por hardware. En algunos equipos entrega la pantalla a tirones.
pub fn programada() -> bool {
    #[cfg(windows)]
    {
        use windows::core::w;
        use windows::Win32::System::Registry::{RegGetValueW, HKEY_LOCAL_MACHINE, RRF_RT_REG_DWORD};
        let (mut v, mut n) = (0u32, 4u32);
        let r = unsafe { RegGetValueW(HKEY_LOCAL_MACHINE, w!("SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers"), w!("HwSchMode"), RRF_RT_REG_DWORD, None, Some(&mut v as *mut u32 as _), Some(&mut n)) };
        r.is_ok() && v == 2
    }
    #[cfg(not(windows))]
    false
}
/// Uso, memoria y temperatura de la tarjeta que más trabaja, para el registro de cada grabación.
/// Pregunta directo al sistema: los contadores de Windows que usa `medir` le quitan imágenes al juego.
/// `total` y `video` van en %, `vram` en MB y `temp` en °C. Sirve con cualquier marca.
#[cfg(windows)]
pub fn ligero() -> Value {
    use std::sync::Mutex;
    use std::time::Instant;
    use windows::Wdk::Graphics::Direct3D::*;
    static ANTES: Mutex<Option<(Instant, HashMap<(i32, u32, u32), i64>)>> = Mutex::new(None);
    let mut antes = ANTES.lock().unwrap();
    let (ahora, mut nuevo, mut todas) = (Instant::now(), HashMap::new(), vec![]);
    let pasado = antes.as_ref().map(|a| ahora.duration_since(a.0).as_nanos() as f64 / 100.0).filter(|t| *t > 0.0);
    unsafe {
        let mut lista = [D3DKMT_ADAPTERINFO::default(); 16];
        let mut e = D3DKMT_ENUMADAPTERS2 { NumAdapters: 16, pAdapters: lista.as_mut_ptr() };
        if D3DKMTEnumAdapters2(&mut e).is_err() {
            return Value::Null;
        }
        for a in &lista[..(e.NumAdapters as usize).min(16)] {
            let luid = (a.AdapterLuid.HighPart, a.AdapterLuid.LowPart);
            let preguntar = |tipo, que| {
                let mut q = D3DKMT_QUERYSTATISTICS { Type: tipo, AdapterLuid: a.AdapterLuid, Anonymous: que, ..std::mem::zeroed() };
                // El sistema escribe la respuesta en la misma estructura.
                let p: *mut D3DKMT_QUERYSTATISTICS = &mut q;
                D3DKMTQueryStatistics(p).is_ok().then(|| p.read_volatile().QueryResult)
            };
            let detalle = |tipo, p: *mut std::ffi::c_void, n: usize| D3DKMTQueryAdapterInfo(&mut D3DKMT_QUERYADAPTERINFO { hAdapter: a.hAdapter, Type: tipo, pPrivateDriverData: p, PrivateDriverDataSize: n as u32 }).is_ok();
            if let Some(info) = preguntar(D3DKMT_QUERYSTATISTICS_ADAPTER, std::mem::zeroed()).map(|r| r.AdapterInformation) {
                let (mut total, mut video, mut vram) = (0.0f64, 0.0f64, 0u64);
                for i in 0..info.NodeCount.min(64) {
                    let mut m = D3DKMT_NODEMETADATA { NodeOrdinalAndAdapterIndex: i, ..std::mem::zeroed() };
                    if !detalle(KMTQAITYPE_NODEMETADATA, &mut m as *mut _ as _, std::mem::size_of_val(&m)) {
                        continue;
                    }
                    let clase = m.NodeData.EngineType;
                    if clase != DXGK_ENGINE_TYPE_3D && clase != DXGK_ENGINE_TYPE_VIDEO_ENCODE {
                        continue;
                    }
                    let Some(r) = preguntar(D3DKMT_QUERYSTATISTICS_NODE, D3DKMT_QUERYSTATISTICS_0 { QueryNode: D3DKMT_QUERYSTATISTICS_QUERY_NODE { NodeId: i } }) else { continue };
                    let t = r.NodeInformation.GlobalInformation.RunningTime;
                    nuevo.insert((luid.0, luid.1, i), t);
                    let era = antes.as_ref().and_then(|x| x.1.get(&(luid.0, luid.1, i)));
                    if let (Some(era), Some(dt)) = (era, pasado) {
                        let uso = ((t - era) as f64 / dt * 100.0).clamp(0.0, 100.0);
                        let cual = if clase == DXGK_ENGINE_TYPE_3D { &mut total } else { &mut video };
                        *cual = cual.max(uso);
                    }
                }
                for i in 0..info.NbSegments.min(32) {
                    let r = preguntar(D3DKMT_QUERYSTATISTICS_SEGMENT, D3DKMT_QUERYSTATISTICS_0 { QuerySegment: D3DKMT_QUERYSTATISTICS_QUERY_SEGMENT { SegmentId: i } });
                    vram += r.map(|r| r.SegmentInformation).filter(|x| x.Aperture == 0).map_or(0, |x| x.BytesResident);
                }
                let mut d = D3DKMT_ADAPTER_PERFDATA::default();
                let hay = detalle(KMTQAITYPE_ADAPTERPERFDATA, &mut d as *mut _ as _, std::mem::size_of_val(&d)) && (1..1500).contains(&d.Temperature);
                todas.push((total, json!({ "total": pasado.map(|_| total), "video": pasado.map(|_| video), "vram": vram as f64 / 1048576.0, "temp": hay.then(|| d.Temperature as f64 / 10.0) })));
            }
            let _ = D3DKMTCloseAdapter(&D3DKMT_CLOSEADAPTER { hAdapter: a.hAdapter });
        }
    }
    *antes = Some((ahora, nuevo));
    // Con dos tarjetas cuenta la que más trabaja; si empatan, la que informa su temperatura.
    todas.into_iter().max_by(|a, b| (a.0, a.1["temp"].as_f64().unwrap_or(0.0)).partial_cmp(&(b.0, b.1["temp"].as_f64().unwrap_or(0.0))).unwrap()).map_or(Value::Null, |x| x.1)
}
#[cfg(not(windows))]
pub fn ligero() -> Value {
    medir(&HashSet::new())
}
/// `total` y `app` van en %, `video` es el codificador y las memorias en MB. Lo que el equipo no informa queda vacío.
#[cfg(windows)]
pub fn medir(propios: &HashSet<u32>) -> Value {
    use std::sync::Mutex;
    use windows::core::w;
    use windows::Win32::System::Performance::*;
    static Q: Mutex<Option<(isize, [isize; 3])>> = Mutex::new(None);
    let mut q = Q.lock().unwrap();
    let nueva = q.is_none();
    if nueva {
        let (mut query, mut c) = (0, [0; 3]);
        unsafe {
            if PdhOpenQueryW(None, 0, &mut query) != 0 {
                return Value::Null;
            }
            // Los mismos contadores que usa el Administrador de tareas. Sirven con NVIDIA, AMD e Intel.
            for (i, n) in [w!("\\GPU Engine(*)\\Utilization Percentage"), w!("\\GPU Process Memory(*)\\Dedicated Usage"), w!("\\GPU Adapter Memory(*)\\Dedicated Usage")].into_iter().enumerate() {
                PdhAddEnglishCounterW(query, n, 0, &mut c[i]);
            }
        }
        *q = Some((query, c));
    }
    let (query, c) = q.unwrap();
    unsafe { PdhCollectQueryData(query) };
    // El porcentaje compara dos medidas: la primera vez todavía no hay.
    if nueva {
        return Value::Null;
    }
    let leer = |c: isize| -> Vec<(String, f64)> {
        let (mut bytes, mut n) = (0, 0);
        unsafe {
            if c == 0 || PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &mut bytes, &mut n, None) != PDH_MORE_DATA {
                return vec![];
            }
            // u64 para que quede alineado.
            let mut buf = vec![0u64; bytes as usize / 8 + 1];
            let p = buf.as_mut_ptr() as *mut PDH_FMT_COUNTERVALUE_ITEM_W;
            if PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &mut bytes, &mut n, Some(p)) != 0 {
                return vec![];
            }
            std::slice::from_raw_parts(p, n as usize).iter().filter(|i| i.FmtValue.CStatus == 0).map(|i| (i.szName.to_string().unwrap_or_default(), i.FmtValue.Anonymous.doubleValue)).collect()
        }
    };
    let mut v = sumar(&leer(c[0]), &leer(c[1]), &leer(c[2]), propios);
    if v.is_object() {
        v["temp"] = ligero()["temp"].take();
    }
    v
}
#[cfg_attr(not(windows), allow(dead_code))]
fn sumar(motores: &[(String, f64)], procesos: &[(String, f64)], tarjetas: &[(String, f64)], propios: &HashSet<u32>) -> Value {
    let mio = |n: &str| n.strip_prefix("pid_").and_then(|x| x.split('_').next()).and_then(|x| x.parse().ok()).is_some_and(|p: u32| propios.contains(&p));
    // Cada motor de la tarjeta suma lo de todos los programas; el uso es el del más ocupado.
    let mayor = |tipo: &str, solo: bool| {
        let mut m: HashMap<&str, f64> = HashMap::new();
        for (n, v) in motores.iter().filter(|(n, _)| n.contains(tipo) && (!solo || mio(n))) {
            *m.entry(n.split_once("_luid_").map_or(n.as_str(), |x| x.1)).or_default() += v;
        }
        m.into_values().fold(0.0, f64::max).min(100.0)
    };
    let mb = |l: &[(String, f64)], solo: bool| l.iter().filter(|(n, _)| !solo || mio(n)).map(|x| x.1).sum::<f64>() / 1048576.0;
    if motores.is_empty() {
        return Value::Null;
    }
    json!({ "total": mayor("engtype_3D", false), "app": mayor("engtype_3D", true), "video": mayor("engtype_VideoEncode", false), "vram": mb(tarjetas, false), "vram_app": mb(procesos, true) })
}
#[cfg(not(windows))]
pub fn medir(_: &HashSet<u32>) -> Value {
    // AMD e Intel lo dejan en archivos del sistema; NVIDIA, en su propio programa.
    for c in std::fs::read_dir("/sys/class/drm").into_iter().flatten().flatten() {
        let n = |f: &str| std::fs::read_to_string(c.path().join("device").join(f)).ok()?.trim().parse::<f64>().ok();
        if let Some(total) = n("gpu_busy_percent") {
            let temp = std::fs::read_dir(c.path().join("device/hwmon")).into_iter().flatten().flatten().find_map(|h| std::fs::read_to_string(h.path().join("temp1_input")).ok()?.trim().parse::<f64>().ok());
            return json!({ "total": total, "vram": n("mem_info_vram_used").map(|b| b / 1048576.0), "temp": temp.map(|t| t / 1000.0) });
        }
    }
    let o = std::process::Command::new("nvidia-smi").args(["--query-gpu=utilization.gpu,memory.used,utilization.encoder,temperature.gpu", "--format=csv,noheader,nounits"]).output();
    let v: Vec<Option<f64>> = o.ok().map(|o| String::from_utf8_lossy(&o.stdout).lines().next().unwrap_or("").split(',').map(|x| x.trim().parse().ok()).collect()).unwrap_or_default();
    match v[..] {
        [total, vram, video, temp] => json!({ "total": total, "vram": vram, "video": video, "temp": temp }),
        _ => Value::Null,
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn suma_por_motor_y_por_programa() {
        let l = |v: &[(&str, f64)]| v.iter().map(|(n, x)| (n.to_string(), *x)).collect::<Vec<_>>();
        let m = l(&[("pid_7_luid_0x0_0x1_phys_0_eng_0_engtype_3D", 10.0), ("pid_9_luid_0x0_0x1_phys_0_eng_0_engtype_3D", 50.0), ("pid_7_luid_0x0_0x2_phys_0_eng_0_engtype_3D", 4.0), ("pid_7_luid_0x0_0x1_phys_0_eng_5_engtype_VideoEncode", 9.0)]);
        let mb = 1048576.0;
        let v = super::sumar(&m, &l(&[("pid_7_luid_0x0_0x1_phys_0", 80.0 * mb), ("pid_77_luid_0x0_0x1_phys_0", 500.0 * mb)]), &l(&[("luid_0x0_0x1_phys_0", 900.0 * mb)]), &[7].into());
        assert_eq!([&v["total"], &v["app"], &v["video"], &v["vram"], &v["vram_app"]].map(|x| x.as_f64().unwrap()), [60.0, 10.0, 9.0, 900.0, 80.0]);
        assert!(super::sumar(&[], &[], &[], &[7].into()).is_null());
    }
}
