//! Chat de cada sitio. Kick, TikTok y YouTube se leen desde su propia página, abierta en una ventana sin permisos.
use serde_json::{json, Value};
use std::sync::atomic::{AtomicU64, Ordering::Relaxed};
use tauri::{AppHandle, Emitter, Manager, WebviewUrl, WebviewWindowBuilder};

/// Dirección del chat oficial de cada sitio. Solo acepta nombres e ids simples.
fn chat_url(site: &str, name: &str) -> Option<String> {
    let last = name.trim().split(['?', '&', '#']).next()?.trim_end_matches('/').rsplit('/').next()?;
    let ok = !last.is_empty() && last.len() < 64 && last.chars().all(|c| c.is_ascii_alphanumeric() || "_-".contains(c));
    match site {
        "twitch" if ok => Some(format!("https://www.twitch.tv/popout/{last}/chat")),
        "kick" if ok => Some(format!("https://kick.com/popout/{last}/chat")),
        "tiktok" if last == "live" && name.contains('@') => chat_url(site, name.trim().split("/live").next()?),
        "tiktok" if !last.trim_start_matches('@').is_empty()
            && last.trim_start_matches('@').chars().all(|c| c.is_ascii_alphanumeric() || "_.".contains(c)) =>
        {
            Some(format!("https://www.tiktok.com/@{}/live", last.trim_start_matches('@')))
        }
        "youtube" if ok => {
            // Admite youtube.com/watch?v=ID&t=1, youtu.be/ID, youtube.com/live/ID o el ID solo.
            let id = name.split("v=").nth(1).map_or(last, |v| v.split('&').next().unwrap_or(last));
            let ok = !id.is_empty() && id.chars().all(|c| c.is_ascii_alphanumeric() || "_-".contains(c));
            ok.then(|| format!("https://www.youtube.com/live_chat?is_popout=1&v={id}"))
        }
        _ => None,
    }
}
/// Abre el chat oficial en el navegador de siempre, donde la persona ya tiene su cuenta abierta. Dentro de la app no se puede
/// entrar: Google y otros sitios rechazan las ventanas incrustadas.
#[tauri::command]
pub async fn responder_chat(site: String, name: String) -> Result<(), String> {
    let link = name.contains("v=") || name.contains("youtu.be/") || name.contains("/live/");
    let name = if site == "youtube" && !link { youtube_live(&name).await? } else { name };
    let url = chat_url(&site, &name).ok_or("No reconozco ese canal o enlace.")?;
    crate::abrir(&url).ok_or("No pude abrir el navegador.".into())
}
/// Abre la página del chat fuera de la vista. `ver` la trae a la pantalla, por si el sitio pide algo.
#[tauri::command]
pub async fn open_chat(app: AppHandle, site: String, name: String, ver: bool) -> Result<(), String> {
    let label = format!("web-{site}");
    if let Some(w) = app.get_webview_window(&label).filter(|_| ver) {
        let _ = w.center();
        memoria(&w, false);
        return w.set_focus().map_err(|e| e.to_string());
    }
    let link = name.contains("v=") || name.contains("youtu.be/") || name.contains("/live/");
    let name = if site == "youtube" && !link { youtube_live(&name).await? } else { name };
    let url = chat_url(&site, &name).ok_or("No reconozco ese canal o enlace.")?;
    if let Some(w) = app.get_webview_window(&label) {
        w.destroy().map_err(|e| e.to_string())?;
    }
    // La página externa no tiene permisos: solo se le escucha a través del título.
    let w = WebviewWindowBuilder::new(&app, &label, WebviewUrl::External(url.parse().map_err(|_| "No reconozco ese enlace.")?))
        .title(format!("Chat de {site} - Nora's Broadcaster"))
        .additional_browser_args(&crate::navegador())
        .inner_size(440.0, 680.0)
        .skip_taskbar(true)
        .focused(false)
        .visible(false)
        .initialization_script(include_str!("lector.js"))
        .on_document_title_changed(|w, t| {
            if let Some(v) = t.strip_prefix("NORA").filter(|t| t.len() < 40_000).and_then(|j| serde_json::from_str::<ChatBatch>(j).ok()) {
                let _ = w.app_handle().emit("crudo", v);
            }
        })
        .build()
        .map_err(|e| e.to_string())?;
    if ver {
        return w.show().map_err(|e| e.to_string());
    }
    apartar(&w);
    w.show().map_err(|e| e.to_string())?;
    apartar(&w);
    memoria(&w, true);
    Ok(())
}
/// Le pide a la página que suelte la memoria que no usa. Sigue leyendo el chat igual.
#[cfg(windows)]
fn memoria(w: &tauri::WebviewWindow, poca: bool) {
    use webview2_com::Microsoft::Web::WebView2::Win32::{ICoreWebView2_19, COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW, COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL};
    use windows_core::Interface;
    let _ = w.with_webview(move |v| unsafe {
        // Un WebView2 viejo no lo tiene: queda como estaba.
        if let Ok(p) = v.controller().CoreWebView2().and_then(|x| x.cast::<ICoreWebView2_19>()) {
            let _ = p.SetMemoryUsageTargetLevel(if poca { COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW } else { COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL });
        }
    });
}
#[cfg(not(windows))]
fn memoria(_: &tauri::WebviewWindow, _: bool) {}
fn apartar(w: &tauri::WebviewWindow) {
    let _ = w.set_position(tauri::PhysicalPosition::new(-6000, 0));
}
pub fn cerrar_todos(app: &AppHandle) {
    app.webview_windows().values().filter(|w| w.label().starts_with("web-")).for_each(|w| drop(w.destroy()));
}
/// Cerrar la página de un chat solo la aparta: el lector la necesita.
pub fn al_cerrar(w: &tauri::Window, e: &tauri::WindowEvent) {
    if let tauri::WindowEvent::CloseRequested { api, .. } = e {
        // Twitch y Kick no la necesitan: se leen por su propia conexión.
        if matches!(w.label(), "web-twitch" | "web-kick") {
            let _ = w.app_handle().emit("pagina-cerrada", w.label());
            return;
        }
        api.prevent_close();
        let _ = w.set_position(tauri::PhysicalPosition::new(-6000, 0));
    }
}
#[derive(serde::Serialize, serde::Deserialize, Clone)]
struct ChatMsg {
    user: String,
    text: String,
    #[serde(default)]
    role: String,
    #[serde(default)]
    event: String,
    #[serde(default)]
    kind: String,
    #[serde(default)]
    amount: f64,
    #[serde(default)]
    old: bool,
}
#[derive(serde::Serialize, serde::Deserialize, Clone)]
struct ChatBatch {
    site: String,
    #[serde(default)]
    estado: String,
    m: Vec<ChatMsg>,
}
#[tauri::command]
pub fn close_chat(app: AppHandle, site: String, oculta: Option<bool>) {
    // Con `oculta` no se cierra la que la persona está mirando.
    let lejos = |w: &tauri::WebviewWindow| w.outer_position().map_or(true, |p| p.x < -4000);
    if let Some(w) = app.get_webview_window(&format!("web-{site}")).filter(|w| oculta != Some(true) || lejos(w)) {
        let _ = w.destroy();
    }
}
static CALLAR: AtomicU64 = AtomicU64::new(0);
/// Corta lo que se esté diciendo.
#[tauri::command]
pub fn callar() {
    CALLAR.fetch_add(1, Relaxed);
}
/// Voz del sistema. En Windows es el respaldo: lo normal es que hable la propia ventana.
#[tauri::command]
pub async fn speak(text: String, rate: f32, volume: f32, voz: Option<String>) -> Result<(), String> {
    let turno = CALLAR.load(Relaxed);
    #[cfg(windows)]
    {
        let (t, v) = (text.clone(), voz.clone());
        if tauri::async_runtime::spawn_blocking(move || crate::voz::de_windows(&t, rate, volume, v.as_deref())).await.is_ok_and(|r| r.is_ok()) {
            return Ok(());
        }
    }
    tauri::async_runtime::spawn_blocking(move || hablar(&text, rate, volume, voz.as_deref(), &|| CALLAR.load(Relaxed) != turno)).await.map_err(|e| e.to_string())?
}
pub fn voz(text: &str, rate: f32, volume: f32, corta: &dyn Fn() -> bool) -> Result<(), String> {
    hablar(text, rate, volume, None, corta)
}
/// Las voces instaladas en el sistema, con su idioma. Son las mismas que ofrece el navegador de Windows.
pub fn voces_sistema() -> Value {
    #[cfg(windows)]
    return fichas().into_iter().map(|(n, i, _)| json!({ "name": n, "lang": i })).collect();
    #[cfg(not(windows))]
    json!([])
}
#[cfg(windows)]
pub fn fichas() -> Vec<(String, String, windows::Win32::Media::Speech::ISpObjectToken)> {
    use windows::core::w;
    use windows::Win32::Globalization::LCIDToLocaleName;
    use windows::Win32::Media::Speech::{ISpObjectTokenCategory, SpObjectTokenCategory};
    use windows::Win32::System::Com::{CoCreateInstance, CoInitializeEx, CoTaskMemFree, CLSCTX_ALL, COINIT_MULTITHREADED};
    let mut l = vec![];
    // Primero las modernas; las de siempre completan.
    for casa in [w!("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices"), w!("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices")] {
        let _ = (|| -> windows::core::Result<()> {
            unsafe {
                let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
                let c: ISpObjectTokenCategory = CoCreateInstance(&SpObjectTokenCategory, None, CLSCTX_ALL)?;
                c.SetId(casa, false)?;
                let e = c.EnumTokens(None, None)?;
                let mut n = 0;
                e.GetCount(&mut n)?;
                for i in 0..n {
                    let ficha = e.Item(i)?;
                    let p = ficha.GetStringValue(None)?;
                    let nombre = p.to_string().unwrap_or_default();
                    CoTaskMemFree(Some(p.0 as _));
                    let idioma = ficha.OpenKey(w!("Attributes")).and_then(|a| a.GetStringValue(w!("Language"))).map(|p| {
                        let t = p.to_string().unwrap_or_default();
                        CoTaskMemFree(Some(p.0 as _));
                        let mut b = [0u16; 85];
                        let n = LCIDToLocaleName(u32::from_str_radix(t.split(';').next().unwrap_or(""), 16).unwrap_or(0), Some(&mut b), 0);
                        String::from_utf16_lossy(&b[..(n.max(1) - 1) as usize])
                    });
                    if !l.iter().any(|x: &(String, String, _)| x.0 == nombre) {
                        l.push((nombre, idioma.unwrap_or_default(), ficha));
                    }
                }
            }
            Ok(())
        })();
    }
    l
}
#[cfg(windows)]
fn hablar(text: &str, rate: f32, volume: f32, cual: Option<&str>, corta: &dyn Fn() -> bool) -> Result<(), String> {
    use windows::core::{Interface, HSTRING};
    use windows::Win32::Foundation::S_OK;
    use windows::Win32::Media::Speech::{ISpVoice, SpVoice, SPF_ASYNC, SPF_IS_NOT_XML, SPF_PURGEBEFORESPEAK};
    use windows::Win32::System::Com::{CoCreateInstance, CoInitializeEx, CLSCTX_ALL, COINIT_MULTITHREADED};
    let hacer = || -> windows::core::Result<()> {
        unsafe {
            let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
            let v: ISpVoice = CoCreateInstance(&SpVoice, None, CLSCTX_ALL)?;
            if let Some(f) = cual.and_then(|c| fichas().into_iter().find(|f| f.0 == c)) {
                v.SetVoice(&f.2)?;
            }
            v.SetRate(((rate - 1.0) * 8.0).clamp(-10.0, 10.0) as i32)?;
            v.SetVolume((volume * 100.0).clamp(0.0, 100.0) as u16)?;
            v.Speak(&HSTRING::from(text), (SPF_ASYNC.0 | SPF_IS_NOT_XML.0) as u32, None)?;
            for _ in 0..450 {
                // La versión cómoda de esta llamada no distingue «terminó» de «sigue hablando».
                if (v.vtable().WaitUntilDone)(v.as_raw(), 100) == S_OK {
                    return Ok(());
                }
                if corta() {
                    break;
                }
            }
            v.Speak(&HSTRING::new(), SPF_PURGEBEFORESPEAK.0 as u32, None)
        }
    };
    hacer().map_err(|e| format!("Windows no tiene una voz que funcione. Instala una en Configuración, Hora e idioma, Voz. ({})", e.message()))
}
#[cfg(not(windows))]
fn hablar(text: &str, rate: f32, volume: f32, _: Option<&str>, corta: &dyn Fn() -> bool) -> Result<(), String> {
    let mut p = std::process::Command::new("spd-say")
        .args(["-w", "-l", "es", "-r", &format!("{}", ((rate - 1.0) * 100.0) as i32), "-i", &format!("{}", ((volume - 1.0) * 100.0) as i32), "--", text])
        .spawn()
        .map_err(|_| "Instala speech-dispatcher para que el bot pueda hablar.".to_string())?;
    for _ in 0..450 {
        match p.try_wait() {
            Ok(Some(e)) if e.success() => return Ok(()),
            Ok(Some(_)) => return Err("El sistema no tiene ninguna voz instalada.".into()),
            _ => {}
        }
        if corta() {
            let _ = std::process::Command::new("spd-say").arg("-C").status();
            break;
        }
        std::thread::sleep(std::time::Duration::from_millis(100));
    }
    let _ = p.kill();
    let _ = p.wait();
    Ok(())
}

