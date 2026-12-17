//! korin-pi-card : le moteur de l'installateur en ligne de commande (essais ; aussi sous Windows).
//!
//!   korin-pi-card --image carte.img --size 8G --tree build/sdroot --boot build/pkgboot [réglages]
//!   korin-pi-card --image carte.img --size 8G [--repo URL|DOSSIER] [--pkg nom,nom] [réglages]
//!   korin-pi-card --list [--repo URL|DOSSIER]         les paquets du dépôt
//!   korin-pi-card --pc-key --image cle.img --size 512M [--repo …] [--zip FICHIER]   la clé d'installation du PC
//! Réglages : --user NOM --fullname "Nom" --password MDP (ou KORIN_PW) --host NOM --lang fr --keyb BE
//!            --no-autologin --standard --wifi SSID --wifi-key CLE --wifi-country BE
//! Sous Windows, --disk N écrit le disque \\.\PhysicalDriveN (amovible seulement ; tout y est effacé, --yes).

use korin_pi_installer::card::{self, Event, Source};
use korin_pi_installer::pckey;
use korin_pi_installer::dev::{BlockDev, FileDev};
use korin_pi_installer::pkg::{Repo, REPO};
use korin_pi_installer::settings::Settings;

const USAGE: &str = "korin-pi-card : la carte du Raspberry Pi pour Korin OS, en ligne de commande

  korin-pi-card --list [--repo URL|DOSSIER]                  les paquets du dépôt
  korin-pi-card --disks                                      Windows : les disques proposés, et les autres avec la raison
  korin-pi-card --disk N --yes [--pkg nom,nom] [réglages]    Windows : le disque amovible N (tout est effacé)
  korin-pi-card --image carte.img --size 8G [--pkg …] [réglages]   une image (essais)
  korin-pi-card --image carte.img --tree build/sdroot --boot build/pkgboot   une carte construite (essais)
  korin-pi-card --pc-key --disk N --yes | --image cle.img --size 512M [--zip FICHIER]
                                     la clé USB d'installation du PC (l'image de la fiche signée pc/installkey.txt ;
                                     --zip : ce zip-là au lieu du téléchargement, vérifié de même)

