//! L'icône de l'app (docs/etude/SECOND-CERVEAU.md §14, étape 9). `CORTEX_ICON` : un dossier où
//! tools/cortex/build.sh a mis `cortex.png` et `cortex.ico` (tools/cortex/icon.py).
//!
//! - `$OUT_DIR/icon.png` : l'icône de la fenêtre sur le bureau (src/main.rs) ; vide sans `CORTEX_ICON` ;
//! - Windows : les ressources de Cortex.exe (l'icône, que montrent l'Explorateur, le menu Démarrer et la barre des
//!   tâches, et les informations de version), compilées par windres (mingw-w64 : `x86_64-w64-mingw32-windres`, ou
//!   `WINDRES`) ou rc.exe (MSVC, s'il est dans le PATH ; sinon l'exe est fait sans elles).

use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

fn main() {
    println!("cargo:rerun-if-env-changed=CORTEX_ICON");
    println!("cargo:rerun-if-env-changed=WINDRES");
    let out = PathBuf::from(env::var("OUT_DIR").unwrap());
    let dir = env::var_os("CORTEX_ICON").map(PathBuf::from);
    let png = dir.as_ref().map(|d| d.join("cortex.png")).filter(|p| p.is_file());
    match &png {
        Some(p) => {
            println!("cargo:rerun-if-changed={}", p.display());
            fs::copy(p, out.join("icon.png")).unwrap();
        }
        None => fs::write(out.join("icon.png"), b"").unwrap(),
    }
    if env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("windows") {
        let ico = dir.as_ref().map(|d| d.join("cortex.ico")).filter(|p| p.is_file());
        resources(&out, ico.as_deref());
    }
}

fn resources(out: &Path, ico: Option<&Path>) {
    let v = env::var("CARGO_PKG_VERSION").unwrap();
    let n: Vec<u32> = v.split('.').map(|x| x.parse().unwrap_or(0)).chain([0, 0, 0]).take(4).collect();
    let mut rc = String::new();
    if let Some(ico) = ico {
        println!("cargo:rerun-if-changed={}", ico.display());
        rc += &format!("1 ICON \"{}\"\n", ico.to_string_lossy().replace('\\', "/"));
    }
    rc += &format!(
        "1 VERSIONINFO\nFILEVERSION {0},{1},{2},{3}\nPRODUCTVERSION {0},{1},{2},{3}\nFILEOS 0x40004\nFILETYPE 0x1\n\
BEGIN\n BLOCK \"StringFileInfo\"\n BEGIN\n  BLOCK \"040C04B0\"\n  BEGIN\n\
   VALUE \"CompanyName\", \"Korin OS\"\n   VALUE \"FileDescription\", \"Cortex\"\n   VALUE \"ProductName\", \"Cortex\"\n\
   VALUE \"FileVersion\", \"{v}\"\n   VALUE \"ProductVersion\", \"{v}\"\n   VALUE \"OriginalFilename\", \"Cortex.exe\"\n\
   VALUE \"InternalName\", \"cortex-app\"\n  END\n END\n BLOCK \"VarFileInfo\"\n BEGIN\n  VALUE \"Translation\", 0x40C, 1200\n END\nEND\n",
        n[0], n[1], n[2], n[3]
    );
    let src = out.join("cortex.rc");
    fs::write(&src, rc).unwrap();
    let msvc = env::var("CARGO_CFG_TARGET_ENV").as_deref() == Ok("msvc");
    let (obj, ok) = if msvc {
        let obj = out.join("cortex.res");
        let ok = Command::new("rc.exe").arg("/nologo").arg("/fo").arg(&obj).arg(&src).status().is_ok_and(|s| s.success());
        (obj, ok)
    } else {
        let obj = out.join("cortex-res.o");
        let windres = env::var("WINDRES").unwrap_or_else(|_| {
            let host = env::var("HOST").unwrap_or_default();
            if host.contains("windows") { "windres".into() } else { "x86_64-w64-mingw32-windres".into() }
        });
        let ok = Command::new(&windres).args(["-O", "coff", "-i"]).arg(&src).arg("-o").arg(&obj).status().is_ok_and(|s| s.success());
        (obj, ok)
    };
    if ok {
        println!("cargo:rustc-link-arg-bins={}", obj.display());
    } else {
        println!("cargo:warning=Cortex.exe sans icône ni version : windres ou rc.exe introuvable");
    }
}