/// Identificador de la app para los sitios. No lleva ningún dato de la persona.
const AGENTE: &str = concat!("NorasBroadcaster/", env!("CARGO_PKG_VERSION"));
/// Clave pública de la conexión de chat que usa la página de Kick. Si Kick la cambia, se le pregunta la nueva.
const KICK: (&str, &str) = ("34bf7a0ff419a2a775b9", "us2");
/// Sala y dirección del chat de un canal de Kick. Con `otra` no se fía de la clave conocida.
#[tauri::command]
pub async fn kick_datos(name: String, otra: bool) -> Result<Value, String> {
    let canal = chat_url("kick", &name).and_then(|u| u.split('/').nth(4).map(str::to_lowercase)).ok_or("No reconozco ese canal de Kick.")?;
    let web = std::env::var("NORA_KICK").unwrap_or_else(|_| "https://kick.com".into());
    let c = reqwest::Client::builder().user_agent(AGENTE).timeout(std::time::Duration::from_secs(12)).build().map_err(|e| e.to_string())?;
    let existe = std::sync::atomic::AtomicBool::new(true);
    let pedir = |r: reqwest::RequestBuilder| async {
        let r = r.header("Accept", "application/json").send().await.ok()?;
        existe.store(r.status() != 404, Relaxed);
        serde_json::from_str::<Value>(&r.error_for_status().ok()?.text().await.ok()?).ok()
    };
    // Kick acepta «_» y «-» como lo mismo, pero su dirección lleva guion.
    let mut v = pedir(c.get(format!("{web}/api/v2/channels/{canal}"))).await;
    if v.is_none() && canal.contains('_') {
        v = pedir(c.get(format!("{web}/api/v2/channels/{}", canal.replace('_', "-")))).await;
    }
    let v = v.ok_or_else(|| if existe.load(Relaxed) { "Kick no respondió." } else { "Ese canal de Kick no existe." })?;
    let (id, sala) = (v["id"].as_u64().ok_or("Ese canal de Kick no existe.")?, v["chatroom"]["id"].as_u64().ok_or("Ese canal de Kick no tiene chat.")?);
    let (mut clave, mut zona) = (KICK.0.to_string(), KICK.1.to_string());
    if otra {
        let base = std::env::var("NORA_KICK").unwrap_or_else(|_| "https://web.kick.com".into());
        let cuerpo = json!({ "client": { "id": format!("{:x}", std::process::id()), "type": "web" }, "capabilities": { "accepted_providers": [{ "provider": "pusher" }] } });
        let r = pedir(c.post(format!("{base}/api/v1/realtime/channels/{id}/chat/connection")).header("Content-Type", "application/json").body(cuerpo.to_string())).await.unwrap_or_default();
        let limpio = |s: &str| !s.is_empty() && s.len() < 64 && s.chars().all(|c| c.is_ascii_alphanumeric() || c == '-');
        if let Some(p) = r["data"]["connections"].as_array().into_iter().flatten().find(|p| p["provider"] == "pusher") {
            let (k, z) = (p["credentials"]["app_key"].as_str().unwrap_or(""), p["credentials"]["cluster"].as_str().unwrap_or(""));
            if limpio(k) && limpio(z) {
                (clave, zona) = (k.into(), z.into());
            }
        }
    }
    let viejos = pedir(c.get(format!("{web}/api/v2/channels/{id}/messages"))).await.unwrap_or_default();
    let mut mensajes = viejos["data"]["messages"].as_array().cloned().unwrap_or_default();
    // Llegan del más nuevo al más viejo.
    mensajes.truncate(15);
    mensajes.reverse();
    let ws = std::env::var("NORA_KICK_WS").unwrap_or_else(|_| format!("wss://ws-{zona}.pusher.com"));
    Ok(json!({ "sala": sala, "canal": id, "url": format!("{ws}/app/{clave}?protocol=7&client=js&version=8.4.0&flash=false"), "mensajes": mensajes }))
}
/// El directo que un canal de YouTube tiene ahora mismo.
#[tauri::command]
pub async fn youtube_directo(name: String) -> Result<String, String> {
    youtube_live(&name).await
}

