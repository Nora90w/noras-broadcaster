use std::{collections::BTreeMap, env, fs, path::Path};
/// Lo que se ve fuera de las ventanas: el menú junto al reloj y la página del celular.
const CORTOS: [&str; 27] = ["Abrir Nora's Broadcaster", "Botones", "Conectando…", "Control", "Detener directo", "Detener grabación", "Detener transmisión y grabación", "EN VIVO", "El código cambió. Escanéalo otra vez.", "Escanea otra vez el código desde la app", "Escenas", "Falta la clave o no es correcta.", "Esa escena no existe.", "Esa macro no existe.", "Activa al menos un destino para transmitir.", "Grabando", "Grabar", "Guardar repetición", "Listo", "Salir", "Se escucha", "Silenciado", "Sin conexión. Reintentando…", "Sonido", "Toca otra vez", "Tomar foto", "Transmitir"];
fn main() {
    let dir = "../src/nucleo/textos";
    println!("cargo:rerun-if-changed={dir}");
    println!("cargo:rerun-if-changed=build.rs");
    let mut todos: BTreeMap<String, BTreeMap<&str, String>> = BTreeMap::new();
    for f in fs::read_dir(dir).unwrap().flatten() {
        let m: BTreeMap<String, String> = serde_json::from_str(&fs::read_to_string(f.path()).unwrap()).unwrap();
        let i = f.path().file_stem().unwrap().to_string_lossy().into_owned();
        todos.insert(i.clone(), CORTOS.iter().map(|k| (*k, m.get(*k).unwrap_or_else(|| panic!("a {i} le falta: {k}")).clone())).collect());
    }
    fs::write(Path::new(&env::var("OUT_DIR").unwrap()).join("cortos.json"), serde_json::to_string(&todos).unwrap()).unwrap();
    tauri_build::build()
}
