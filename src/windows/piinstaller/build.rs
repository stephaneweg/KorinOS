// La bibliothèque ext4 de Korin (src/lib/ext4), compilée pour la machine de l'installateur (Windows par mingw-w64,
// ou Linux pour les essais), avec le pont csrc/k4.c.
fn main() {
    let lib = "../../lib/ext4";
    for f in ["mkext4.c", "ext4r.c", "ext4w.c", "mkext4.h", "ext4r.h", "ext4w.h"] {
        println!("cargo:rerun-if-changed={lib}/{f}");
    }
    println!("cargo:rerun-if-changed=csrc/k4.c");
    cc::Build::new()
        .file(format!("{lib}/mkext4.c"))
        .file(format!("{lib}/ext4r.c"))
        .file(format!("{lib}/ext4w.c"))
        .file("csrc/k4.c")
        .flag_if_supported("-std=gnu11")
        .warnings(false)
        .opt_level(2)
        .compile("korinext4");
}