/// Dice si una cuenta de TikTok está en vivo sin abrir su página, que gasta mucha más memoria.
#[tauri::command]
pub async fn tiktok_vivo(name: String) -> Result<bool, String> {
    let url = chat_url("tiktok", &name).ok_or("No reconozco esa cuenta de TikTok.")?;
    let r = async { reqwest::Client::builder().user_agent(AGENTE).timeout(std::time::Duration::from_secs(15)).build()?.get(url).send().await?.error_for_status()?.text().await };
    en_vivo(&r.await.map_err(|e| e.to_string())?).ok_or_else(|| "TikTok no dijo si está en vivo.".into())
}
/// TikTok marca con 2 el directo encendido, con 3 el que está en pausa y con 4 el terminado. Con otro número todavía no hay chat que leer.
fn en_vivo(html: &str) -> Option<bool> {
    let j = html.split_once("id=\"SIGI_STATE\"")?.1.split_once('>')?.1.split_once("</script>")?.0;
    let v: Value = serde_json::from_str(j).ok()?;
    let u = &v["LiveRoom"]["liveRoomUserInfo"];
    let s = u["liveRoom"]["status"].as_i64().or_else(|| u["user"]["status"].as_i64())?;
    Some(s == 2 || s == 3)
}

/// Busca el directo de un canal de YouTube a partir de su nombre, sin cuenta ni clave.
async fn youtube_live(name: &str) -> Result<String, String> {
    let name = name.trim().trim_end_matches('/');
    let path = match name.split_once("youtube.com/") {
        Some((_, p)) => p.trim_end_matches("/live").to_string(),
        None if name.starts_with("UC") && name.len() == 24 => format!("channel/{name}"),
        None => format!("@{}", name.trim_start_matches('@').replace(' ', "")),
    };
    if !path.chars().all(|c| c.is_alphanumeric() || "@/_-.%".contains(c)) {
        return Err("No reconozco ese canal de YouTube.".into());
    }
    let html = async {
        // SOCS evita la página de cookies que YouTube pone en algunos países.
        reqwest::Client::new().get(format!("https://www.youtube.com/{path}/live")).header("Cookie", "SOCS=CAI").header("Accept-Language", "es").header("User-Agent", "Mozilla/5.0").timeout(std::time::Duration::from_secs(15)).send().await?.error_for_status()?.text().await
    }
    .await
    .map_err(|e: reqwest::Error| if e.status().is_some_and(|s| s == 404) { "Ese canal de YouTube no existe.".to_string() } else { "No pude consultar YouTube. Revisa tu conexión.".into() })?;
    live_id(&html).ok_or_else(|| "El canal no está en vivo. El chat aparece solo cuando empiece.".into())
}
fn live_id(html: &str) -> Option<String> {
    let id = html.split_once("<link rel=\"canonical\" href=\"https://www.youtube.com/watch?v=")?.1.split('"').next()?;
    (id.len() == 11).then(|| id.to_string())
}

