//! L'essai du briefing et des imports (étape 2).

use std::fs;
use std::path::{Path, PathBuf};

use cortex_core::brief::BriefRequest;
use cortex_core::config::{Config, FolderConfig, Places};
use cortex_core::import::ClaudeImport;
use cortex_core::{Memory, Query, Viewer};

fn scratch(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("cortex-br-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).unwrap();
    d
}

fn put(root: &Path, rel: &str, text: &str) {
    let p = root.join(rel);
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    fs::write(p, text).unwrap();
}

fn open(root: &Path) -> Memory {
    let mut f = FolderConfig::local("perso", "HOME:/memory");
    f.inbox = true;
    Memory::open(Places::under(root), Config { folders: vec![f], ..Default::default() }).unwrap()
}

fn sample(root: &Path) -> PathBuf {
    let mem = root.join("home").join("memory");
    let src = root.join("src").join("korin");
    fs::create_dir_all(&src).unwrap();
    put(&mem, "me/profile.md", "---\ntitle: Profil\nauthor: \"@user\"\n---\nFrancophone. Noms anglais dans le code.\n\nDeuxième paragraphe du profil, plus long.\n");
    put(
        &mem,
        "projects/korin/_summary.md",
        &format!(
            "---\ntype: summary\ntitle: Korin OS\ndomains: [wifi]\npaths: [{}]\n---\nUn OS en assembleur pour le Pi 4.\n\nLa suite du résumé du projet, avec des détails.\n",
            src.display()
        ),
    );
    put(&mem, "projects/korin/noms.md", "---\ntitle: Noms anglais\ntype: decision\nupdated: 2026-11-01\n---\nLes exécutables ont des noms anglais.\n");
    put(&mem, "domains/wifi/_summary.md", "---\ntype: summary\ntitle: Wi-Fi\n---\nLe Wi-Fi du Pi et du PC.\n");
    put(&mem, "domains/wifi/canal.md", "---\ntitle: Canal 11\ntype: decision\nupdated: 2026-11-20\n---\nOn garde le canal 11.\n");
    put(&mem, "domains/jardin/_summary.md", "---\ntype: summary\ntitle: Jardin\n---\nLe potager.\n");
    put(&mem, "personal/secret.md", "---\ntitle: Journal intime\ntype: decision\nprojects: [korin]\n---\nPas pour l'IA.\n");
    put(&mem, "skills/korin/korin-lang-c/SKILL.md", "---\nname: korin-lang-c\ndescription: Le C sous Korin OS.\n---\n# C\n\nTexte de la compétence.\n");
    put(&mem, "skills/perso/jardin/SKILL.md", "---\nname: jardin\ndescription: Semer.\nai: no\n---\nPas pour l'IA.\n");
    src
}

#[test]
fn brief_for_a_project() {
    let root = scratch("brief");
    let src = sample(&root);
    let m = open(&root);
    let req = BriefRequest { cwd: Some(src.join("src").join("kernel")), agent: "claude-code".into(), local: false, budget: None };
    let b = m.brief(&req).unwrap();
    let t = &b.text;
    assert_eq!(b.project.as_deref(), Some("perso:projects/korin/_summary.md"));
    assert!(b.cut.is_empty() && b.budget == 8000);
    // dans l'ordre : toi, le projet, son domaine, les décisions (la plus récente d'abord), le catalogue, les compétences
    let at = |s: &str| t.find(s).unwrap_or_else(|| panic!("absent : {s}\n{t}"));
    assert!(at("Francophone") < at("Un OS en assembleur") && at("Un OS en assembleur") < at("Le Wi-Fi du Pi"));
    assert!(at("**Canal 11**") < at("**Noms anglais**"));
    assert!(at("## Catalogue") < at("domains/jardin — Jardin : Le potager."));
    assert!(t.contains("**korin-lang-c** (`perso:skills/korin/korin-lang-c/SKILL.md`) : Le C sous Korin OS."));
    // jamais le personnel, ni une compétence cachée
    assert!(!t.contains("Journal intime") && !t.contains("Semer"), "{t}");
    assert!(t.contains("## Ta mémoire") && t.starts_with("# Mémoire de l'utilisateur"));
    // les parties : leurs noms, leurs notes, leurs mots (le cadre en plus)
    let names: Vec<&str> = b.parts.iter().map(|p| p.name.as_str()).collect();
    assert_eq!(names[0], "Toi");
    assert!(names[2].starts_with("Domaines (") && names.contains(&"Catalogue") && names.last() == Some(&"Mode d'emploi"), "{names:?}");
    assert_eq!(b.parts[1].notes[0].0, "perso:projects/korin/_summary.md");
    let sum: usize = b.parts.iter().map(|p| p.words).sum();
    assert!(sum < b.words && b.words - sum < 40, "{sum} / {}", b.words);
    // et leur texte, sans leur titre (le panneau « Ce que l'agent sait » le montre quand elles n'ont pas de notes)
    let cat = b.parts.iter().find(|p| p.name == "Catalogue").unwrap();
    assert!(cat.text.starts_with("- ") && !cat.text.contains("## "), "{}", cat.text);
    assert!(b.parts.iter().all(|p| !p.text.is_empty() && t.contains(p.text.lines().next().unwrap())));
    // une compétence se lit par son nom
    let skill = m.read("korin-lang-c", None, &Viewer::agent("claude-code")).unwrap();
    assert!(skill.text.contains("Texte de la compétence"));

    // hors projet : pas de résumé de projet, le catalogue reste
    let out = m.brief(&BriefRequest { cwd: Some(root.clone()), ..req.clone() }).unwrap();
    assert!(out.project.is_none() && out.text.contains("Aucun : séance hors des projets connus"));
    assert!(!out.text.contains("Un OS en assembleur pour le Pi 4.\n\nLa suite"));

    // un petit budget : coupé dans l'ordre inverse, et dit
    let budget = b.words - 1;
    let small = m.brief(&BriefRequest { budget: Some(budget), ..req.clone() }).unwrap();
    assert!(!small.cut.is_empty(), "{} mots", small.words);
    assert_eq!(small.cut[0], "le vocabulaire");
    assert!(small.text.contains(&format!("*Coupé pour tenir dans {budget} mots")));
    let tiny = m.brief(&BriefRequest { budget: Some(10), ..req }).unwrap();
    assert_eq!(tiny.cut.len(), 5);
    assert!(!tiny.text.contains("Deuxième paragraphe du profil"));
    assert!(tiny.text.contains("- Noms anglais (2026-11-01"));
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn imports_claude_memory_and_skills() {
    let root = scratch("import");
    let mut m = open(&root);
    let src = root.join("agents").join("memory");
    put(&src, "MEMORY.md", "- [Pièges FASMARM](armpi-pieges.md) — tailles dw/dd\n- [Port PC](armpi-pc.md) — le ZBook\n");
    put(&src, "armpi-pieges.md", "---\nname: armpi-pieges\ndescription: \"dw = 32 bits — et d'autres\"\nmetadata:\n  node_type: memory\n  type: feedback\n  modified: 2026-11-11T20:25:06.683Z\n---\ndw vaut 32 bits. Voir [le PC](armpi-pc.md).\n");
    put(&src, "armpi-pc.md", "---\nname: armpi-pc\ndescription: Le portage sur PC\nmetadata:\n  type: project\n---\nLe ZBook. Voir [[armpi-pieges]].\n");
    let rep = m
        .import_claude_memory(&ClaudeImport { src: &src, folder: "perso", project: "korin", title: "Korin OS", paths: vec!["/src/korin".into()] })
        .unwrap();
    assert_eq!((rep.notes, rep.summary.as_deref()), (2, Some("projects/korin/_summary.md")));
    let p = m.read("armpi-pieges", None, &Viewer::agent("vibe")).unwrap();
    assert_eq!(p.title, "Pièges FASMARM");
    assert_eq!(p.front.text("type"), "decision");
    assert_eq!(p.front.text("updated"), "2026-11-11");
    assert_eq!(p.links.out[0].note.as_ref().map(|n| n.path.as_str()), Some("projects/korin/armpi-pc.md"));
    assert_eq!(p.links.back.len(), 2, "le résumé et armpi-pc"); // [[armpi-pieges]] et l'index
    let s = m.read("projects/korin/_summary", None, &Viewer::User).unwrap();
    assert_eq!(s.front.list("paths"), vec!["/src/korin"]);
    assert!(s.text.contains("[[armpi-pieges|Pièges FASMARM]]"));
    // réimporter : le résumé (peut-être retouché) est gardé
    put(&root.join("home/memory"), "projects/korin/_summary.md", "---\ntype: summary\ntitle: Korin OS\n---\nMon résumé.\n");
    m.refresh().unwrap();
    let again = m
        .import_claude_memory(&ClaudeImport { src: &src, folder: "perso", project: "korin", title: "Korin OS", paths: vec![] })
        .unwrap();
    assert_eq!(again.summary, None);
    assert!(m.read_raw("perso", "projects/korin/_summary.md").unwrap().contains("Mon résumé."));

    // les compétences, rangées par leur nom, avec leurs fichiers
    let skills = root.join("agents").join("skills");
    put(&skills, "korin-lang-c/SKILL.md", "---\nname: korin-lang-c\ndescription: Le C.\n---\nTexte.\n");
    put(&skills, "korin-lang-c/references/api.md", "# API\n");
    put(&skills, "korin-port/SKILL.md", "---\nname: korin-port\ndescription: Porter.\n---\nTexte.\n");
    put(&skills, "pas-une-competence/README.md", "# x\n");
    let r = m.import_skills(&skills, "perso", None).unwrap();
    assert_eq!((r.notes, r.files), (2, 3));
    let mut q = Query::new("", Viewer::agent("vibe"));
    q.kind = Some("skill".into());
    let mut names: Vec<String> = m.search(&q).unwrap().into_iter().map(|h| h.path).collect();
    names.sort();
    assert_eq!(names, vec!["skills/korin/korin-port/SKILL.md", "skills/korin/lang/korin-lang-c/SKILL.md"]);
    assert!(root.join("home/memory/skills/korin/lang/korin-lang-c/references/api.md").exists());
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn finds_and_imports_skills_and_notes() {
    use cortex_core::import::Found;
    let root = scratch("found");
    let mut m = open(&root);
    // des compétences rangées un peu partout dans un projet, dont une dans un dossier caché d'agent
    let proj = root.join("projet");
    put(&proj, ".claude/skills/pdf/SKILL.md", "---\nname: pdf\ndescription: Les PDF.\n---\nTexte.\n");
    put(&proj, "tools/skills/korin-sys-files/SKILL.md", "---\ndescription: Les fichiers.\n---\nTexte.\n");
    put(&proj, "tools/skills/korin-sys-files/refs/a.md", "# a\n");
    put(&proj, ".git/skills/x/SKILL.md", "pas ici\n");
    put(&proj, "node_modules/y/SKILL.md", "pas ici\n");
    let found = m.found_skills("perso", std::slice::from_ref(&proj), None);
    let dests: Vec<&str> = found.iter().map(|s| s.dest.as_str()).collect();
    assert_eq!(dests, vec!["skills/pdf", "skills/korin/sys/korin-sys-files"]);
    assert!(found.iter().all(|s| s.state == Found::New));
    assert_eq!(found[1].description, "Les fichiers.");
    let r = m.import_found_skills("perso", &found).unwrap();
    assert_eq!((r.notes, r.files), (2, 3));
    // réimporter : rien ne change ; changer une compétence la marque
    let again = m.found_skills("perso", std::slice::from_ref(&proj), None);
    assert!(again.iter().all(|s| s.state == Found::Same));
    assert_eq!(m.import_found_skills("perso", &again).unwrap().notes, 0);
    put(&proj, ".claude/skills/pdf/SKILL.md", "---\nname: pdf\ndescription: Les PDF.\n---\nAutre texte.\n");
    let changed = m.found_skills("perso", std::slice::from_ref(&proj), None);
    assert_eq!(changed[0].state, Found::Changed);
    assert_eq!(changed[1].state, Found::Same);

    // les notes d'un dossier de recherche, copiées telles quelles, avec leurs images
    let notes = root.join("recherche");
    put(&notes, "wifi/broadcom.md", "# Broadcom\n\n![schéma](img/puce.png) et [doc](https://x.org/a.png), [[autre]].\n");
    put(&notes, "wifi/img/puce.png", "PNG");
    put(&notes, "idées.md", "---\ntitle: Idées\n---\nTexte.\n");
    put(&notes, ".obsidian/workspace.md", "pas ici\n");
    let found = m.found_notes("perso", &notes, "notes/recherche");
    let rels: Vec<(&str, &str)> = found.iter().map(|n| (n.dest.as_str(), n.title.as_str())).collect();
    assert_eq!(rels, vec![("notes/recherche/idées.md", "Idées"), ("notes/recherche/wifi/broadcom.md", "Broadcom")]);
    let r = m.import_found_notes("perso", &found, false).unwrap();
    assert_eq!((r.notes, r.files), (2, 3));
    let mem = root.join("home/memory");
    assert_eq!(fs::read_to_string(mem.join("notes/recherche/idées.md")).unwrap(), "---\ntitle: Idées\n---\nTexte.\n");
    assert!(mem.join("notes/recherche/wifi/img/puce.png").is_file());
    m.refresh().unwrap();
    assert!(m.read_raw("perso", "notes/recherche/wifi/broadcom.md").unwrap().contains("Broadcom"));
    // une note changée n'est remplacée que si on le demande
    put(&notes, "idées.md", "---\ntitle: Idées\n---\nNouveau.\n");
    let found = m.found_notes("perso", &notes, "notes/recherche");
    assert_eq!(found.iter().map(|n| n.state).collect::<Vec<_>>(), vec![Found::Changed, Found::Same]);
    let r = m.import_found_notes("perso", &found, false).unwrap();
    assert_eq!((r.notes, r.skipped.clone()), (0, vec!["notes/recherche/idées.md".to_string()]));
    let r = m.import_found_notes("perso", &found, true).unwrap();
    assert_eq!(r.notes, 1);
    assert!(fs::read_to_string(mem.join("notes/recherche/idées.md")).unwrap().contains("Nouveau."));
    let _ = fs::remove_dir_all(&root);
}

#[test]
fn imports_by_steps_and_stops() {
    use cortex_core::import::CopyJob;
    use std::time::Duration;
    let root = scratch("steps");
    let mut m = open(&root);
    let git = cortex_core::git::available();
    if git {
        m.git_init("perso").unwrap();
    }
    let src = root.join("beaucoup");
    for i in 0..12 {
        put(&src, &format!("d{}/n{i}.md", i % 3), &format!("# Note {i}\n"));
    }
    let found = m.found_notes("perso", &src, "notes/beaucoup");
    assert_eq!(found.len(), 12);
    // pas à pas : au moins un fichier par passe, l'index suit, le commit à la fin
    let mut job = CopyJob::notes("perso", &found, false);
    assert_eq!(job.total(), 12);
    let mut steps = 0;
    while !job.finished() {
        m.run_job(&mut job, Some(Duration::ZERO)).unwrap();
        steps += 1;
        assert!(job.done() <= job.total());
    }
    assert_eq!((steps, job.rep.notes), (12, 12));
    assert!(m.read_raw("perso", "notes/beaucoup/d1/n4.md").unwrap().contains("Note 4"));
    let log = |dir: &Path| {
        let out = std::process::Command::new("git").arg("-C").arg(dir).args(["log", "--format=%s"]).output().unwrap();
        String::from_utf8_lossy(&out.stdout).to_string()
    };
    let mem = root.join("home/memory");
    if git {
        assert!(log(&mem).starts_with("memory : import de 12 notes\n"));
    }
    // arrêté en route : ce qui est copié est enregistré
    for i in 12..20 {
        put(&src, &format!("d0/n{i}.md"), &format!("# Note {i}\n"));
    }
    let found = m.found_notes("perso", &src, "notes/beaucoup");
    let mut job = CopyJob::notes("perso", &found, false);
    assert_eq!(job.total(), 8);
    m.run_job(&mut job, Some(Duration::ZERO)).unwrap();
    m.run_job(&mut job, Some(Duration::ZERO)).unwrap();
    m.finish_job(&mut job).unwrap();
    assert!(job.finished());
    assert_eq!(job.rep.notes, 2);
    if git {
        assert!(log(&mem).starts_with("memory : import de 2 notes (arrêté)\n"));
    }
    let _ = fs::remove_dir_all(&root);
}
