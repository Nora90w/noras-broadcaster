//! Elige codificador y sus opciones, convierte grabaciones y guarda fotos.
use serde_json::{json, Map, Value};
use std::path::Path;
use std::process::{Command, Stdio};

/// Con qué se comprime una grabación o una repetición. `Directo` comparte el video ya comprimido y no gasta más.
#[derive(Clone, Copy, PartialEq)]
pub enum Calidad {
    Directo,
    Qp(i64),
    Kbps(f64),
    /// Para la repetición sola: kbps de media que suben cuando la imagen se mueve mucho. Todo queda en la RAM, así que pesa menos que con QP.
    Ligera(f64),
}
impl Calidad {
    /// `puntos`: millones de puntos por segundo del lienzo. En 1080p60 da 28 Mbps: con menos, los clips de Fortnite pierden nitidez (docs/PRUEBAS.md).
    pub fn ligera(puntos: f64) -> Self {
        Calidad::Ligera((puntos * 225.0).clamp(8_000.0, 80_000.0).round())
    }
}
/// Primero los de la tarjeta gráfica, que casi no gastan procesador.
fn orden(codec: &str) -> &'static [&'static str] {
    match codec {
        "hevc" => &["obs_nvenc_hevc_tex", "h265_texture_amf", "obs_qsv11_hevc", "hevc_ffmpeg_vaapi_tex", "hevc_ffmpeg_vaapi"],
        "av1" => &["obs_nvenc_av1_tex", "av1_texture_amf", "obs_qsv11_av1", "av1_ffmpeg_vaapi_tex", "av1_ffmpeg_vaapi", "ffmpeg_svt_av1"],
        _ => &["obs_nvenc_h264_tex", "h264_texture_amf", "obs_qsv11_v2", "ffmpeg_vaapi_tex", "ffmpeg_vaapi", "obs_x264"],
    }
}
/// Orden de video para el motor: el que eligió la persona y después todos los que hay, del que menos gasta al que más.
/// Al final va siempre x264, que funciona en cualquier procesador: mejor transmitir en H.264 que no transmitir.
/// `puntos`: cuántos millones de puntos por segundo se comprimen, sumando los lienzos.
pub fn video(salida: &Value, tipos: &Value, aparte: Calidad, puntos: f64) -> Value {
    let codec = salida["codec"].as_str().unwrap_or("h264");
    let pedido = salida["codificador"].as_str().filter(|x| !x.is_empty() && *x != "auto");
    let hay = |t: &str| tipos["codificadores"].as_array().into_iter().flatten().any(|c| c["tipo"] == t);
    let mut lista: Vec<&str> = pedido.into_iter().collect();
    for t in orden(codec).iter().copied().chain(["obs_x264"]).filter(|t| hay(t)) {
        if !lista.contains(&t) {
            lista.push(t);
        }
    }
    let kbps = salida["bitrate"].as_f64().unwrap_or(6000.0);
    let calidad = salida["calidad"].as_str().unwrap_or("equilibrado");
    let mut por_tipo = Map::new();
    for t in &lista {
        let clave = salida["clave_seg"].as_f64().unwrap_or(2.0);
        let mut a = ajustes(t, if let Calidad::Kbps(k) | Calidad::Ligera(k) = aparte { k } else { kbps }, calidad, clave);
        // Lo que la persona cambió a mano en las opciones avanzadas del directo manda, pero solo en el directo.
        if let (Calidad::Directo, Some(a), Some(b)) = (aparte, a.as_object_mut(), salida["avanzado"][*t].as_object()) {
            a.extend(b.clone());
        }
        if aparte != Calidad::Directo && t.starts_with("obs_nvenc") {
            // p5 se ve un poco mejor y pesa 5 % menos que p2 con el mismo QP. No le quita cuadros al juego, pero ocupa más
            // el codificador de la tarjeta: con 1080p60 usa la cuarta parte. Con más
            // fps o lienzos se baja, para que también alcance para el directo y la repetición.
            a["preset"] = (if puntos <= 130.0 { "p5" } else if puntos <= 390.0 { "p4" } else if puntos <= 1100.0 { "p2" } else { "p1" }).into();
            a["bf"] = 2.into();
        }
        if let Calidad::Ligera(k) = aparte {
            a["rate_control"] = "VBR".into();
            a["max_bitrate"] = (k * 1.5).round().into();
            if t.starts_with("obs_nvenc") {
                // Ocupa menos de la mitad que p5: la tarjeta ya va con el directo y el juego.
                a["preset"] = (if puntos <= 1100.0 { "p2" } else { "p1" }).into();
            }
        }
        if let Calidad::Qp(q) = aparte {
            let (modo, clave) = if *t == "obs_x264" { ("CRF", "crf") } else if t.contains("vaapi") { ("CQP", "qp") } else { ("CQP", "cqp") };
            // En AV1 la escala llega a 63 en vez de 51.
            let q = if codec == "av1" { (q as f64 * 63.0 / 51.0).round() as i64 } else { q };
            a["rate_control"] = modo.into();
            a[clave] = q.into();
        }
        por_tipo.insert(t.to_string(), a);
    }
    json!({ "tipo": lista.join(","), "por_tipo": por_tipo })
}
fn ajustes(tipo: &str, kbps: f64, calidad: &str, clave: f64) -> Value {
    let nivel = ["minimo", "equilibrado", "maxima"].iter().position(|x| *x == calidad).unwrap_or(1);
    let kbps = kbps.round() as i64;
    let mut a = json!({ "rate_control": "CBR", "bitrate": kbps, "keyint_sec": clave });
    let mut mas = |v: Value| a.as_object_mut().unwrap().extend(v.as_object().unwrap().clone());
    if tipo.starts_with("obs_nvenc") {
        mas(json!({ "preset": (["p1", "p3", "p5"][nivel]), "tune": "hq", "multipass": (["disabled", "disabled", "qres"][nivel]), "bf": ([0, 2, 2][nivel]), "lookahead": false, "adaptive_quantization": nivel > 0 }));
    } else if tipo.contains("texture_amf") {
        mas(json!({ "preset": (["speed", "balanced", "quality"][nivel]) }));
    } else if tipo.starts_with("obs_qsv") {
        mas(json!({ "target_usage": (["TU7", "TU4", "TU2"][nivel]) }));
    } else if tipo == "obs_x264" {
        mas(json!({ "preset": (["ultrafast", "superfast", "veryfast"][nivel]) }));
    } else if tipo.contains("svt") {
        mas(json!({ "preset": ([12, 10, 8][nivel]) }));
    }
    a
}
/// `propio`: los ajustes de sonido de la grabación; vacío en un directo, que siempre va en AAC.
pub fn sonido(salida: &Value, propio: &Value, formato: &str, pistas: u32) -> Value {
    // MOV, FLV y TS no guardan Opus de forma que los demás programas lo abran.
    let opus = propio["audio_tipo"] == "opus" && ["mkv", "mp4"].contains(&formato);
    let kbps = propio["audio"].as_f64().filter(|k| *k > 0.0).or(salida["audio"].as_f64()).unwrap_or(160.0);
    json!({ "tipo": if opus { "ffmpeg_opus" } else { "ffmpeg_aac" }, "bitrate": kbps, "pistas": pistas })
}

