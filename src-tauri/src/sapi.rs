//! Las voces de Windows, preparadas en memoria. Un solo hilo las deja abiertas: abrirlas de nuevo con cada mensaje era lo
//! que hacía hablar tarde al bot. El silencio que Windows agrega al empezar y al terminar se recorta.
use std::sync::mpsc::{channel, Sender};
use std::sync::Mutex;
use std::time::Duration;
use windows::core::{GUID, HSTRING};
use windows::Win32::Media::Audio::{WAVEFORMATEX, WAVE_FORMAT_PCM};
use windows::Win32::Media::Speech::{ISpStream, ISpVoice, SpStream, SpVoice, SPF_IS_NOT_XML};
use windows::Win32::System::Com::{CoCreateInstance, CoInitializeEx, CLSCTX_ALL, COINIT_MULTITHREADED, STREAM_SEEK_END, STREAM_SEEK_SET};
use windows::Win32::System::Threading::{GetCurrentThread, SetThreadPriority, THREAD_PRIORITY_ABOVE_NORMAL};
use windows::Win32::UI::Shell::SHCreateMemStream;

const HZ: u32 = 22050;
/// SPDFID_WaveFormatEx, que la biblioteca de Windows para Rust no trae.
const ONDA: GUID = GUID::from_u128(0xc31adbae_527f_4ff5_a230_f62bb61ff70c);
struct Pide {
    texto: String,
    vel: f32,
    voz: Option<String>,
    sale: Sender<Result<Vec<u8>, String>>,
}
static HILO: Mutex<Option<Sender<Pide>>> = Mutex::new(None);

/// El texto como WAV de 16 bits y un canal. Si Windows no responde, falla en vez de dejar esperando a los demás mensajes.
pub fn wav(texto: &str, vel: f32, voz: Option<&str>) -> Result<Vec<u8>, String> {
    let (sale, llega) = channel();
    let mut p = Pide { texto: texto.into(), vel, voz: voz.map(String::from), sale };
    {
        let mut h = HILO.lock().unwrap();
        if let Some(t) = h.as_ref() {
            match t.send(p) {
                Ok(()) => return recibir(llega, &mut h),
                Err(e) => p = e.0,
            }
        }
        let (t, r) = channel::<Pide>();
        std::thread::spawn(move || {
            let mut abierta: Option<(Option<String>, ISpVoice)> = None;
            unsafe {
                let _ = CoInitializeEx(None, COINIT_MULTITHREADED);
                let _ = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
            }
            for p in r {
                let hecho = decir(&mut abierta, &p).map_err(|e| e.message());
                if hecho.is_err() {
                    abierta = None;
                }
                let _ = p.sale.send(hecho);
            }
        });
        let _ = t.send(p);
        *h = Some(t);
        recibir(llega, &mut h)
    }
}
fn recibir(llega: std::sync::mpsc::Receiver<Result<Vec<u8>, String>>, hilo: &mut Option<Sender<Pide>>) -> Result<Vec<u8>, String> {
    llega.recv_timeout(Duration::from_secs(8)).unwrap_or_else(|_| {
        *hilo = None; // la próxima vez empieza con otro hilo
        Err("La voz de Windows no respondió.".into())
    })
}
fn decir(abierta: &mut Option<(Option<String>, ISpVoice)>, p: &Pide) -> windows::core::Result<Vec<u8>> {
    unsafe {
        if abierta.as_ref().is_none_or(|a| a.0 != p.voz) {
            let v: ISpVoice = CoCreateInstance(&SpVoice, None, CLSCTX_ALL)?;
            if let Some(f) = p.voz.as_ref().and_then(|c| super::chat::fichas().into_iter().find(|f| f.0 == *c)) {
                v.SetVoice(&f.2)?;
            }
            *abierta = Some((p.voz.clone(), v));
        }
        let v = &abierta.as_ref().unwrap().1;
        let nada = || windows::core::Error::from(windows::Win32::Foundation::E_OUTOFMEMORY);
        let memoria = SHCreateMemStream(None).ok_or_else(nada)?;
        let formato = WAVEFORMATEX { wFormatTag: WAVE_FORMAT_PCM as u16, nChannels: 1, nSamplesPerSec: HZ, nAvgBytesPerSec: HZ * 2, nBlockAlign: 2, wBitsPerSample: 16, cbSize: 0 };
        let salida: ISpStream = CoCreateInstance(&SpStream, None, CLSCTX_ALL)?;
        salida.SetBaseStream(&memoria, &ONDA, &formato)?;
        v.SetOutput(&salida, true)?;
        v.SetRate(paso(p.vel))?;
        v.SetVolume(100)?;
        // Sin SPF_ASYNC: vuelve cuando todo el sonido está en la memoria.
        v.Speak(&HSTRING::from(&p.texto), SPF_IS_NOT_XML.0 as u32, None)?;
        let mut largo = 0;
        memoria.Seek(0, STREAM_SEEK_END, Some(&mut largo))?;
        memoria.Seek(0, STREAM_SEEK_SET, None)?;
        let mut b = vec![0u8; largo as usize];
        let mut n = 0;
        memoria.Read(b.as_mut_ptr() as _, b.len() as u32, Some(&mut n)).ok()?;
        b.truncate(n as usize);
        Ok(super::voz::con_cabecera(super::voz::recortar(&b, HZ), HZ))
    }
}
/// La velocidad como la cuenta Windows: de -10 (un tercio) a 10 (el triple).
fn paso(vel: f32) -> i32 {
    (10.0 * vel.max(0.1).ln() / 3f32.ln()).round().clamp(-10.0, 10.0) as i32
}
