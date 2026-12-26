//! Las páginas de ajustes, armadas con las mismas celdas que el panel de edición.
use crate::documento::*;
use crate::estado::{luego, App};
use crate::formas::*;
use crate::idioma::{t, tf};
use crate::menus;
use serde_json::{json, Value};
use std::rc::Rc;

/// Lo que se está haciendo en los ajustes y no se guarda en el documento.
#[derive(Default)]
pub struct Estado {
    /// La prueba de donaciones de la cuenta atrás: cuál, cuánto marca y qué pasó.
    pub donacion: Option<usize>,
    pub probado: Option<f64>,
    pub paso: String,
    pub sube: bool,
    pub clave: String,
    /// Voz que se está descargando y cuánto lleva.
    pub bajando: Option<(String, f64)>,
    voces: Value,
    voces_pedidas: bool,
    programada: Option<bool>,
    registro: String,
    remoto: Value,
    remoto_de: String,
    ver_codigo: bool,
    macro_abierta: String,
    voz: String,
    ultima: String,
    avanzadas: bool,
    /// La página Salida se edita aparte y se aplica con Guardar: lo que había al empezar y cómo quedaría.
    borrador: Option<(Value, Value)>,
}
impl Estado {
    pub fn pedir_voces(&mut self) {
        self.voces_pedidas = false;
    }
}
pub const PAGINAS: [(&str, &str); 11] = [("general", "General"), ("salida", "Salida"), ("video", "Video y lienzos"), ("grabar", "Grabación"), ("sonido", "Sonido"), ("chat", "Chat y bot"), ("macros", "Botones y macros"), ("remoto", "Control remoto"), ("atajos", "Atajos"), ("perfiles", "Perfiles y colecciones"), ("acerca", "Diagnóstico")];
const VIVOS: [&str; 5] = ["mkv", "mp4", "mov", "ts", "flv"];
const DESPUES: [&str; 8] = ["avi", "webm", "gif", "mp3", "m4a", "wav", "flac", "opus"];
const AUDIOS: [f64; 6] = [96., 128., 160., 192., 256., 320.];