/// Opciones de FFmpeg para cada formato que se crea al terminar.
fn opciones(f: &str) -> Option<&'static [&'static str]> {
    Some(match f {
        "avi" => &["-c:v", "copy", "-bsf:v", "h264_mp4toannexb", "-c:a", "libmp3lame", "-b:a", "192k"],
        // AVI no sabe guardar HEVC ni AV1: ahí se vuelve a comprimir.
        "avi-otro" => &["-c:v", "mpeg4", "-q:v", "3", "-c:a", "libmp3lame", "-b:a", "192k"],
        "webm" => &["-c:v", "libvpx-vp9", "-deadline", "realtime", "-cpu-used", "8", "-row-mt", "1", "-crf", "32", "-b:v", "0", "-c:a", "libopus", "-b:a", "128k"],
        "gif" => &["-t", "20", "-an", "-vf", "fps=12,scale=480:-2:flags=bilinear,split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer"],
        "mp3" => &["-vn", "-c:a", "libmp3lame", "-b:a", "192k"],
        "m4a" => &["-vn", "-c:a", "copy"],
        "wav" => &["-vn", "-c:a", "pcm_s16le"],
        "flac" => &["-vn", "-c:a", "flac"],
        "opus" => &["-vn", "-c:a", "libopus", "-b:a", "128k"],
        // Solo cambia el envoltorio: no pierde calidad y tarda segundos.
        "mp4" | "mov" => &["-map", "0", "-c", "copy", "-movflags", "+faststart"],
        "mkv" | "ts" => &["-map", "0", "-c", "copy"],
        // FLV solo admite una pista de sonido.
        "flv" => &["-map", "0:v:0", "-map", "0:a:0?", "-c", "copy"],
        _ => return None,
    })
}
pub fn convertir(ffmpeg: &Path, archivo: &Path, formato: &str) -> Result<String, String> {
    let o = opciones(formato).ok_or("No conozco ese formato.")?;
    let mut to = archivo.with_extension(formato);
    if to == archivo || to.exists() {
        let stem = archivo.file_stem().unwrap_or_default().to_string_lossy().into_owned();
        to = archivo.with_file_name(format!("{stem} convertido {}.{formato}", chrono::Local::now().format("%H-%M-%S")));
    }
    let probar = |o: &[&str]| -> Result<std::process::Output, String> {
        let mut c = Command::new(ffmpeg);
        c.args(["-nostdin", "-v", "error", "-y", "-i"]).arg(archivo).args(o).arg(&to).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::piped());
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            c.creation_flags(0x0800_0000 | 0x0000_4000); // sin consola y con prioridad baja
        }
        #[cfg(not(windows))]
        if let Some(dir) = ffmpeg.parent().and_then(|p| p.parent()) {
            c.env("LD_LIBRARY_PATH", dir.join("lib"));
        }
        c.output().map_err(|e| format!("No pude abrir el conversor ({e})."))
    };
    let mut r = probar(o)?;
    if !r.status.success() && formato == "avi" {
        r = probar(opciones("avi-otro").unwrap())?;
    }
    if !r.status.success() {
        let _ = std::fs::remove_file(&to);
        let e = String::from_utf8_lossy(&r.stderr);
        return Err(format!("No pude crear el {formato}: {}", e.lines().last().unwrap_or("error desconocido")));
    }
    Ok(to.to_string_lossy().into_owned())
}

