//! L'essai du moteur (étape 1) : un vrai dossier de mémoire sur le disque, ce que chaque lecteur voit, les liens,
//! les synonymes, l'écriture, les propositions et « À relire », les copies en conflit, le verrou, git entre deux
//! machines par un dépôt nu local.

use std::fs;
use std::path::{Path, PathBuf};
use std::time::Duration;

use cortex_core::config::{Config, FolderConfig, Places, ReviewConfig};
use cortex_core::lock::FolderLock;
use cortex_core::memory::{Error, Memory, Proposal, ReviewItem};
use cortex_core::{Ai, Note, Query, Viewer};

fn scratch(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("cortex-it-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).unwrap();
    d
}

fn put(root: &Path, rel: &str, text: &str) {
    let p = root.join(rel);
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    fs::write(p, text).unwrap();
}

fn titles(m: &Memory, q: &Query) -> Vec<String> {
    m.search(q).unwrap().into_iter().map(|h| h.title).collect()
}

/// Un dossier `perso` avec de quoi tout essayer.
fn sample(root: &Path) -> (Places, Config) {
    let places = Places::under(root);
    let mem = root.join("home").join("memory");
    put(&mem, "me/profile.md", "---\ntitle: Profil\nauthor: \"@user\"\n---\nJe préfère les noms anglais pour le code.\n");
    put(&mem, "domains/wifi/_summary.md", "---\ntype: summary\ntitle: Wi-Fi\nai: yes\n---\nTout sur le Wi-Fi. Voir [[broadcom]].\n");
    put(
        &mem,
        "domains/wifi/broadcom.md",
        "---\ntitle: Puce Broadcom\ntags: [pi, wifi]\nauthor: \"@user\"\nupdated: 2026-11-20\n---\n# Puce Broadcom\n\nLe RTO du Pi perd les accusés.\n\n## Sondes\n\nSondes de fin de rafale.\n\n## Pilote\n\nRien dans le pilote. Voir [[nulle-part]] et [[me/profile]].\n",
    );
    put(&mem, "domains/wifi/vieille.md", "---\ntitle: Ancienne idée sur les rafales\nvalid: false\n---\nLes rafales viennent du routeur.\n");
    put(&mem, "personal/sante.md", "---\ntitle: Santé\n---\nRendez-vous chez le dentiste, rafales de rendez-vous.\n");
    put(&mem, "personal/marquee.md", "---\ntitle: Liste de lecture\nai: yes\n---\nLivres sur les rafales de neutrinos.\n");
    put(&mem, "personal/projets/_category.md", "---\nai: [claude-code]\n---\nMes projets perso.\n");
    put(&mem, "personal/projets/serre.md", "---\ntitle: Serre connectée\n---\nCapteurs et rafales de vent.\n");
    put(&mem, "tags.md", "# Synonymes\n\nraspberry-pi: pi, rpi\n");
    put(
        &mem,
        "domains/dev/snippets/boucle.md",
        "---\ntitle: Boucle asm\ntype: snippet\n---\nUne boucle.\n\n```asm\nloop: subs x0, x0, #1\n  b.ne loop\n```\n",
    );
    let mut f = FolderConfig::local("perso", "HOME:/memory");
    f.inbox = true;
    (places, Config { folders: vec![f], review: ReviewConfig::default(), ..Default::default() })
}

#[test]
fn reads_and_filters() {
    let root = scratch("read");
    let (places, config) = sample(&root);
    let m = Memory::open(places, config).unwrap();
    assert!(m.warnings.is_empty(), "{:?}", m.warnings);
    let user = Viewer::User;
    let claude = Viewer::agent("claude-code");
    let vibe = Viewer::agent("vibe");

    // la personne voit tout ; un agent ne voit pas le personnel non marqué
    let q = |v: &Viewer| Query::new("rafales", v.clone());
    let all = titles(&m, &q(&user));
    assert!(all.contains(&"Santé".to_string()) && all.contains(&"Serre connectée".to_string()), "{all:?}");
    let seen = titles(&m, &q(&vibe));
    assert!(!seen.contains(&"Santé".to_string()), "{seen:?}");
    assert!(seen.contains(&"Liste de lecture".to_string()), "marquée ai: yes : {seen:?}");
    assert!(!seen.contains(&"Serre connectée".to_string()), "catégorie réservée à claude-code : {seen:?}");
    assert!(titles(&m, &q(&claude)).contains(&"Serre connectée".to_string()));
    // une note dépassée est en bas
    assert_eq!(seen.last().map(String::as_str), Some("Ancienne idée sur les rafales"), "{seen:?}");
    // lire une note qu'on ne voit pas : introuvable, sans dire pourquoi
    assert!(matches!(m.read("personal/sante", None, &vibe), Err(Error::NotFound(_))));
    assert!(m.read("personal/sante", None, &user).is_ok());

    // par nom de fichier, une section, les liens
    let v = m.read("broadcom", Some("sondes"), &claude).unwrap();
    assert_eq!(v.name(), "perso:domains/wifi/broadcom.md");
    assert!(v.text.starts_with("## Sondes") && !v.text.contains("Pilote"));
    assert_eq!(v.sections, vec!["Puce Broadcom", "Sondes", "Pilote"]);
    let out: Vec<(String, bool)> = v.links.out.iter().map(|l| (l.target.clone(), l.note.is_some())).collect();
    assert_eq!(out, vec![("nulle-part".to_string(), false), ("me/profile".to_string(), true)]);
    let back: Vec<String> = v.links.back.iter().map(|b| b.path.clone()).collect();
    assert_eq!(back, vec!["domains/wifi/_summary.md"]);

    // les synonymes : « rpi » trouve la note étiquetée « pi », rangée en « raspberry-pi »
    let mut t = Query::new("", vibe.clone());
    t.tags = vec!["rpi".into()];
    assert_eq!(titles(&m, &t), vec!["Puce Broadcom"]);
    let voc = m.vocabulary(&vibe).unwrap();
    assert!(voc.tags.iter().any(|(t, _)| t == "raspberry-pi"));
    // les domaines tirés du chemin, les bouts de code
    let mut d = Query::new("", vibe.clone());
    d.domain = Some("wifi".into());
    assert_eq!(titles(&m, &d).len(), 3);
    let (lang, code) = m.snippet("boucle", &vibe).unwrap();
    assert_eq!(lang, "asm");
    assert!(code.starts_with("loop:"));
    let mut s = Query::new("", vibe.clone());
    s.lang = Some("ASM".into());
    assert_eq!(titles(&m, &s), vec!["Boucle asm"]);
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn follows_the_files() {
    let root = scratch("files");
    let (places, config) = sample(&root);
    let mem = root.join("home").join("memory");
    let mut m = Memory::open(places.clone(), config.clone()).unwrap();
    let n = m.index().count().unwrap();
    // une note posée à la main, une retirée, une changée
    put(&mem, "domains/wifi/nouvelle.md", "# Canal 6\n\nLe canal 6 est saturé.\n");
    fs::remove_file(mem.join("domains/wifi/vieille.md")).unwrap();
    put(&mem, "me/profile.md", "---\ntitle: Profil\n---\nJe préfère le français pour la documentation, toujours.\n");
    let r = m.refresh().unwrap();
    assert_eq!((r.added, r.removed), (1, 1));
    assert!(r.updated >= 1);
    assert_eq!(m.index().count().unwrap(), n);
    assert_eq!(titles(&m, &Query::new("canal", Viewer::agent("vibe"))), vec!["Canal 6"]);
    assert_eq!(titles(&m, &Query::new("documentation", Viewer::User)), vec!["Profil"]);

    // la catégorie change : ses notes suivent
    put(&mem, "personal/projets/_category.md", "---\nai: yes\n---\nMes projets perso, pour l'IA.\n");
    m.refresh().unwrap();
    assert_eq!(m.visibility("perso", "personal/projets/serre.md").unwrap(), Ai::Yes);
    assert!(titles(&m, &Query::new("serre", Viewer::agent("vibe"))).contains(&"Serre connectée".to_string()));

    // rouvrir : l'index sur le disque est repris tel quel
    drop(m);
    let mut again = Memory::open(places, config).unwrap();
    assert_eq!(again.refresh().unwrap(), Default::default());
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn writes_proposals_and_review() {
    let root = scratch("write");
    let (places, mut config) = sample(&root);
    config.review.auto_accept = vec!["claude-code".into()];
    let mut m = Memory::open(places, config).unwrap();

    // une note de la personne
    let path = m.create("perso", "domains/wifi", "Réglage du RTO", "decision", "On garde 200 ms.\n", "@user").unwrap();
    assert_eq!(path, "domains/wifi/reglage-du-rto.md");
    assert_eq!(titles(&m, &Query::new("rto 200", Viewer::User)), vec!["Réglage du RTO"]);
    assert!(m.create("perso", "domains/wifi", "Réglage du RTO", "", "", "@user").unwrap().ends_with("-2.md"));

    // un secret : refusé, rien d'écrit
    let leak = Proposal { title: "Clé".into(), body: "ANTHROPIC_API_KEY=sk-ant-api03-abcdefghijklmnopqrstuvwxyz012345".into(), ..Default::default() };
    assert!(matches!(m.propose(&leak, "vibe"), Err(Error::Refused(_))));

    // une proposition de vibe : dans inbox/, invisible des agents tant qu'elle n'est pas relue
    let p = Proposal {
        title: "Canal Wi-Fi conseillé".into(),
        body: "Le canal 11 évite les rafales.".into(),
        domains: vec!["wifi".into()],
        tags: vec!["rpi".into()],
        session: Some("s1".into()),
        ..Default::default()
    };
    let got = m.propose(&p, "vibe").unwrap();
    assert!(!got.accepted && got.path.starts_with("inbox/"), "{got:?}");
    assert!(titles(&m, &Query::new("canal 11", Viewer::agent("vibe"))).is_empty());
    let items = m.review().unwrap();
    assert!(matches!(&items[0], ReviewItem::Proposal { author, .. } if author == "vibe"));
    // acceptée corrigée : à sa place dans domains/wifi, l'agent la voit
    let (f, dest) = m.accept(&got.folder, &got.path, Some("Le canal 11 évite les rafales du voisin.\n"), None).unwrap();
    assert_eq!((f.as_str(), dest.as_str()), ("perso", "domains/wifi/canal-wi-fi-conseille.md"));
    assert_eq!(titles(&m, &Query::new("voisin", Viewer::agent("vibe"))), vec!["Canal Wi-Fi conseillé"]);
    assert!(m.review().unwrap().is_empty());

    // refuser
    let r = m.propose(&Proposal { title: "Idée fausse".into(), body: "x".into(), ..Default::default() }, "vibe").unwrap();
    m.reject(&r.folder, &r.path).unwrap();
    assert!(m.review().unwrap().is_empty());

    // claude-code est de confiance : accepté tout de suite… sauf s'il remplace la note d'une personne
    let ok = m.propose(&Proposal { title: "Astuce".into(), body: "Redémarrer netd.".into(), ..Default::default() }, "claude-code").unwrap();
    assert!(ok.accepted && ok.path == "domains/divers/astuce.md", "{ok:?}");
    let human = Proposal { title: "Puce Broadcom".into(), body: "Réécrite.".into(), replaces: Some("broadcom".into()), ..Default::default() };
    let held = m.propose(&human, "claude-code").unwrap();
    assert!(!held.accepted);
    let (_, replaced) = m.accept(&held.folder, &held.path, None, None).unwrap();
    assert_eq!(replaced, "domains/wifi/broadcom.md");
    let raw = m.read_raw("perso", &replaced).unwrap();
    assert!(raw.contains("Réécrite.") && !raw.contains("replaces"), "{raw}");
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn conflict_copies_lock_and_read_only() {
    let root = scratch("copies");
    let (places, mut config) = sample(&root);
    let mem = root.join("home").join("memory");
    put(&mem, "domains/wifi/broadcom (1).md", "---\ntitle: Puce Broadcom\n---\nVersion de l'autre machine.\n");
    let ro = root.join("ro");
    put(&ro, "domains/equipe.md", "# Règles de l'équipe\n");
    let mut team = FolderConfig::local("equipe", &ro.to_string_lossy());
    team.write = false;
    config.folders.push(team);
    let mut m = Memory::open(places, config).unwrap();

    // la copie en conflit : dans « À relire », jamais pour un agent
    assert!(m.review().unwrap().iter().any(|i| matches!(i, ReviewItem::SyncCopy { original, .. } if original == "domains/wifi/broadcom.md")));
    assert!(titles(&m, &Query::new("autre machine", Viewer::agent("vibe"))).is_empty());
    m.resolve_copy("perso", "domains/wifi/broadcom (1).md", "---\ntitle: Puce Broadcom\n---\nLes deux versions fusionnées.\n").unwrap();
    assert!(!mem.join("domains/wifi/broadcom (1).md").exists());
    assert!(m.review().unwrap().is_empty());

    // le dossier de l'équipe : lu, cherché, pas écrit
    assert_eq!(titles(&m, &Query::new("équipe", Viewer::agent("vibe"))), vec!["Règles de l'équipe"]);
    let n = Note::parse("x");
    assert!(matches!(m.write("equipe", "domains/x.md", &n, "@user"), Err(Error::ReadOnly(_))));
    assert!(matches!(m.write("perso", "../evade.md", &n, "@user"), Err(Error::Invalid(_))));

    // le verrou pris par un autre : l'écriture attend puis renonce
    let held = FolderLock::acquire(&mem, "autre", Duration::ZERO).unwrap();
    m.lock_wait = Duration::from_millis(100);
    assert!(matches!(m.write("perso", "domains/y.md", &n, "@user"), Err(Error::Io(_))));
    drop(held);
    m.write("perso", "domains/y.md", &n, "@user").unwrap();
    let _ = fs::remove_dir_all(&root);
}

fn git(dir: &Path, args: &[&str]) -> String {
    let out = std::process::Command::new("git").arg("-C").arg(dir).args(args).output().unwrap();
    assert!(out.status.success(), "git {args:?} : {}", String::from_utf8_lossy(&out.stderr));
    String::from_utf8_lossy(&out.stdout).trim().to_string()
}

/// Une machine : son dossier, ses réglages, un dossier de mémoire qui est le dépôt `url`.
fn machine(root: &Path, name: &str, url: &str, subdir: &str) -> Memory {
    let places = Places::under(&root.join(name));
    let f = FolderConfig {
        name: "equipe".into(),
        path: None,
        write: true,
        inbox: true,
        git: Some(url.into()),
        subdir: subdir.into(),
        branch: Some("main".into()),
        sync: cortex_core::config::SyncMode::Manual,
        ai: Some("yes".into()),
    };
    let m = Memory::open(places, Config { folders: vec![f], review: ReviewConfig::default(), ..Default::default() }).unwrap();
    assert!(m.warnings.is_empty(), "{:?}", m.warnings);
    m
}

#[test]
fn git_between_two_machines() {
    if !cortex_core::git::available() {
        eprintln!("git absent : essai sauté");
        return;
    }
    let root = scratch("git");
    let bare = root.join("memoire.git");
    git(&root, &["init", "--quiet", "--bare", "-b", "main", &bare.to_string_lossy()]);
    let url = bare.to_string_lossy().into_owned();

    // A : un dépôt vide cloné, une note, un commit, envoyé
    let mut a = machine(&root, "a", &url, "");
    let p = a.create("equipe", "domains/wifi", "Canal conseillé", "note", "Le canal 6.\n", "@user").unwrap();
    assert_eq!(git(&a.folders[0].root, &["log", "-1", "--format=%s"]), "memory : Canal conseillé (user)");
    let r = a.sync("equipe").unwrap();
    assert_eq!((r.pushed, r.offline.clone()), (1, None), "{r:?}");

    // B : clone, reçoit, voit la note
    let mut b = machine(&root, "b", &url, "");
    assert_eq!(titles(&b, &Query::new("canal", Viewer::agent("vibe"))), vec!["Canal conseillé"]);

    // modifications des deux côtés sur la même note : B reçoit un conflit, n'envoie rien
    let ta = a.read_raw("equipe", &p).unwrap().replace("Le canal 6.", "Le canal 11 (A).");
    a.write("equipe", &p, &Note::parse(&ta), "@user").unwrap();
    assert_eq!(a.sync("equipe").unwrap().pushed, 1);
    let tb = b.read_raw("equipe", &p).unwrap().replace("Le canal 6.", "Le canal 1 (B).");
    b.write("equipe", &p, &Note::parse(&tb), "vibe").unwrap();
    let r = b.sync("equipe").unwrap();
    assert_eq!(r.pushed, 0);
    assert_eq!(r.conflicts.len(), 1, "{r:?}");
    let c = &r.conflicts[0];
    assert!(c.ours.as_deref().unwrap().contains("(B)") && c.theirs.as_deref().unwrap().contains("(A)"));
    assert!(b.review().unwrap().iter().any(|i| matches!(i, ReviewItem::GitConflict { .. })));
    // une écriture pendant le conflit attend le commit de fusion
    b.create("equipe", "domains", "Pendant le conflit", "note", "x\n", "@user").unwrap();
    // une nouvelle synchro ne force rien
    assert_eq!(b.sync("equipe").unwrap().conflicts.len(), 1);
    // la personne choisit une fusion : la fusion se finit, puis tout part
    let merged = c.theirs.clone().unwrap().replace("Le canal 11 (A).", "Le canal 11, ou 1 la nuit.");
    assert!(b.resolve_conflict("equipe", &c.path, Some(&merged)).unwrap());
    let r = b.sync("equipe").unwrap();
    assert!(r.conflicts.is_empty() && r.pushed >= 2, "{r:?}");
    let r = a.sync("equipe").unwrap();
    assert!(r.pulled >= 2 && r.conflicts.is_empty(), "{r:?}");
    assert_eq!(titles(&a, &Query::new("nuit", Viewer::User)), vec!["Canal conseillé"]);
    assert_eq!(titles(&a, &Query::new("pendant conflit", Viewer::User)), vec!["Pendant le conflit"]);

    // une modification faite à la main (Obsidian) est enregistrée avant la synchro
    put(&a.folders[0].root, "domains/main.md", "# Écrite à la main\n");
    let r = a.sync("equipe").unwrap();
    assert!(r.committed_local && r.pushed == 1, "{r:?}");
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn git_subdir_of_a_project() {
    if !cortex_core::git::available() {
        return;
    }
    let root = scratch("subdir");
    // un dépôt de projet dont .agents/memory est la mémoire
    let src = root.join("projet");
    git(&root, &["init", "--quiet", "-b", "main", &src.to_string_lossy()]);
    put(&src, "README.md", "# Projet\n");
    put(&src, ".agents/memory/pieges.md", "---\ntitle: Pièges\n---\ndw vaut 32 bits.\n");
    git(&src, &["add", "-A"]);
    git(&src, &["-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", "début"]);
    let mut m = machine(&root, "m", &src.to_string_lossy(), ".agents/memory");
    assert_eq!(titles(&m, &Query::new("32 bits", Viewer::User)), vec!["Pièges"]);
    // le README du projet n'est pas une note
    assert!(titles(&m, &Query::new("projet", Viewer::User)).is_empty());
    m.create("equipe", "", "Nouvelle", "note", "y\n", "@user").unwrap();
    let files = git(&m.folders[0].repo.as_ref().unwrap().root, &["show", "--name-only", "--format=", "HEAD"]);
    assert_eq!(files, ".agents/memory/nouvelle.md");
    let _ = fs::remove_dir_all(&root);
}

/// Les liens par le titre, à la Obsidian (ce qu'écrit l'éditeur de l'app) : `[[Pièges FASMARM]]` mène à
/// `pieges.md` (titre) comme à `pieges-fasmarm.md` (nom tiré du titre), et compte dans les rétroliens.
#[test]
fn links_by_title() {
    let root = scratch("titles");
    let places = Places::under(&root);
    let mem = root.join("home").join("memory");
    put(&mem, "domains/dev/pieges.md", "---\ntitle: Pièges FASMARM\n---\nVoir [[Tables des kits]] et [[Rien du tout]].\n");
    put(&mem, "domains/dev/tables-des-kits.md", "---\ntitle: Tables des kits\n---\nRetour : [[pièges fasmarm]].\n");
    let config = Config { folders: vec![FolderConfig::local("perso", &mem.to_string_lossy())], ..Default::default() };
    let m = Memory::open(places, config).unwrap();
    let v = m.read("perso:domains/dev/pieges.md", None, &Viewer::User).unwrap();
    let out: Vec<(String, Option<String>)> = v.links.out.iter().map(|l| (l.target.clone(), l.note.as_ref().map(|n| n.path.clone()))).collect();
    assert_eq!(out, vec![("tables des kits".into(), Some("domains/dev/tables-des-kits.md".into())), ("rien du tout".into(), None)]);
    let back: Vec<String> = v.links.back.iter().map(|b| b.path.clone()).collect();
    assert_eq!(back, vec!["domains/dev/tables-des-kits.md"]);
    let k = m.links("perso:domains/dev/tables-des-kits.md", &Viewer::User).unwrap();
    assert_eq!(k.back.iter().map(|b| b.path.as_str()).collect::<Vec<_>>(), vec!["domains/dev/pieges.md"]);
}

#[test]
fn adds_and_removes_folders() {
    if !cortex_core::git::available() {
        return;
    }
    let root = scratch("addfolder");
    let places = Places::under(&root);
    let mut perso = FolderConfig::local("perso", "HOME:/memory");
    perso.inbox = true;
    let mut m = Memory::open(places.clone(), Config { folders: vec![perso], ..Default::default() }).unwrap();

    // un dépôt d'équipe, cloné dans <data>/repos/equipe
    let bare = root.join("equipe.git");
    git(&root, &["init", "--quiet", "--bare", "-b", "main", &bare.to_string_lossy()]);
    let src = root.join("src");
    git(&root, &["clone", "--quiet", &bare.to_string_lossy(), &src.to_string_lossy()]);
    fs::create_dir_all(src.join("domains/wifi")).unwrap();
    fs::write(src.join("domains/wifi/canal.md"), "---\ntitle: Canal\n---\nLe 6.\n").unwrap();
    git(&src, &["add", "."]);
    git(&src, &["-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", "x"]);
    git(&src, &["push", "--quiet", "origin", "HEAD:main"]);
    let mut team = FolderConfig::local("equipe", "");
    team.path = None;
    team.git = Some(bare.to_string_lossy().into_owned());
    m.add_folder(team).unwrap();
    assert!(root.join("data/repos/equipe/domains/wifi/canal.md").is_file());
    assert!(m.read_raw("equipe", "domains/wifi/canal.md").unwrap().contains("Le 6."));

    // un dossier local qui est un clone : son origin le fait synchroniser ; il reçoit les propositions
    let mut local = FolderConfig::local("clone", &src.to_string_lossy());
    local.inbox = true;
    m.add_folder(local).unwrap();
    let saved = Config::load(&places).unwrap();
    let names: Vec<(&str, bool, bool)> = saved.folders.iter().map(|f| (f.name.as_str(), f.inbox, f.git.is_some())).collect();
    assert_eq!(names, vec![("perso", false, false), ("equipe", false, true), ("clone", true, true)]);
    assert!(m.auto_sync_folders().contains(&"clone".to_string()));

    // deux fois le même nom, un clone qui échoue : rien n'est enregistré
    assert!(m.add_folder(FolderConfig::local("perso", "HOME:/autre")).is_err());
    let mut bad = FolderConfig::local("rate", "");
    bad.path = None;
    bad.git = Some(root.join("nulle-part.git").to_string_lossy().into_owned());
    assert!(m.add_folder(bad).is_err());
    assert_eq!(Config::load(&places).unwrap().folders.len(), 3);

    // retirer : de la config et de l'index, les fichiers restent ; la mémoire garde un dossier qui reçoit
    m.remove_folder("clone").unwrap();
    assert!(src.join("domains/wifi/canal.md").is_file());
    let saved = Config::load(&places).unwrap();
    assert_eq!(saved.folders.iter().filter(|f| f.inbox).count(), 1);
    assert!(m.read_raw("clone", "domains/wifi/canal.md").is_err());
    m.remove_folder("equipe").unwrap();
    assert!(m.remove_folder("perso").is_err());
    let _ = fs::remove_dir_all(&root);
}