/// Cambia un valor dentro de una parte del documento, como «salida» o «grabar».
fn en(parte: &'static str, k: &'static str) -> impl Fn(&mut App, Value) + Clone {
    move |a, v| a.ajuste(|d| d[parte][k] = v)
}
fn interruptores(f: &mut Forma, d: &Value, l: &[(&'static str, &str)]) {
    for (k, n) in l {
        let p = en("interfaz", k);
        f.check(n, d["interfaz"].si(k), move |a, v| p(a, v.into()));
    }
}
/// Lo que se edita en la página Salida.
fn de_salida(d: &Value) -> Value {
    json!({ "salida": d["salida"], "fps": d["fps"], "fps_den": d["fps_den"], "lienzos": d.l("lienzos").iter().map(|l| json!({ "id": l["id"], "w": l["w"], "h": l["h"], "bitrate": l.n("bitrate") })).collect::<Vec<_>>() })
}
/// Cambia el borrador de Salida. El estudio no se entera hasta Guardar.
fn anota(a: &mut App, f: impl FnOnce(&mut Value)) {
    let d = de_salida(&a.doc);
    let b = a.ajustes.borrador.get_or_insert_with(|| (d.clone(), d));
    f(&mut b.1);
    if b.0 == b.1 {
        a.ajustes.borrador = None;
    }
}
/// Lo mismo, cuando el cambio saca al perfil de «Ultra ligero», «Equilibrado» o «Alto rendimiento».
fn a_mano(a: &mut App, f: impl FnOnce(&mut Value)) {
    anota(a, |x| {
        f(x);
        x["salida"]["ritmo"] = "propio".into();
    });
}
/// Fotogramas por segundo escritos a mano. Los de televisión son fracciones: 59,94 es 60000/1001.
fn fraccion(v: f64) -> (f64, f64) {
    [24000., 30000., 60000., 120000.].into_iter().find(|n| (n / 1001.0 - v).abs() < 0.011).map_or((v.round().clamp(1.0, 1000.0), 1.0), |n| (n, 1001.0))
}
pub fn guardar_salida(a: &mut App) {
    let Some((_, mut b)) = a.ajustes.borrador.take() else { return };
    if a.en_marcha("") {
        return a.avisar("Detén la transmisión y la grabación para cambiar esto.", false);
    }
    let k = b["salida"].n("bitrate");
    b["salida"]["bitrate"] = num(if k > 0.0 { k.round().clamp(100.0, 300_000.0) } else { 6000.0 });
    let (fps, den) = (b.n("fps").max(1.0), b.n("fps_den").max(1.0));
    let comun = FPS.iter().any(|x| x.0 == fps && x.1 == den);
    // El tamaño de los lienzos y los fps se pueden deshacer con Ctrl+Z; lo demás no.
    a.cambio(|x| {
        encima(x, json!({ "fps": num(fps), "fps_den": num(den), "fps_tipo": if comun { "comun" } else if den == 1.0 { "entero" } else { "fraccion" } }));
        for l in b.l("lienzos") {
            // El video necesita medidas pares.
            let par = |k: &str| ((l.n(k) / 2.0).round() * 2.0).clamp(64.0, 8192.0);
            let igual = por_id(x.l("lienzos"), l.s("id")).is_none_or(|y| y.n("w") == par("w") && y.n("h") == par("h"));
            if !igual {
                medir_lienzo(x, l.s("id"), 0.0, par("w"), par("h"));
            }
            if let Some(y) = por_id_mut(lista(x, "lienzos"), l.s("id")).filter(|y| y.n("bitrate") != l.n("bitrate")) {
                y["bitrate"] = l["bitrate"].clone();
            }
        }
    });
    a.ajuste(|x| x["salida"] = b["salida"].clone());
    a.formas.olvidar_formularios();
    let l = &a.doc["lienzos"][0];
    let s = tf("Salida guardada: {0} × {1}, {2} fps, {3} kbps.", &[&como_num(l.n("w")), &como_num(l.n("h")), &fps_de(&a.doc), &como_num(a.doc["salida"].n("bitrate"))]);
    a.avisar(s, false);
}
/// Los fps como se leen: 60, 59.94.
fn fps_de(d: &Value) -> String {
    let x = d.n("fps") / d.n("fps_den").max(1.0);
    if x.fract() == 0.0 { como_num(x) } else { format!("{x:.2}") }
}
/// Avisa una vez al salir de Salida sin guardar.
pub fn al_salir(a: &mut App) {
    if a.ajustes.ultima == "salida" && a.pagina != "salida" {
        a.ajustes.ultima = a.pagina.clone();
        if a.ajustes.borrador.is_some() {
            a.avisar_con("No guardaste los cambios de Salida.", false, Some((t("Guardar"), Rc::new(guardar_salida))));
        }
    }
}
pub fn pagina(a: &mut App) -> Forma {
    let mut f = Forma::default();
    let cual = a.pagina.clone();
    let entra = a.ajustes.ultima != cual;
    a.ajustes.ultima = cual.clone();
    let marcha = a.en_marcha("");
    if marcha {
        f.nota("Algunos ajustes se bloquean mientras transmites o grabas.");
    }
    let d = a.doc.clone();
    match cual.as_str() {
        "general" => general(a, &mut f, &d),
        "salida" => salida(a, &mut f, &d, marcha),
        "video" => video(&mut f, &d, marcha),
        "grabar" => grabar(&mut f, &d, marcha),
        "sonido" => {
            f.titulo("Sonido");
            let mut l = fijas(&[("default", "El predeterminado")]);
            l.extend(a.tipos.l("altavoces").iter().map(|x| (x.s("dispositivo").into(), x.s("nombre").into())));
            f.campo("Dónde escuchas lo que monitoreas", desplegable(d["monitor"].s("dispositivo"), l, |a, v| {
                let x = a.tipos.l("altavoces").iter().find(|x| x["dispositivo"] == v).cloned().unwrap_or(json!({ "nombre": "Default", "dispositivo": "default" }));
                a.ajuste(|d| d["monitor"] = x.clone());
                a.motor("monitor", x, |a, r| if let Err(e) = r { a.avisar(e, true) });
            }));
            f.nota("Los volúmenes, filtros y pistas están en el mezclador. Funcionan también mientras grabas.");
        }
        "chat" => chat(a, &mut f, &d),
        "macros" => macros(a, &mut f, &d),
        "remoto" => remoto(a, &mut f, &d),
        "atajos" => atajos(a, &mut f, &d),
        "perfiles" => perfiles(a, &mut f, &d, marcha),
        "acerca" => {
            if entra {
                a.pedir("registro", json!({}), |a, r| a.ajustes.registro = r.ok().and_then(|x| x.as_str().map(String::from)).unwrap_or_default());
            }
            f.titulo("Diagnóstico").fila(vec![txt(format!("Nora's Broadcaster {}", a.version))]);
            f.nota("Software libre con licencia GPL 3. Usa FFmpeg, x264 y Slint.");
            let r = &a.ajustes.registro;
            // Solo el final: es lo que sirve, y un texto enorme gastaría memoria.
            let desde = r.char_indices().rev().nth(12_000).map_or(0, |x| x.0);
            f.campo("Registro del motor", c("registro").v(&r[desde..]));
        }
        _ => {}
    }
    f
}
fn general(a: &mut App, f: &mut Forma, d: &Value) {
    let ui = &d["interfaz"];
    f.titulo("General");
    let p = en("interfaz", "idioma");
    f.campo("Idioma / Language", desplegable(ui.s("idioma"), crate::idioma::IDIOMAS.iter().map(|x| (x.0.into(), x.1.into())).collect(), move |a, v| p(a, v.into())));
    f.nota("Las opciones de cada fuente cambian de idioma al volver a abrir la app.");
    let p = en("interfaz", "tema");
    f.campo("Tema", desplegable(ui.s("tema"), fijas(&[("oscuro", "Oscuro"), ("claro", "Claro")]), move |a, v| p(a, v.into())));
    let p = en("interfaz", "escala");
    f.campo("Tamaño de la interfaz", desplegable(&como_num(ui.n("escala")), menus::ESCALAS.iter().map(|z| (como_num(*z), format!("{} %", (z * 100.0).round()))).collect(), move |a, v| p(a, num(de_num(v).unwrap_or(1.0)))));
    interruptores(f, d, &[("ver_estadisticas", "Abrir el rendimiento al iniciar"), ("esconder", "Que esta app no salga en la transmisión"), ("intercambiar", "En modo estudio, intercambiar la previa y el aire")]);
    f.grupo("Actualizaciones");
    interruptores(f, d, &[("buscar_version", "Buscar actualizaciones al iniciar")]);
    f.fila(vec![boton("Buscar ahora", menus::buscar).ancho(130.0), tenue(tf("Tienes la {0}", &[&a.version]))]);
    f.grupo("Transmisión y grabación");
    interruptores(f, d, &[("confirmar_inicio", "Pedir un segundo clic antes de salir en vivo"), ("confirmar", "Pedir un segundo clic antes de detener un directo"), ("confirmar_grabar", "Pedir un segundo clic antes de detener la grabación")]);
    for (k, n, m) in [("grabar", "Grabar cada vez que transmito", "Seguir grabando cuando termina el directo"), ("repeticion", "Encender la repetición cada vez que transmito", "Dejar la repetición encendida cuando termina el directo")] {
        let (p, q, si) = (en(k, "al_transmitir"), en(k, "mantener"), d[k].si("al_transmitir"));
        f.check(n, si, move |a, v| p(a, v.into()));
        f.sangria = 23.0;
        f.fila(vec![casilla(t(m), d[k].si("mantener"), move |a, v| q(a, v.into())).no(!si)]);
        f.sangria = 0.0;
    }
    f.grupo("Imán al mover");
    interruptores(f, d, &[("iman", "Encendido. Con Ctrl se suelta un momento")]);
    f.no = !ui.si("iman");
    let p = en("interfaz", "iman_fuerza");
    f.campo("Fuerza (píxeles)", numero(ui.n("iman_fuerza"), 1.0, 100.0, 9.0, move |a, v| p(a, num(v))));
    interruptores(f, d, &[("iman_bordes", "A los bordes de la pantalla"), ("iman_centro", "Al centro"), ("iman_fuentes", "A las otras fuentes")]);
    f.no = false;
    f.grupo("Ventana");
    let p = en("interfaz", "ventana");
    f.tres("", if ui.s("ventana") == "web" { "web" } else { "ligera" }, vec![("ligera", t("Ligera"), t("Nueva, sin navegador")), ("web", t("La de antes"), t("Usa más memoria"))], move |a, k| p(a, k.into()));
    f.nota("Tienen las mismas funciones. El cambio se ve al volver a abrir la ventana.");
    f.grupo("Icono junto al reloj");
    interruptores(f, d, &[("inicio_oculto", "Empezar escondida junto al reloj"), ("seguir_oculto", "Al cerrar la ventana, seguir junto al reloj")]);
    f.fila(vec![boton("Cerrar la ventana y seguir en segundo plano", |a| a.mandar("aligerar", json!({})))]);
    f.nota("Libera la memoria de la ventana. Vuelve a abrirla desde el icono junto al reloj.");
}
fn salida(a: &mut App, f: &mut Forma, d: &Value, marcha: bool) {
    if a.ajustes.programada.is_none() {
        a.ajustes.programada = Some(false);
        a.pedir("gpu_programada", json!({}), |a, r| a.ajustes.programada = Some(r.is_ok_and(|x| x == true)));
    }
    // Si algo de esto cambió por otro lado, el borrador ya no parte de lo que hay.
    if a.ajustes.borrador.as_ref().is_some_and(|b| b.0 != de_salida(d)) {
        a.ajustes.borrador = None;
    }
    let sucio = a.ajustes.borrador.is_some();
    let b = a.ajustes.borrador.as_ref().map_or_else(|| de_salida(d), |b| b.1.clone());
    let (s, d) = (&b["salida"], &{
        // Lo que se ve en la página es el borrador, también en las cuentas de memoria y los avisos.
        let mut x = d.clone();
        encima(&mut x, json!({ "salida": b["salida"], "fps": b["fps"], "fps_den": b["fps_den"] }));
        for l in b.l("lienzos") {
            if let Some(y) = por_id_mut(lista(&mut x, "lienzos"), l.s("id")) {
                encima(y, l.clone());
            }
        }
        x
    });
    let pon = |k: &'static str| move |a: &mut App, v: Value| anota(a, |x| x["salida"][k] = v);
    let pie = |f: &mut Forma| drop(f.fila(vec![principal("Guardar cambios", guardar_salida).no(!sucio).ancho(150.0), boton("Descartar", |a| {
        a.ajustes.borrador = None;
        a.formas.olvidar_formularios();
    }).no(!sucio), tenue(t(if sucio { "Tienes cambios sin guardar." } else { "Todo está guardado." }))]));
    f.titulo("Salida").nota("Cambia todo lo que quieras y pulsa Guardar una sola vez.");
    f.no = marcha;
    pie(f);
    f.tres("Rendimiento", match s.s("ritmo") { "" => "propio", x => x }, vec![("ligero", t("Ultra ligero"), "720p, 30 fps".into()), ("equilibrado", t("Equilibrado"), "1080p, 60 fps".into()), ("alto", t("Alto rendimiento"), t("1080p, 60 fps, más calidad")), ("propio", t("Personalizado"), t("Lo que tú elijas"))], |a, k| {
        // Perfiles de consumo: cambian lo que más pesa, y todo se puede retocar después.
        let (cal, fps, kbps, alto) = match k { "ligero" => ("minimo", 30, 4500, 720.0), "equilibrado" => ("minimo", 60, 6000, 1080.0), "alto" => ("maxima", 60, 8000, 1080.0), _ => return anota(a, |x| x["salida"]["ritmo"] = "propio".into()) };
        anota(a, |x| {
            encima(x, json!({ "fps": fps, "fps_den": 1 }));
            for l in lista(x, "lienzos") {
                let (w, h) = con_alto(l.n("w"), l.n("h"), alto);
                encima(l, json!({ "w": num(w), "h": num(h) }));
            }
            encima(&mut x["salida"], json!({ "calidad": cal, "bitrate": kbps, "ritmo": k }));
        });
    });
    f.grupo("Resolución");
    let varios = d.l("lienzos").len() > 1;
    for l in d.l("lienzos") {
        let (id, w, h) = (l.s("id").to_string(), l.n("w"), l.n("h"));
        let mide = |k: &'static str| { let id = id.clone(); move |a: &mut App, v: f64| a_mano(a, |x| if let Some(l) = por_id_mut(lista(x, "lienzos"), &id) { l[k] = num(v.round()) }) };
        let actual = format!("{}x{}", como_num(w), como_num(h));
        let mut de: Vec<(String, String)> = [(3840, 2160), (2560, 1440), (1920, 1080), (1664, 936), (1600, 900), (1280, 720), (960, 540), (854, 480)].iter().map(|(x, y)| if w == h { (*y, *y) } else if h > w { (*y, *x) } else { (*x, *y) }).map(|(x, y)| (format!("{x}x{y}"), format!("{x} × {y}"))).collect();
        if !de.iter().any(|x| x.0 == actual) {
            de.insert(0, (actual.clone(), t("Personalizada")));
        }
        let (i1, i2) = (mide("w"), mide("h"));
        let elige = { let id = id.clone(); move |a: &mut App, v: &str| if let Some((w, h)) = v.split_once('x').and_then(|(w, h)| Some((de_num(w)?, de_num(h)?))) { a_mano(a, |x| if let Some(l) = por_id_mut(lista(x, "lienzos"), &id) { encima(l, json!({ "w": num(w), "h": num(h) })) }) } };
        let campos = vec![desplegable(&actual, de, elige), cifra(w, i1), txt("×").ancho(10.0), cifra(h, i2)];
        if varios { f.campos(l.s("nombre"), campos); } else { f.fila(campos); }
    }
    if s["codec"] == "h264" && d.l("lienzos").iter().any(|l| l.on() && l.n("w").max(l.n("h")) > 4096.0) {
        f.aviso("Con H.264 muchas tarjetas llegan hasta 4096 de ancho o alto. Para más, usa HEVC.");
    }
    f.nota("Puedes escribir cualquier medida. Lo que tienes en tus escenas se acomoda solo.");
    let (fps, den) = (d.n("fps"), d.n("fps_den").max(1.0));
    let mut l: Vec<_> = [24., 30., 48., 60., 120.].into_iter().map(|x| c("boton").t(como_num(x)).si(fps == x && den == 1.).al(move |a| a_mano(a, |b| encima(b, json!({ "fps": num(x), "fps_den": 1 }))))).collect();
    l.extend([cifra(de_num(&fps_de(d)).unwrap_or(60.0), |a, v| if v >= 1.0 { let (n, m) = fraccion(v); a_mano(a, |b| encima(b, json!({ "fps": num(n), "fps_den": num(m) }))) }), tenue(t("u otro número")).ancho(110.0)]);
    f.campos("Fotogramas por segundo (Hz)", l);
    if fps / den > 60.0 {
        f.nota("Las plataformas suelen mostrar hasta 60. Para transmitir, usa 60: con los mismos kbps, más fotogramas se ven más pixelados.");
    } else if fps / den == 60.0 {
        f.nota("Con 60, tu directo sale a 60 cuadros reales. La plataforma decide a cuánto lo muestra: si alguien lo ve a 30, debe elegir la calidad que termina en 60 en el reproductor.");
    }
    let mut l = vec![cifra(s.n("bitrate"), |a, v| a_mano(a, |x| x["salida"]["bitrate"] = num(v.round()))).ancho(92.0)];
    l.extend([3000., 4500., 6000., 8000., 12000.].into_iter().map(|x| c("boton").t(como_num(x)).si(s.n("bitrate") == x).al(move |a| a_mano(a, |b| b["salida"]["bitrate"] = num(x)))));
    f.campos("Bitrate de video (kbps)", l);
    for x in d.l("destinos").iter().filter(|x| x.si("on")) {
        let (max, k) = (sitio(x.s("sitio")).max, kbps_de(d, x));
        if max > 0 && k > max as f64 {
            f.aviso(tf("{0} recomienda no pasar de {1} kbps.", &[x.s("nombre"), &max.to_string()]));
        }
        if x.n("bitrate") > 0.0 {
            f.nota(tf("{0} usa su propia calidad: {1} kbps. Se cambia en Destinos.", &[x.s("nombre"), &como_num(k)]));
        }
    }
    for l in d.l("lienzos").iter().filter(|l| l.n("bitrate") > 0.0) {
        let id = l.s("id").to_string();
        f.fila(vec![tenue(tf("El lienzo {0} tiene su propio bitrate: {1} kbps.", &[l.s("nombre"), &como_num(l.n("bitrate"))])), boton("Usar el de arriba", move |a| anota(a, |x| if let Some(l) = por_id_mut(lista(x, "lienzos"), &id) { l["bitrate"] = json!(0.0) }))]);
    }
    f.grupo("Compresión y sonido");
    f.campo("Códec", desplegable(s.s("codec"), vec![("h264".into(), t("H.264 (sirve en todas las plataformas)")), ("hevc".into(), "HEVC".into()), ("av1".into(), "AV1".into())], |a, v| anota(a, |x| encima(&mut x["salida"], json!({ "codec": v, "codificador": "auto" })))));
    if s["codec"] != "h264" {
        f.nota("Recomendado: H.264. Con otro códec, la app comprime el video otra vez para Kick, Twitch, TikTok y Facebook, y gasta más.");
        f.fila(vec![boton("Usar H.264 en todo", |a| anota(a, |x| encima(&mut x["salida"], json!({ "codec": "h264", "codificador": "auto" }))))]);
    }
    let cods: Vec<_> = a.tipos.l("codificadores").iter().filter(|x| x.si("imagen") && x["codec"] == s["codec"]).cloned().collect();
    let mut l = fijas(&[("auto", "Automático: el que menos gasta en tu equipo")]);
    l.extend(cods.iter().map(|x| (x.s("tipo").into(), if x.si("grafica") { x.s("nombre").into() } else { format!("{} ({})", x.s("nombre"), t("usa el procesador")) })));
    let p = pon("codificador");
    f.campo("Codificador", desplegable(s.s("codificador"), l, move |a, v| p(a, v.into())));
    f.campo("Prioridad", desplegable(s.s("calidad"), fijas(&[("minimo", "Gastar lo mínimo"), ("equilibrado", "Equilibrado"), ("maxima", "Máxima calidad")]), |a, v| a_mano(a, |x| x["salida"]["calidad"] = v.into())));
    let p = pon("audio");
    f.campo("Sonido (kbps)", desplegable(&como_num(s.n("audio")), numeros(&AUDIOS), move |a, v| p(a, num(de_num(v).unwrap_or(160.0)))));
    let p = pon("retraso");
    let r = s.n("retraso");
    f.campo("Retraso de la transmisión (segundos)", cifra(r, move |a, v| p(a, num(v.round().min(RETRASO_MAX)))).ayuda("0"));
    f.fila([0., 30., 60., 120., 300.].iter().map(|x| { let (p, x) = (pon("retraso"), *x); c("boton").t(if x == 0. { t("Sin retraso") } else if x < 60. { format!("{x} s") } else { format!("{} min", x / 60.) }).si(r == x).al(move |a| p(a, num(x))) }).collect());
    if r > 0.0 {
        let (ram, disco) = espacio_retraso(d);
        let mut s = tf("El público ve tu juego {0} después. La calidad no cambia. Si se corta internet, el retraso no se acorta.", &[&minutos(r)]);
        if ram >= 1.0 {
            s += &format!(" {}", tf("Usa cerca de {0} MB de RAM con tus destinos encendidos.", &[&como_num(ram.round())]));
        }
        if disco >= 1.0 {
            s += &format!(" {}", tf("Otros {0} MB van a un archivo temporal que se borra solo.", &[&como_num(disco.round())]));
        }
        f.nota(s);
    }
    let cod = s.s("codificador").to_string();
    if cod != "auto" {
        let n = cods.iter().find(|x| x["tipo"] == cod).map_or("", |x| x.s("nombre")).to_string();
        let ver = a.ajustes.avanzadas;
        f.fila(vec![c("nombre").t(tf("Opciones avanzadas de {0}", &[&n])).si(ver).al(move |a| a.ajustes.avanzadas = !ver)]);
        if ver {
            let mut aj = json!({ "bitrate": s["bitrate"] });
            encima(&mut aj, s["avanzado"][&cod].clone());
            let k2 = cod.clone();
            f.sangria = 14.0;
            formulario(a, f, json!({ "codificador": true, "tipo": cod, "ajustes": aj }), Rc::new(move |a, k, v| anota(a, |x| x["salida"]["avanzado"][&k2][k] = v)));
            f.fila(vec![boton("Volver a las de fábrica", move |a| {
                anota(a, |x| drop(x["salida"]["avanzado"].as_object_mut().map(|m| m.remove(&cod))));
                a.formas.olvidar_formularios();
            })]);
            f.sangria = 0.0;
        }
    }
    let juego = pon("juego");
    f.grupo("Mientras juegas").check("Modo juego: dar prioridad a los FPS del juego", s.si("juego"), move |a, v| juego(a, v.into()));
    f.nota("Con otra ventana al frente, la vista previa baja a unos 10 cuadros por segundo, y el juego se copia solo las veces que el directo necesita. Lo que ven tus espectadores no baja.");
    if a.ajustes.programada == Some(true) {
        f.grupo("¿La grabación se ve a tirones?").nota("Windows tiene encendida la programación de GPU acelerada por hardware, que en algunos equipos traba la captura. Puedes apagarla y reiniciar.");
        f.fila(vec![boton("Abrir la configuración de gráficos", |a| a.mandar("abrir_graficos", json!({})))]);
    }
    pie(f);
    f.no = false;
}
const FPS: [(f64, f64, &str); 16] = [(10., 1., "10"), (20., 1., "20"), (24000., 1001., "24 NTSC"), (24., 1., "24"), (25., 1., "25 PAL"), (30000., 1001., "29.97"), (30., 1., "30"), (48., 1., "48"), (50., 1., "50 PAL"), (60000., 1001., "59.94"), (60., 1., "60"), (120., 1., "120"), (144., 1., "144"), (165., 1., "165"), (240., 1., "240"), (360., 1., "360")];
fn poner_fps(a: &mut App, f: f64, n: f64) {
    if f >= 1.0 && n >= 1.0 && (1.0..=1000.0).contains(&(f / n)) {
        a.ajuste(|x| encima(x, json!({ "fps": num(f.round()), "fps_den": num(n.round()) })));
    } else {
        a.avisar("Los fotogramas por segundo van de 1 a 1000.", false);
    }
}
fn video(f: &mut Forma, d: &Value, marcha: bool) {
    let (fps, den, tipo) = (d.n("fps"), d.n("fps_den").max(1.0), d.s("fps_tipo"));
    f.titulo("Video y lienzos");
    f.no = marcha;
    let mut l = vec![desplegable(tipo, fijas(&[("comun", "Valores comunes"), ("entero", "Número entero"), ("fraccion", "Fraccional")]), |a, v| {
        a.ajuste(|x| {
            x["fps_tipo"] = v.into();
            if v != "fraccion" {
                let f = (x.n("fps") / x.n("fps_den").max(1.0)).round();
                x["fps"] = num(if v == "comun" && !FPS.iter().any(|y| y.0 == f && y.1 == 1.) { 60.0 } else { f });
                x["fps_den"] = json!(1);
            }
        })
    })];
    match tipo {
        "comun" => l.push(desplegable(&format!("{fps}/{den}"), FPS.iter().map(|x| (format!("{}/{}", x.0, x.1), x.2.into())).collect(), |a, v| {
            let (f, n) = v.split_once('/').unwrap_or(("60", "1"));
            poner_fps(a, de_num(f).unwrap_or(60.), de_num(n).unwrap_or(1.));
        })),
        "entero" => l.push(numero(fps, 1.0, 1000.0, 60.0, |a, v| poner_fps(a, v.round(), 1.0))),
        _ => l.extend([numero(fps, 0.0, 1e7, fps, move |a, v| poner_fps(a, v, den)), txt("/").ancho(10.0), numero(den, 0.0, 1e6, den, move |a, v| poner_fps(a, fps, v)), tenue(format!("= {:.2}", fps / den))]),
    }
    f.campos("Fotogramas por segundo", l);
    if tipo == "fraccion" {
        f.nota("El primer número se divide por el segundo: 120 / 2 son 60 y 120 / 1 son 120.");
    }
    f.nota("Para que el movimiento se vea parejo, limita los FPS del juego a un múltiplo de este número: con 60, a 120, 180 o 240.");
    f.check("Movimiento suave: mezcla en cada fotograma todo lo que mostró el juego desde el anterior", d.si("suave"), |a, v| a.ajuste(|x| x["suave"] = v.into()));
    f.nota("Sirve para un juego a 200 o 209 FPS grabado a 60: el movimiento se ve parejo, con un leve desenfoque.");
    if fps / den > 60.0 {
        f.nota("Las plataformas suelen mostrar hasta 60. Para transmitir, usa 60: con los mismos kbps, más fotogramas se ven más pixelados.");
    }
    for (i, l) in d.l("lienzos").iter().enumerate() {
        let (id, w, h) = (l.s("id").to_string(), l.n("w"), l.n("h"));
        let pon = |k: &'static str| { let id = id.clone(); move |a: &mut App, v: Value| drop(a.ajuste(|x| por_id_mut(lista(x, "lienzos"), &id).map(|l| l[k] = v))) };
        let mide = |alto: f64| { let id = id.clone(); move |a: &mut App, w: f64, h: f64| a.ajuste(|x| medir_lienzo(x, &id, alto, w, h)) };
        let (n, m1, m2) = (pon("nombre"), mide(0.0), mide(0.0));
        f.grupo(l.s("nombre"));
        let mut c1 = vec![entrada(l.s("nombre"), move |a, v| if !v.trim().is_empty() { n(a, v.trim().into()) }), numero(w, 64., 8192., w, move |a, v| m1(a, v, h)), txt("×").ancho(10.0), numero(h, 64., 8192., h, move |a, v| m2(a, w, v))];
        if i > 0 {
            let id = id.clone();
            c1.push(boton("Quitar", move |a| {
                a.ajuste(|x| {
                    lista(x, "lienzos").retain(|y| y["id"] != id);
                    lista(x, "escenas").retain(|y| y["lienzo"] != id);
                    let p = x["lienzos"][0]["id"].clone();
                    lista(x, "destinos").iter_mut().filter(|y| y["lienzo"] == id).for_each(|y| y["lienzo"] = p.clone());
                });
                a.lienzo = a.lienzo_actual().s("id").into();
            }).ancho(76.0));
        }
        f.fila(c1);
        let b = pon("bitrate");
        let mut c2: Vec<_> = [720., 1080., 1440., 2160.].into_iter().map(|x| { let m = mide(x); c("boton").t(format!("{x}p")).si(w.min(h) == x).al(move |a| m(a, 0., 0.)) }).collect();
        c2.extend([tenue(t("Bitrate propio")).ancho(88.0), numero(l.n("bitrate"), 0.0, 80000.0, 0.0, move |a, v| b(a, num(v.round()))).ayuda(como_num(d["salida"].n("bitrate")))]);
        f.fila(c2);
    }
    f.fila(vec![boton("Agregar un lienzo", |a| {
        let (id, e) = (uid(), uid());
        let p = a.doc["lienzos"][0]["id"].clone();
        let Some(g) = a.doc.l("escenas").iter().find(|x| x["lienzo"] == p).cloned() else { return };
        let mut el: Vec<_> = g.l("elementos").iter().take(1).cloned().collect();
        el.iter_mut().for_each(|i| encima(i, json!({ "id": uid(), "x": 0, "y": 0, "w": 1080, "h": 1080, "encaje": "llenar" })));
        a.ajuste(|x| {
            lista(x, "lienzos").push(json!({ "id": id, "nombre": t("Cuadrado"), "w": 1080, "h": 1080, "on": true, "escena": e }));
            lista(x, "escenas").push(json!({ "id": e, "nombre": g["nombre"], "lienzo": id, "grupo": g["grupo"], "elementos": el }));
        });
    })]);
    f.nota("Cada lienzo encendido se comprime aparte. Apaga los que no uses para no gastar.");
    f.no = false;
}
fn formatos(f: &mut Forma, d: &Value, parte: &'static str, titulo: &str, l: &[&'static str]) {
    let puestos = d[parte].l("formatos");
    let cel = |x: &&'static str| {
        let x = *x;
        c("boton").t(x).si(puestos.iter().any(|y| y == x)).al(move |a| a.ajuste(|d| {
            let l = lista(&mut d[parte], "formatos");
            let n = l.len();
            l.retain(|y| y != x);
            if l.len() == n {
                l.push(x.into());
            }
            if l.is_empty() {
                l.push(if parte == "grabar" { "mkv" } else { "mp4" }.into());
            }
        }))
    };
    f.campos(titulo, l.iter().take(8).map(cel).collect());
    if l.len() > 8 {
        f.fila(l[8..].iter().map(cel).collect());
    }
}
/// Con qué calidad se comprime una grabación o una repetición: la del directo, QP o kbps fijos.
fn calidad(f: &mut Forma, d: &Value, parte: &'static str, titulo: &str, l: Vec<(&'static str, String, String)>) {
    let g = &d[parte];
    let p = en(parte, "calidad");
    f.tres(titulo, g.s("calidad"), l, move |a, k| p(a, k.into()));
    if g["calidad"] == "alta" {
        let qp = g.n("qp");
        let mut l: Vec<_> = [(24., "Ahorra espacio"), (20., "Alta"), (17., "Muy alta")].into_iter().map(|(q, n)| { let p = en(parte, "qp"); c("boton").t(format!("{} ({q})", t(n))).si(qp == q).al(move |a| p(a, num(q))) }).collect();
        let p = en(parte, "qp");
        l.push(numero(qp, 1., 51., 20., move |a, v| p(a, num(v.round()))).ancho(60.0));
        f.campos("Nivel de QP (más bajo es más nítido)", l);
        f.nota("Cuanto más bajo, más nítido y más pesado: 20 pesa cerca de un 30 % menos que 17, y 24 cerca de la mitad. El tamaño exacto depende del movimiento del juego.");
    } else if g["calidad"] == "kbps" {
        let p = en(parte, "bitrate");
        f.campo("Tasa de bits constante (kbps)", numero(g.n("bitrate"), 500., 300000., 20000., move |a, v| p(a, num(v.round()))));
        f.nota(tf("Unos {0} GB por hora.", &[&format!("{:.1}", g.n("bitrate") * 0.00045)]));
    }
}
fn grabar(f: &mut Forma, d: &Value, marcha: bool) {
    let (g, r) = (&d["grabar"], &d["repeticion"]);
    let kbps = format!("{} kbps", d["salida"].n("bitrate"));
    f.titulo("Grabación");
    f.no = marcha;
    let (p, q) = (en("grabar", "carpeta"), en("grabar", "carpeta"));
    f.campos("Carpeta", vec![entrada(g.s("carpeta"), move |a, v| p(a, v.into())), elegir_archivo("Cambiar", json!({ "ventana": crate::ventana::manija(), "modo": "carpeta" }), move |a, l| q(a, l[0].clone())).ancho(80.0), boton("Abrir", |a| a.mandar("abrir_carpeta", json!({ "ruta": a.doc["grabar"]["carpeta"] }))).ancho(66.0)]);
    formatos(f, d, "grabar", "Se graban en vivo, sin gastar más", &VIVOS);
    formatos(f, d, "grabar", "Se crean al terminar", &DESPUES);
    f.nota("MKV, MP4 y MOV se pueden abrir aunque el equipo se apague de golpe.");
    calidad(f, d, "grabar", "Calidad de la grabación", vec![("igual", t("La del directo"), kbps.clone()), ("alta", "QP".into(), t("La mejor para grabar")), ("kbps", t("Tasa de bits propia"), t("Tamaño predecible"))]);
    f.nota(if g["calidad"] == "igual" { "Transmitir y grabar a la vez no gasta más, pero la grabación se ve igual que el directo." } else { "Tu directo sigue con sus kbps. Si transmites y grabas a la vez, el video se comprime dos veces y la tarjeta trabaja más." });
    let p = en("grabar", "audio_tipo");
    f.campo("Codificador de sonido", desplegable(g.s("audio_tipo"), fijas(&[("aac", "AAC (se abre en todos lados)"), ("opus", "Opus (solo MKV y MP4)")]), move |a, v| p(a, v.into())));
    let p = en("grabar", "audio");
    let mut l = vec![("0".to_string(), tf("El del directo ({0})", &[&como_num(d["salida"].n("audio"))]))];
    l.extend(numeros(&AUDIOS));
    f.campo("Sonido de la grabación (kbps)", desplegable(&como_num(g.n("audio")), l, move |a, v| p(a, num(de_num(v).unwrap_or(0.)))));
    let puestos = g.l("lienzos");
    f.campos("Lienzos que se graban", d.l("lienzos").iter().enumerate().map(|(i, l)| {
        let id = l["id"].clone();
        casilla(l.s("nombre"), if puestos.is_empty() { i == 0 } else { puestos.contains(&id) }, move |a, si| a.ajuste(|x| {
            let p = x["lienzos"][0]["id"].clone();
            let l = lista(&mut x["grabar"], "lienzos");
            if l.is_empty() {
                l.push(p);
            }
            l.retain(|y| *y != id);
            if si {
                l.push(id.clone());
            }
        }))
    }).collect());
    let pistas = g["pistas"].as_i64().unwrap_or(1);
    f.campos("Pistas de sonido", (0..6).map(|n| { let p = en("grabar", "pistas"); casilla((n + 1).to_string(), pistas & 1 << n != 0, move |a, _| p(a, json!((pistas ^ 1 << n).max(1)))).ancho(46.0) }).collect());
    let p = en("grabar", "cortar_min");
    f.campo("Cortar el archivo cada (minutos)", numero(g.n("cortar_min"), 0., 100000., 0., move |a, v| p(a, num(v))).ayuda(t("Nunca")));
    f.grupo("Repetición instantánea");
    formatos(f, d, "repeticion", "Formato del clip", &[&VIVOS[..], &DESPUES[..]].concat());
    f.nota("Puedes elegir varios. Los que cambian la compresión, como WEBM y GIF, tardan un poco más en aparecer.");
    let p = en("repeticion", "segundos");
    f.campo("Tiempo máximo (segundos)", numero(r.n("segundos"), 5., 1200., 30., move |a, v| p(a, num(v.round()))));
    let p = en("repeticion", "mb");
    f.campo("Memoria máxima (MB)", numero(r.n("mb"), 32., 16384., 512., move |a, v| p(a, num(v.round()))));
    calidad(f, d, "repeticion", "Calidad del clip", vec![("grabar", t("La de la grabación"), t("Recomendado")), ("igual", t("La del directo"), kbps), ("alta", "QP".into(), t("Más nítida")), ("kbps", t("Tasa de bits propia"), t("Tamaño predecible"))]);
    // MB que ocupa la repetición. Con QP propio depende de la imagen; con la calidad de la grabación en QP, va a unos kbps de media (codificar.rs).
    let como_grabar = r["calidad"] == "grabar";
    let q = if como_grabar { g } else { r };
    let ligera = (d["lienzos"][0].n("w") * d["lienzos"][0].n("h") * d.n("fps") / d.n("fps_den").max(1.) / 1e6 * 225.).clamp(8000., 80000.).round();
    let k = match q.s("calidad") { "alta" if como_grabar => ligera, "alta" => 0., "kbps" => q.n("bitrate"), _ => d["salida"].n("bitrate") };
    let audio = if g.n("audio") > 0. { g.n("audio") } else { d["salida"].n("audio") };
    let mb = ((k + audio) * r.n("segundos") / 8000.).ceil();
    if k == 0. {
        f.nota("Con QP el tamaño depende de la imagen. Si llega a la memoria máxima, el clip sale más corto.");
    } else if mb > r.n("mb") {
        f.aviso(tf("El clip saldrá más corto: necesita unos {0} MB. Sube la memoria o baja el tiempo.", &[&como_num(mb)]));
    } else {
        f.nota(tf("Usará unos {0} MB de RAM.", &[&como_num(mb)]));
    }
    f.no = false;
}