pub fn png(archivo: &str, w: u32, h: u32, mut bgra: Vec<u8>) -> Result<(), String> {
    if bgra.len() != (w * h * 4) as usize {
        return Err("La foto llegó incompleta.".into());
    }
    let mut rgb = Vec::with_capacity((w * h * 3) as usize);
    bgra.chunks_exact_mut(4).for_each(|p| rgb.extend([p[2], p[1], p[0]]));
    let f = std::fs::File::create(archivo).map_err(|e| e.to_string())?;
    let mut e = png::Encoder::new(std::io::BufWriter::new(f), w, h);
    e.set_color(png::ColorType::Rgb);
    e.set_compression(png::Compression::Fast);
    e.write_header().and_then(|mut x| x.write_image_data(&rgb)).map_err(|e| e.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn elige_lo_que_menos_gasta() {
        let t = json!({ "codificadores": [{ "tipo": "obs_x264" }, { "tipo": "obs_nvenc_h264_tex" }, { "tipo": "obs_qsv11_v2" }] });
        let v = video(&json!({ "bitrate": 4500, "calidad": "minimo", "avanzado": { "obs_x264": { "preset": "medium" } } }), &t, Calidad::Directo, 124.0);
        assert_eq!(v["tipo"], "obs_nvenc_h264_tex,obs_qsv11_v2,obs_x264");
        assert_eq!((&v["por_tipo"]["obs_nvenc_h264_tex"]["bitrate"], &v["por_tipo"]["obs_x264"]["preset"]), (&json!(4500), &json!("medium")));
        // Si el elegido falla o el equipo no tiene tarjeta para HEVC, queda x264.
        assert_eq!(video(&json!({ "codificador": "obs_qsv11_v2" }), &t, Calidad::Directo, 124.0)["tipo"], "obs_qsv11_v2,obs_nvenc_h264_tex,obs_x264");
        assert_eq!(video(&json!({ "codec": "hevc" }), &t, Calidad::Directo, 124.0)["tipo"], "obs_x264");
        assert_eq!(video(&json!({ "codificador": "obs_x264" }), &t, Calidad::Qp(20), 124.0)["por_tipo"]["obs_x264"]["rate_control"], "CRF");
        let q = video(&json!({ "avanzado": { "obs_nvenc_h264_tex": { "rate_control": "VBR", "preset": "p4" } } }), &t, Calidad::Qp(16), 124.0);
        let q = &q["por_tipo"]["obs_nvenc_h264_tex"];
        assert_eq!((&q["rate_control"], &q["cqp"], &q["preset"]), (&json!("CQP"), &json!(16), &json!("p5")));
        let k = video(&json!({ "bitrate": 6000 }), &t, Calidad::Kbps(30000.0), 600.0);
        let k = &k["por_tipo"]["obs_nvenc_h264_tex"];
        assert_eq!((&k["rate_control"], &k["bitrate"], &k["preset"]), (&json!("CBR"), &json!(30000), &json!("p2")));
        let l = video(&json!({ "bitrate": 6000 }), &t, Calidad::ligera(1920.0 * 1080.0 * 60.0 / 1e6), 124.0);
        let l = &l["por_tipo"]["obs_nvenc_h264_tex"];
        assert_eq!((&l["rate_control"], &l["bitrate"], &l["max_bitrate"], &l["preset"]), (&json!("VBR"), &json!(27994), &json!(41991.0), &json!("p2")));
        assert_eq!(sonido(&json!({ "audio": 160 }), &json!({ "audio_tipo": "opus", "audio": 256 }), "mkv", 3), json!({ "tipo": "ffmpeg_opus", "bitrate": 256.0, "pistas": 3 }));
        assert_eq!(sonido(&json!({ "audio": 160 }), &json!({ "audio_tipo": "opus" }), "ts", 1)["tipo"], "ffmpeg_aac");
        assert_eq!(video(&json!({ "codec": "av1" }), &t, Calidad::Directo, 124.0)["tipo"], "obs_x264");
    }
}