Réglages : --user NOM --fullname \"Nom\" --password MDP (ou KORIN_PW) --root-password MDP --host NOM
           --lang fr|en --keyb BE|BE-COMMA|FR|US --no-autologin --standard
           --wifi SSID --wifi-key CLE --wifi-country BE
           --model pi4|pi5 (l'index des paquets du modèle, pi4 par défaut)";

fn parse_size(s: &str) -> Option<u64> {
    let (n, m) = match s.chars().last()? {
        'G' | 'g' => (&s[..s.len() - 1], 1u64 << 30),
        'M' | 'm' => (&s[..s.len() - 1], 1 << 20),
        _ => (s, 1),
    };
    n.parse::<u64>().ok().map(|v| v * m)
}

/// le support : --image FICHIER (--size) ou, sous Windows, --disk N --yes (amovible seulement)
fn open_dev(get: &dyn Fn(&str) -> Option<String>, has: &dyn Fn(&str) -> bool) -> Box<dyn BlockDev> {
    if let Some(img) = get("--image") {
        let size = get("--size").and_then(|s| parse_size(&s)).unwrap_or(8 << 30);
        return match FileDev::create(&img, size) {
            Ok(d) => Box::new(d),
            Err(e) => {
                eprintln!("korin-pi-card : {img} : {e}");
                std::process::exit(1);
            }
        };
    }
    #[cfg(windows)]
    {
        let n: u32 = get("--disk").and_then(|s| s.parse().ok()).unwrap_or_else(|| {
            eprintln!("korin-pi-card : --image FICHIER ou --disk N");
            std::process::exit(2)
        });
        if !has("--yes") {
            eprintln!("korin-pi-card : --disk efface tout le disque : ajouter --yes");
            std::process::exit(2);
        }
        match korin_pi_installer::disk::open_removable(n) {
            Ok(d) => Box::new(d),
            Err(e) => {
                eprintln!("korin-pi-card : {e}");
                std::process::exit(1);
            }
        }
    }
    #[cfg(not(windows))]
    {
        let _ = has;
        eprintln!("korin-pi-card : --image FICHIER");
        std::process::exit(2);
    }
}

/// les étapes, en texte
fn report(steps: u32) -> impl FnMut(Event) {
    let mut last = 0u32;
    move |e| match e {
        Event::Step(n, t) => println!("[{n}/{steps}] {t}"),
        Event::Log(t) => println!("    {t}"),
        Event::Progress(p, _) => {
            let pc = (p * 100.0) as u32;
            if pc / 10 != last / 10 {
                println!("    {pc} %");
                last = pc;
            }
        }
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let get = |k: &str| args.iter().position(|a| a == k).and_then(|i| args.get(i + 1)).cloned();
    let has = |k: &str| args.iter().any(|a| a == k);
    if has("--help") || args.is_empty() {
        println!("{}", USAGE);
        return;
    }
    let repo = Repo::new(&get("--repo").unwrap_or_else(|| REPO.to_string()));
    let model = korin_pi_installer::pkg::model_or_default(&get("--model").unwrap_or_default()).to_string();
    if has("--disks") {
        #[cfg(windows)]
        {
            for d in korin_pi_installer::disk::list() {
                println!("{}", d.describe());
            }
            for (n, why) in korin_pi_installer::disk::refused() {
                println!("Disque {n} : pas proposé ({why})");
            }
        }
        #[cfg(not(windows))]
        eprintln!("korin-pi-card : --disks ne sert que sous Windows");
        return;
    }
    if has("--list") {
        match card::load_index(&repo, &model) {
            Ok(ix) => {
                println!("dépôt : abi {}, {} paquets", ix.repo.get("abi").cloned().unwrap_or_default(), ix.pkgs.len());
                for e in &ix.pkgs {
                    println!("{:24} {:14} {:10} {}", e.name, e.get("version"), e.get("category"), e.get("title"));
                }
            }
            Err(e) => {
                eprintln!("korin-pi-card : {e}");
                std::process::exit(1);
            }
        }
        return;
    }
    if has("--pc-key") {
        let r = pckey::load(&repo).and_then(|info| {
            println!("clé d'installation du PC : Korin OS {} ({} Mo)", info.version, info.image_size >> 20);
            let mut dev = open_dev(&get, &has);
            let t0 = std::time::Instant::now();
            pckey::write(&mut *dev, &repo, &info, get("--zip").map(Into::into), &mut report(pckey::STEPS))?;
            println!("OK ({} s)", t0.elapsed().as_secs());
            Ok(())
        });
        if let Err(e) = r {
            eprintln!("korin-pi-card : {e}");
            std::process::exit(1);
        }
        return;
    }
    let mut st = Settings::default();
    if let Some(v) = get("--user") {
        st.user = v;
    }
    if let Some(v) = get("--fullname") {
        st.fullname = v;
    }
    st.password = get("--password").or_else(|| std::env::var("KORIN_PW").ok()).unwrap_or_default();
    if let Some(v) = get("--root-password") {
        st.root_password = v;
    }
    if let Some(v) = get("--host") {
        st.hostname = v;
    }
    if let Some(v) = get("--lang") {
        st.lang = v;
    }
    if let Some(v) = get("--keyb") {
        st.keyb = v;
    }
    st.autologin = !has("--no-autologin");
    st.admin = !has("--standard");
    st.wifi_ssid = get("--wifi").unwrap_or_default();
    st.wifi_key = get("--wifi-key").unwrap_or_default();
    st.wifi_country = get("--wifi-country").unwrap_or_else(korin_pi_installer::settings::default_country);
    st.model = model.clone();

    let src = match (get("--tree"), get("--boot")) {
        (Some(t), Some(b)) => Source::Tree { root: t.into(), boot: b.into() },
        _ => {
            let index = match card::load_index(&repo, &model) {
                Ok(i) => i,
                Err(e) => {
                    eprintln!("korin-pi-card : {e}");
                    std::process::exit(1);
                }
            };
            let chosen = get("--pkg").map(|s| s.split(',').filter(|x| !x.is_empty()).map(String::from).collect()).unwrap_or_default();
            Source::Packages { repo, index, chosen }
        }
    };
    let mut dev = open_dev(&get, &has);
    let t0 = std::time::Instant::now();
    let r = card::write(&mut *dev, src, &st, &mut report(5));
    match r {
        Ok(()) => println!("OK ({} s)", t0.elapsed().as_secs()),
        Err(e) => {
            eprintln!("korin-pi-card : {e}");
            std::process::exit(1);
        }
    }
}
