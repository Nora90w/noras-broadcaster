use std::{env, fs, path::Path};
const IDIOMAS: [&str; 9] = ["en", "pt", "fr", "de", "it", "pl", "tr", "ru", "id"];
fn main() {
    // Los diccionarios son los mismos de la otra ventana. Para que pesen menos, los textos en español van una sola vez.
    let dir = "../src/nucleo/textos";
    println!("cargo:rerun-if-changed={dir}");
    let leer = |i: &str| -> serde_json::Map<String, serde_json::Value> { serde_json::from_str(&fs::read_to_string(format!("{dir}/{i}.json")).unwrap()).unwrap() };
    let claves: Vec<String> = leer("en").keys().cloned().collect();
    let sale = env::var("OUT_DIR").unwrap();
    let mut codigo = format!("const CLAVES: &str = {:?};\nconst TEXTOS: [(&str, &str); {}] = [\n", claves.join("\n"), IDIOMAS.len());
    for i in IDIOMAS {
        let m = leer(i);
        let l: Vec<&str> = claves.iter().map(|k| m.get(k).and_then(|v| v.as_str()).unwrap_or_else(|| panic!("a {i} le falta: {k}"))).collect();
        codigo += &format!("    ({i:?}, {:?}),\n", l.join("\n"));
    }
    fs::write(Path::new(&sale).join("textos.rs"), codigo + "];\n").unwrap();
    slint_build::compile_with_config("ui/ventana.slint", slint_build::CompilerConfiguration::new().with_style("fluent-dark".into())).unwrap();
}