#[cfg(test)]
mod tests {
    use super::{chat_url, en_vivo, live_id};
    #[test]
    fn enlaces_de_chat() {
        let yt = Some("https://www.youtube.com/live_chat?is_popout=1&v=abc_123-XYZ".to_string());
        for u in ["abc_123-XYZ", "https://youtu.be/abc_123-XYZ?t=3", "https://www.youtube.com/watch?v=abc_123-XYZ&t=3", "https://youtube.com/live/abc_123-XYZ?feature=share"] {
            assert_eq!(chat_url("youtube", u), yt, "{u}");
        }
        assert_eq!(chat_url("kick", "https://kick.com/nora").unwrap(), "https://kick.com/popout/nora/chat");
        assert!(chat_url("kick", "a b<script>").is_none());
        assert_eq!(chat_url("tiktok", "@nora.90").unwrap(), "https://www.tiktok.com/@nora.90/live");
        assert_eq!(chat_url("tiktok", "https://www.tiktok.com/@nora.90/live").unwrap(), "https://www.tiktok.com/@nora.90/live");
        assert!(chat_url("otro", "nora").is_none());
    }
    #[test]
    fn tiktok_en_vivo() {
        let p = |s: &str| en_vivo(&format!(r#"<script id="SIGI_STATE" type="application/json">{s}</script>"#));
        assert_eq!(p(r#"{"LiveRoom":{"liveRoomUserInfo":{"user":{"status":4},"liveRoom":{"status":4}}}}"#), Some(false));
        assert_eq!(p(r#"{"LiveRoom":{"liveRoomUserInfo":{"user":{"status":2},"liveRoom":{"status":2}}}}"#), Some(true));
        assert_eq!(p("{}"), None);
        assert_eq!(en_vivo("<html>captcha</html>"), None);
    }
    #[test]
    fn directo_de_un_canal() {
        assert_eq!(live_id(r#"<link rel="canonical" href="https://www.youtube.com/watch?v=abc_123-XYZ"><x>"#).unwrap(), "abc_123-XYZ");
        assert!(live_id(r#"<link rel="canonical" href="https://www.youtube.com/channel/UCxyz">"#).is_none());
    }
}