fn escenas(d: &Value) -> Vec<(String, String)> {
    d.l("escenas").iter().filter(|e| e["lienzo"] == d["lienzos"][0]["id"] && !e.si("esGrupo")).map(|e| (e.s("id").into(), e.s("nombre").into())).collect()
}
fn sonidos(d: &Value) -> Vec<(String, String)> {
    d.l("fuentes").iter().filter(|f| f.si("global")).map(|e| (e.s("id").into(), e.s("nombre").into())).collect()
}
fn chat(a: &mut App, f: &mut Forma, d: &Value) {
    let (ch, b) = (&d["chat"], &d["chat"]["bot"]);
    let bot = |k: &'static str| move |a: &mut App, v: Value| a.ajuste(|d| d["chat"]["bot"][k] = v);
    f.fila(vec![boton("Ver la guía paso a paso", |a| a.mandar("abrir_manual", json!({})))]);
    f.titulo("Tus canales").nota("Pon el nombre del canal o pega su enlace. Solo se lee lo que cualquiera puede ver, sin tu cuenta.");
    for (i, x) in ch.l("canales").iter().enumerate() {
        let s = x.s("sitio");
        let nombre = CHATS.iter().find(|c| c.0 == s).map_or(s, |c| c.1);
        let e = a.social["conexiones"].s(s);
        let e = if !x.si("on") { "" } else if e.is_empty() { "Conectando" } else { e };
        f.fila(vec![
            casilla(nombre, x.si("on"), move |a, v| a.ajuste(|d| d["chat"]["canales"][i]["on"] = v.into())).no(x.s("nombre").is_empty()).ancho(96.0),
            entrada(x.s("nombre"), move |a, v| a.ajuste(|d| encima(&mut d["chat"]["canales"][i], json!({ "nombre": v.trim(), "on": !v.trim().is_empty() })))).ayuda(if matches!(s, "twitch" | "kick") { t("Nombre del canal") } else { "@…".into() }),
            tenue(t(e)).ancho(180.0),
        ]);
    }
    f.campo("Tamaño de la letra del chat", barra(ch.n("letra"), 11., 28., 1., |a, v| a.ajuste(|d| d["chat"]["letra"] = num(v))));
    f.check("Guardar el chat de cada día en un archivo de texto", ch.si("guardar"), |a, v| a.ajuste(|d| d["chat"]["guardar"] = v.into()));
    f.titulo("Voz del bot");
    for (k, n) in [("leer", "Leer los mensajes en voz alta"), ("decir", "Decir quién escribe"), ("eventos", "Leer también suscripciones y donaciones")] {
        let p = bot(k);
        f.check(n, b.si(k), move |a, v| p(a, v.into()));
    }
    voces(a, f, b);
    for (k, n, min, max) in [("vel", "Velocidad", 0.5, 2.), ("vol", "Volumen", 0., 1.)] {
        let p = bot(k);
        f.campo(n, barra(b.n(k), min, max, 0.05, move |a, v| p(a, json!(v))));
    }
    let p = bot("quien");
    f.campo("A quién lee", desplegable(b.s("quien"), fijas(&[("todos", "A todos"), ("subs", "Suscriptores y moderadores"), ("mods", "Solo moderadores")]), move |a, v| p(a, v.into())));
    f.fila(vec![boton("Escuchar una prueba", |a| a.mandar("probar_voz", json!({ "texto": t("Hola, soy el bot de Nora") })))]);
    f.nota("La voz sale por tus parlantes o audífonos, y por eso también se transmite con el sonido del PC.");
    f.titulo("Qué lee el bot");
    for (k, n) in [("emojis", "Avisar quién mandó solo emojis o un sticker"), ("ordenes", "Leer también los mensajes que empiezan con !")] {
        let p = bot(k);
        f.check(n, b.si(k), move |a, v| p(a, v.into()));
    }
    let p = bot("espera");
    f.campo("Cuántos mensajes pueden esperar su turno", desplegable(&como_num(b.n("espera")), numeros(&[3., 6., 10., 20.]), move |a, v| p(a, num(de_num(v).unwrap_or(6.0)))));
    f.nota("Con más, el bot lee a más gente pero puede ir atrasado. Si se juntan varios, habla un poco más rápido.");
    let p = bot("insultos");
    f.campo("Si un mensaje trae insultos", desplegable(b.s("insultos"), fijas(&[("quitar", "Leerlo sin el insulto"), ("saltar", "No leerlo"), ("leer", "Leerlo entero")]), move |a, v| p(a, v.into())));
    f.titulo("Filtro de insultos").nota("Ya reconoce insultos en muchos idiomas, incluido el árabe, aunque cambien letras por números. En el chat en pantalla no se muestran.");
    for (k, n) in [("bloquear", "Palabras que también quieres bloquear, separadas por comas"), ("permitir", "Palabras que sí se permiten"), ("ignorar", "Personas a las que el bot no lee")] {
        let p = bot(k);
        f.campo(n, entrada(b.s(k), move |a, v| p(a, v.into())));
    }
    f.titulo("Comandos").nota("Alguien escribe la palabra en el chat y la app hace algo. En los textos puedes usar {usuario} y {texto}.");
    for (i, k) in ch.l("comandos").iter().enumerate() {
        let pon = |c: &'static str| move |a: &mut App, v: &str| a.ajuste(|d| d["chat"]["comandos"][i][c] = v.into());
        let (w, dt) = (pon("palabra"), pon("dato"));
        let mut l = vec![
            entrada(k.s("palabra"), move |a, v| w(a, v.split_whitespace().next().unwrap_or(""))).ayuda("!hola").ancho(96.0),
            desplegable(k.s("hace"), fijas(&[("decir", "Decir en voz alta"), ("escena", "Cambiar de escena"), ("mudo", "Silenciar una fuente"), ("macro", "Usar un botón o macro"), ("foto", "Tomar una foto"), ("guardar_repeticion", "Guardar repetición")]), move |a, v| a.ajuste(|d| encima(&mut d["chat"]["comandos"][i], json!({ "hace": v, "dato": "" })))),
        ];
        match k.s("hace") {
            "escena" => l.push(desplegable(k.s("dato"), escenas(d), dt)),
            "mudo" => l.push(desplegable(k.s("dato"), sonidos(d), dt)),
            "macro" => l.push(desplegable(k.s("dato"), d.l("macros").iter().map(|m| (m.s("id").into(), m.s("nombre").into())).collect(), dt)),
            "decir" => l.push(entrada(k.s("dato"), dt).ayuda(t("Hola {usuario}"))),
            _ => {}
        }
        l.push(desplegable(k.s("quien"), fijas(&[("todos", "Todos"), ("subs", "Suscriptores"), ("mods", "Moderadores")]), pon("quien")).ancho(112.0));
        l.push(icono("cerrar", "Quitar", move |a| a.ajuste(|d| drop(lista(&mut d["chat"], "comandos").remove(i)))));
        f.fila(l);
    }
    f.fila(vec![boton("Agregar comando", |a| a.ajuste(|d| lista(&mut d["chat"], "comandos").push(json!({ "id": uid(), "palabra": "", "hace": "decir", "dato": "", "quien": "todos", "espera": 5 }))))]);
}
/// Elegir y descargar voces del bot.
fn voces(a: &mut App, f: &mut Forma, b: &Value) {
    if !std::mem::replace(&mut a.ajustes.voces_pedidas, true) {
        a.pedir("voces", json!({}), |a, r| a.ajustes.voces = r.unwrap_or_default());
    }
    let v = a.ajustes.voces.clone();
    let i = a.doc["interfaz"].s("idioma").to_string();
    let nombre = |c: &str| crate::lenguas::nombre(c, &i).to_string();
    let texto = |x: &Value| format!("{}, {}", nombre(x.s("idioma")), x.s("nombre"));
    let (puestas, mut nuevas): (Vec<_>, Vec<_>) = v.l("naturales").iter().partition(|x| x.si("puesta"));
    nuevas.sort_by_key(|x| texto(x));
    let mut l = fijas(&[("", "Automática")]);
    let otras = v["nuevas"].clone();
    if otras.si("puestas") {
        l.extend(otras.l("voces").iter().map(|x| (format!("nueva:{}", x.s("id")), t(x.s("nombre")))));
    }
    l.extend(puestas.iter().map(|x| (format!("natural:{}", x.s("id")), texto(x))));
    l.extend(a.social.l("voces").iter().map(|x| (x[0].as_str().unwrap_or("").into(), format!("{} ({})", x[0].as_str().unwrap_or(""), x[1].as_str().unwrap_or("")))));
    if v.si("compacta") {
        let mut m: Vec<_> = crate::lenguas::COMPACTAS.split(' ').filter(|c| {
            // Suenan a robot: solo se ofrecen para los idiomas que no tienen una voz mejor.
            let i = if *c == "nb" { "no" } else { c.split('-').next().unwrap_or(c) };
            b.s("voz") == format!("compacta:{c}") || !(otras.l("idiomas").iter().any(|x| x == i) || v.l("naturales").iter().any(|x| x.s("idioma").starts_with(i)))
        }).map(|c| (format!("compacta:{c}"), format!("{} ({})", nombre(c), t("compacta")))).collect();
        m.sort_by(|x, y| x.1.cmp(&y.1));
        l.extend(m);
    }
    f.campo("Voz", desplegable(b.s("voz"), l, |a, v| a.ajuste(|d| d["chat"]["bot"]["voz"] = v.into())));
    f.nota("El bot reconoce el idioma de cada mensaje y lo lee con una voz de ese idioma. Con mensajes muy cortos puede equivocarse.");
    let bajando = a.ajustes.bajando.clone();
    let cual = a.ajustes.voz.clone();
    let (cuantas, mb) = (otras.l("voces").len(), como_num(otras.n("mb")));
    if otras.si("puestas") {
        f.fila(vec![txt(format!("{} ({mb} MB)", t("Voces nuevas"))), boton("Borrar voces", |a: &mut App| quitar_voz(a, "nuevas".into(), "nueva:"))]);
        if b.s("voz").is_empty() || b.s("voz").starts_with("nueva:") {
            f.nota("Esta voz la genera una computadora (Supertonic 3). Cuéntalo en tu canal si alguien puede confundirla con una persona.");
        }
    } else if cuantas > 0 && bajando.is_none() {
        let primera = format!("nueva:{}", otras.l("voces")[0].s("id"));
        f.fila(vec![principal(&tf("Descargar las voces nuevas ({0} MB)", &[&mb]), move |a| bajar_voz(a, "nuevas".into(), primera.clone(), "Voces descargadas. El bot ya las usa."))]);
        f.nota(tf("Son {0} voces que hablan {1} idiomas. Son gratis y se bajan una sola vez, de Hugging Face. Usan memoria solo mientras hablan.", &[&cuantas.to_string(), &otras.l("idiomas").len().to_string()]));
    }
    f.campo("Voces para otros idiomas", desplegable(&cual, nuevas.iter().map(|x| (x.s("id").into(), format!("{} ({} MB)", texto(x), x["mb"]))).collect(), |a, v| a.ajustes.voz = v.into()).no(bajando.is_some()));
    if let Some((_, p)) = bajando {
        f.fila(vec![Celda { num: p / 100.0, ..c("progreso") }]).nota(format!("{} {p:.0} %", t("Descargando")));
    } else if let Some(x) = nuevas.iter().find(|x| x["id"] == cual) {
        let mut s = tf("Se descarga de Hugging Face. Licencia: {0}.", &[x.s("licencia")]);
        if !v.si("motor") {
            s += &format!(" {}", t("La primera vez suma unos 25 MB del programa que la hace hablar."));
        }
        f.nota(s).fila(vec![boton("Descargar", move |a| bajar_voz(a, cual.clone(), format!("natural:{cual}"), "Voz descargada. El bot ya la usa."))]);
    }
    for x in puestas {
        let id = x.s("id").to_string();
        f.fila(vec![txt(texto(x)), tenue(format!("{} MB", x["mb"])).ancho(70.0), boton("Borrar voz", move |a| quitar_voz(a, id.clone(), &format!("natural:{id}"))).ancho(96.0)]);
    }
}
/// Quien usa el bot sin las voces nuevas oye la de robot y no sabe que hay otras: se le ofrecen una sola vez.
pub fn ofrecer_voces(a: &mut App) {
    let chat = &a.doc["chat"];
    if a.ui("voces_ofrecidas") || !chat["bot"].si("leer") || !chat.l("canales").iter().any(|c| c.si("on")) {
        return;
    }
    a.pedir("voces", json!({}), |a, r| {
        let Ok(v) = r else { return };
        let n = &v["nuevas"];
        let Some(primera) = n.l("voces").first().map(|x| format!("nueva:{}", x.s("id"))) else { return };
        if n.si("puestas") || a.pregunta.is_some() {
            return;
        }
        a.ajuste(|d| d["interfaz"]["voces_ofrecidas"] = true.into());
        a.preguntar(&tf("¿Descargar las voces nuevas del bot? Sin ellas lee con una voz de robot. Son gratis y pesan {0} MB.", &[&como_num(n.n("mb"))]), None, vec![], "Descargar voces", move |a, _| {
            a.avisar("Descargando las voces nuevas. Puedes seguir usando la app.", false);
            bajar_voz(a, "nuevas".into(), primera.clone(), "Voces descargadas. El bot ya las usa.");
            None
        });
    });
}
fn bajar_voz(a: &mut App, id: String, usar: String, dice: &'static str) {
    a.ajustes.bajando = Some((id.clone(), 0.0));
    a.pedir("voz_bajar", json!({ "id": id }), move |a, r| {
        a.ajustes.bajando = None;
        a.ajustes.voces_pedidas = false;
        match r {
            Ok(_) => {
                a.ajuste(|d| d["chat"]["bot"]["voz"] = usar.into());
                a.ajustes.voz.clear();
                a.avisar(dice, false);
            }
            Err(e) => a.avisar(e, true),
        }
    });
}
/// Si el bot usaba una de las que se borran, vuelve a la automática.
fn quitar_voz(a: &mut App, id: String, empieza: &str) {
    let empieza = empieza.to_string();
    a.pedir("voz_quitar", json!({ "id": id }), move |a, r| {
        a.ajustes.voces_pedidas = false;
        if let Err(e) = r {
            return a.avisar(e, true);
        }
        if a.doc["chat"]["bot"].s("voz").starts_with(&empieza) {
            a.ajuste(|d| d["chat"]["bot"]["voz"] = "".into());
        }
    });
}
const PASOS: [(&str, &str); 12] = [("escena", "Cambiar de escena"), ("mudo", "Silenciar o activar un sonido"), ("volumen", "Poner un volumen"), ("esperar", "Esperar"), ("transmitir", "Transmitir"), ("destino", "Un solo destino"), ("grabar", "Grabar"), ("repeticion", "Repetición instantánea"), ("guardar_repeticion", "Guardar repetición"), ("foto", "Tomar una foto"), ("voz", "Decir en voz alta"), ("web", "Avisar a una dirección web")];
fn macros(a: &mut App, f: &mut Forma, d: &Value) {
    let (esc, son) = (escenas(d), sonidos(d));
    let (e0, s0, d0) = (esc.first().map_or(String::new(), |x| x.0.clone()), son.first().map_or(String::new(), |x| x.0.clone()), d["destinos"][0].s("id").to_string());
    // Cada tipo de paso nace con algo que ya funciona.
    let base: Rc<dyn Fn(&str) -> Value> = Rc::new(move |h| {
        let mut v = match h {
            "escena" => json!({ "dato": e0 }),
            "mudo" => json!({ "dato": s0, "on": true }),
            "volumen" => json!({ "dato": s0, "valor": 1 }),
            "esperar" => json!({ "segundos": 1 }),
            "destino" => json!({ "dato": d0, "on": true }),
            "transmitir" | "grabar" | "repeticion" => json!({ "on": true }),
            "voz" => json!({ "dato": "" }),
            "web" => json!({ "dato": "", "cuerpo": "" }),
            _ => json!({}),
        };
        v["hace"] = h.into();
        v
    });
    f.titulo("Botones y macros").nota("Cada botón hace sus pasos en orden. Sirve desde el panel Botones, un atajo, el celular, el chat o un Stream Deck con la orden --macro y su nombre.");
    for (i, m) in d.l("macros").iter().enumerate() {
        let id = m.s("id").to_string();
        let abierta = a.ajustes.macro_abierta == id;
        let (x, y, z) = (id.clone(), id.clone(), id.clone());
        f.fila(vec![
            color(u32::from_str_radix(m.s("color").trim_start_matches('#'), 16).unwrap_or(0x16e05a), move |a, c| a.ajuste(|d| d["macros"][i]["color"] = format!("#{c:06x}").into())),
            viva(m.s("nombre"), move |a, v| a.ajuste(|d| d["macros"][i]["nombre"] = v.into())),
            boton(if abierta { "Cerrar" } else { "Editar" }, move |a| a.ajustes.macro_abierta = if abierta { String::new() } else { x.clone() }).ancho(74.0),
            boton("Probar", move |a| a.accion("macro", json!({ "id": y }))).ancho(74.0),
            icono("cerrar", "Quitar", move |a| a.ajuste(|d| {
                lista(d, "macros").remove(i);
                d["atajos"].as_object_mut().map(|x| x.remove(&format!("macro:{z}")));
            })),
        ]);
        if !abierta {
            continue;
        }
        f.sangria = 14.0;
        let e0 = esc.first().map_or(String::new(), |x| x.0.clone());
        let mut l = vec![desplegable(m["cuando"].s("tipo"), fijas(&[("boton", "Solo cuando lo pulso"), ("escena", "Al entrar a una escena"), ("directo_inicia", "Al empezar a transmitir"), ("directo_termina", "Al terminar de transmitir"), ("graba_inicia", "Al empezar a grabar"), ("graba_termina", "Al terminar de grabar")]), move |a, v| a.ajuste(|d| d["macros"][i]["cuando"] = if v == "escena" { json!({ "tipo": v, "escena": e0 }) } else { json!({ "tipo": v }) }))];
        if m["cuando"]["tipo"] == "escena" {
            l.push(desplegable(m["cuando"].s("escena"), esc.clone(), move |a, v| a.ajuste(|d| d["macros"][i]["cuando"]["escena"] = v.into())));
        }
        f.fila(l);
        for (j, p) in m.l("pasos").iter().enumerate() {
            let pon = |k: &'static str| move |a: &mut App, v: Value| a.ajuste(|d| d["macros"][i]["pasos"][j][k] = v);
            let (dt, b) = (pon("dato"), base.clone());
            let dts = move |a: &mut App, v: &str| dt(a, v.trim().into());
            let hace = p.s("hace");
            let mut l = vec![tenue((j + 1).to_string()).ancho(14.0), desplegable(hace, fijas(&PASOS), move |a, v| a.ajuste(|d| d["macros"][i]["pasos"][j] = b(v)))];
            match hace {
                "escena" => l.push(desplegable(p.s("dato"), esc.clone(), dts)),
                "mudo" | "volumen" => l.push(desplegable(p.s("dato"), son.clone(), dts)),
                "destino" => l.push(desplegable(p.s("dato"), d.l("destinos").iter().map(|x| (x.s("id").into(), x.s("nombre").into())).collect(), dts)),
                "esperar" => { let q = pon("segundos"); l.extend([c("entrada").v(como_num(p.n("segundos"))).ancho(76.0).h(move |a, v| q(a, json!(de_num(v).unwrap_or(0.).clamp(0., 3600.)))), txt(t("segundos"))]) }
                "voz" => l.push(entrada(p.s("dato"), dts).ayuda(t("Texto"))),
                "web" => { let q = pon("cuerpo"); l.extend([entrada(p.s("dato"), dts).ayuda("https://…"), entrada(p.s("cuerpo"), move |a, v| q(a, v.into())).ayuda("{\"content\":\"…\"}")]) }
                _ => {}
            }
            if hace == "volumen" {
                let q = pon("valor");
                l.push(barra(p.n("valor").cbrt(), 0., 1., 0.01, move |a, v| q(a, json!(v.powi(3)))));
            }
            let sino = match hace { "mudo" => Some(("Silenciar", "Activar")), "repeticion" => Some(("Encender", "Apagar")), "transmitir" | "destino" | "grabar" => Some(("Empezar", "Detener")), _ => None };
            if let Some((s, n)) = sino {
                let v = p["on"].as_bool().map_or("", |x| if x { "true" } else { "false" });
                l.push(desplegable(v, fijas(&[("true", s), ("false", n), ("", "Cambiar al contrario")]), move |a, v| a.ajuste(|d| {
                    let p = d["macros"][i]["pasos"][j].as_object_mut().unwrap();
                    if v.is_empty() { p.remove("on"); } else { p.insert("on".into(), (v == "true").into()); }
                })));
            }
            l.push(icono("arriba", "Subir", move |a| a.ajuste(|d| lista(&mut d["macros"][i], "pasos").swap(j, j - 1))).no(j == 0));
            l.push(icono("cerrar", "Quitar", move |a| a.ajuste(|d| drop(lista(&mut d["macros"][i], "pasos").remove(j)))));
            f.fila(l);
        }
        let b = base.clone();
        f.fila(vec![boton("Agregar paso", move |a| a.ajuste(|d| lista(&mut d["macros"][i], "pasos").push(b("esperar"))))]);
        f.sangria = 0.0;
    }
    f.fila(vec![principal("Nuevo botón", move |a| {
        let id = uid();
        a.ajustes.macro_abierta = id.clone();
        a.ajuste(|d| {
            let n = d.l("macros").len() + 1;
            lista(d, "macros").push(json!({ "id": id, "nombre": tf("Botón {0}", &[&n.to_string()]), "color": "#16e05a", "cuando": { "tipo": "boton" }, "pasos": [base("escena")] }));
        });
    })]);
}
fn remoto(a: &mut App, f: &mut Forma, d: &Value) {
    let r = &d["remoto"];
    let (on, cel) = (r.si("on"), r.si("celular"));
    // Espera a que el cambio llegue antes de preguntar la dirección.
    let clave = format!("{on}{cel}{}", r["puerto"]);
    if a.ajustes.remoto_de != clave {
        a.ajustes.remoto_de = clave;
        a.ajustes.remoto = Value::Null;
        if on {
            luego(400, |a| leer_remoto(a, false));
        }
    }
    f.titulo("Control remoto");
    let (p, q, z) = (en("remoto", "on"), en("remoto", "celular"), en("remoto", "puerto"));
    f.check("Permitir que otros programas de este equipo controlen el estudio", on, move |a, v| p(a, v.into()));
    f.fila(vec![casilla(t("Permitir también mi celular, en la misma red wifi"), cel, move |a, v| q(a, v.into())).no(!on)]);
    if on && cel {
        f.aviso("Úsalo solo en la red de tu casa: quien tenga el código puede controlar tu transmisión. Windows puede preguntarte si permites el acceso a la red privada.");
    }
    f.campo("Puerto", numero(r.n("puerto"), 1024., 65535., 4747., move |a, v| z(a, num(v.round()))));
    let x = a.ajustes.remoto.clone();
    if !x.is_object() {
        return;
    }
    let ver = a.ajustes.ver_codigo;
    if cel {
        f.fila(vec![txt(t("Abre la cámara del celular y apunta al código."))]);
        if ver {
            f.fila(vec![Celda { num: x["qr"].n("lado"), ..c("qr").v(x["qr"].s("d")) }]);
        }
    }
    // Escondido hasta pedirlo: esta ventana puede estar saliendo en la transmisión.
    let url = x.s("url").to_string();
    f.fila(vec![boton(if ver { "Esconder el código" } else { "Mostrar el código" }, move |a| a.ajustes.ver_codigo = !ver), boton("Copiar dirección", { let url = url.clone(); move |a| { crate::ventana::al_portapapeles(&url); a.avisar("Dirección copiada.", false) } }), boton("Cambiar el código", |a| leer_remoto(a, true))]);
    if ver {
        f.fila(vec![txt(url)]);
    }
    f.grupo("Para programadores").nota("POST /api/accion · GET /api/estado · ws /ws\nAuthorization: Bearer …\n{\"accion\":\"escena\",\"datos\":{\"nombre\":\"Pausa\"}}");
}
fn leer_remoto(a: &mut App, nueva: bool) {
    a.pedir("datos_remoto", json!({ "nueva": nueva }), |a, r| match r {
        Ok(x) => a.ajustes.remoto = x,
        Err(e) => a.avisar(e, true),
    });
}
fn atajos(a: &mut App, f: &mut Forma, d: &Value) {
    f.titulo("Atajos").nota("Funcionan dentro de los juegos y con esta ventana cerrada. Pulsa Supr para borrar uno.");
    let mut l: Vec<(String, String)> = [("todo", "Empezar o detener todo"), ("transmitir", "Transmitir"), ("grabar", "Grabar"), ("pausar", "Pausar grabación"), ("guardar_repeticion", "Guardar repetición"), ("foto", "Tomar una foto")].map(|(k, n)| (k.into(), t(n))).to_vec();
    if d["atajos"]["mudo"].is_string() {
        l.push(("mudo".into(), t("Silenciar micrófono")));
    }
    l.extend(sonidos(d).into_iter().map(|(id, n)| (format!("mudo:{id}"), tf("Silenciar {0}", &[&n]))));
    l.extend(escenas(d).into_iter().map(|(id, n)| (format!("escena:{id}"), tf("Ir a {0}", &[&n]))));
    l.extend(d.l("macros").iter().map(|m| (format!("macro:{}", m.s("id")), m.s("nombre").into())));
    for (k, n) in l {
        let bonito = d["atajos"].s(&k).replace('+', " + ").replace("Key", "").replace("Digit", "");
        f.fila(vec![txt(n), c("tecla").v(bonito).ayuda(t("Pulsa la tecla")).ancho(220.0).h(move |a, v| poner_atajo(a, &k, v))]);
    }
    let _ = a;
}
fn poner_atajo(a: &mut App, que: &str, v: &str) {
    if v.is_empty() {
        return a.ajuste(|x| drop(x["atajos"].as_object_mut().map(|m| m.remove(que))));
    }
    let suelta = !v.contains('+');
    // Una letra suelta como atajo global impediría escribirla en cualquier programa.
    if suelta && ["Key", "Digit", "Space", "Enter", "Arrow"].iter().any(|p| v.starts_with(p)) {
        return a.avisar("Combina esa tecla con Ctrl, Alt o Shift.", false);
    }
    a.ajuste(|x| {
        let m = x["atajos"].as_object_mut().unwrap();
        m.retain(|_, y| y != v);
        m.insert(que.into(), v.into());
    });
}
fn perfiles(a: &mut App, f: &mut Forma, d: &Value, marcha: bool) {
    f.titulo("Perfiles y colecciones").nota("El perfil guarda cómo transmites: calidad, destinos y grabación. La colección guarda tus escenas y fuentes. Las claves nunca salen del almacén seguro.");
    for (k, n) in [("perfil", "Perfil"), ("coleccion", "Colección de escenas")] {
        f.grupo(n);
        let l = a.nombres_juego(k);
        for n in &l {
            let q = n.clone();
            f.fila(vec![txt(n), if d[k] == *n { tenue(t("En uso")).ancho(76.0) } else { boton("Usar", move |a| a.usar_juego(k, &q)).no(marcha).ancho(76.0) }]);
        }
        f.fila(vec![boton("Nuevo", move |a| a.crear_juego(k, false)).no(marcha), boton("Duplicar", move |a| a.crear_juego(k, true)).no(marcha), boton("Cambiar el nombre", move |a| a.renombrar_juego(k)), boton("Borrar", move |a| a.borrar_juego(k)).no(marcha || l.len() < 2), boton("Exportar", move |a| a.exportar_juego(k))]);
    }
    f.fila(vec![boton("Importar un archivo", App::importar_juego).no(marcha)]);
}
