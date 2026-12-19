//! Le graphe, à la Obsidian (docs/DESIGN-CORTEX.md, écran g) : les notes et leurs liens, colorées par domaine ou
//! projet ; les résumés (`_summary.md`) sont les nœuds de leurs catégories, plus gros, et chaque note est reliée au
//! résumé de sa catégorie. Placement par forces (Fruchterman et Reingold), fait par morceaux de quelques
//! millisecondes à chaque image jusqu'à ce qu'il se pose ; glisser déplace, la molette zoome, un clic ouvre la note.
//! Filtres à droite : domaines et projets, auteur, visibilité, profondeur autour de la note d'où l'on vient.

use std::collections::{HashMap, HashSet, VecDeque};
use std::time::{Duration, Instant};

use egui::{vec2, Align2, Color32, CornerRadius, Pos2, Rect, Sense, Stroke, StrokeKind, Ui, Vec2};

use cortex_core::{Ai, Facets, Meta};

use crate::app::{Cx, Data, Route};
use crate::icons::Icon;
use crate::model;
use crate::theme::{self, Tokens};
use crate::widgets;

/// Un nœud : une note.
#[derive(Clone, Debug)]
pub struct Node {
    pub folder: String,
    pub path: String,
    pub title: String,
    /// le domaine ou le projet (la couleur, le filtre)
    pub group: String,
    /// un résumé de catégorie : plus gros, son nom toujours écrit
    pub hub: bool,
    pub author: String,
    pub ai: String,
    pub tags: Vec<String>,
    pub usage: i64,
}

/// Un groupe (domaine, projet, « autres ») : la liste des filtres.
#[derive(Clone, Debug, PartialEq)]
pub struct Group {
    pub key: String,
    pub label: String,
    pub count: usize,
}

/// Ce que montre le graphe.
#[derive(Clone, Debug, PartialEq)]
pub struct Filters {
    pub hidden: HashSet<String>,
    pub me: bool,
    pub agents: bool,
    pub ai: bool,
    pub private: bool,
    /// la profondeur autour de la note d'où l'on vient (0 : tout)
    pub depth: u8,
}

impl Default for Filters {
    fn default() -> Filters {
        Filters { hidden: HashSet::new(), me: true, agents: true, ai: true, private: false, depth: 2 }
    }
}

/// Le graphe et sa vue.
pub struct Graph {
    built: bool,
    pub nodes: Vec<Node>,
    /// (de, vers, lien d'appartenance à la catégorie)
    pub edges: Vec<(usize, usize, bool)>,
    pub groups: Vec<Group>,
    pos: Vec<Vec2>,
    temp: f32,
    steps: usize,
    offset: Vec2,
    zoom: f32,
    /// la vue suit le placement tant qu'on n'a ni glissé ni zoomé
    manual: bool,
    /// le premier placement, fait sans le montrer (les nœuds ne bougent pas sous les yeux)
    hidden: bool,
    pub filters: Filters,
    /// la note d'où l'on vient (la profondeur se compte à partir d'elle)
    pub focus: Option<(String, String)>,
    hovered: Option<usize>,
}

impl Default for Graph {
    fn default() -> Graph {
        Graph {
            built: false,
            nodes: Vec::new(),
            edges: Vec::new(),
            groups: Vec::new(),
            pos: Vec::new(),
            temp: 0.0,
            steps: 0,
            offset: Vec2::ZERO,
            zoom: 1.0,
            manual: false,
            hidden: false,
            filters: Filters::default(),
            focus: None,
            hovered: None,
        }
    }
}

/// Le placement : la taille du monde, le nombre de pas ; après un ajout, une reprise douce (les autres nœuds bougent à
/// peine).
const SIZE: f32 = 900.0;
const STEPS: usize = 360;
const WARM_STEPS: usize = 120;

fn hash(s: &str) -> u32 {
    let mut h: u32 = 2166136261;
    for b in s.bytes() {
        h = (h ^ b as u32).wrapping_mul(16777619);
    }
    h
}

/// Le groupe d'une note : son projet, son domaine (le dernier dossier sous `domains/`), sinon son premier domaine.
pub fn group_of(path: &str, f: Option<&Facets>) -> String {
    let parts: Vec<&str> = path.split('/').collect();
    match parts.first().copied() {
        Some("projects") if parts.len() > 2 => return parts[1].to_string(),
        Some("domains") if parts.len() > 2 => return parts[parts.len() - 2].to_string(),
        Some("me") => return "moi".into(),
        _ => {}
    }
    f.and_then(|f| f.domains.first().or(f.projects.first()).cloned()).unwrap_or_else(|| "autres".into())
}

impl Graph {
    /// À refaire (l'index a changé) ; les places déjà trouvées sont gardées pour les notes qui restent.
    pub fn invalidate(&mut self) {
        self.built = false;
    }

    /// Les nœuds et les liens tirés des données ; les nouvelles notes sont posées près de leur groupe.
    pub fn build(&mut self, data: &Data) {
        let old: HashMap<(String, String), Vec2> = self.nodes.iter().zip(&self.pos).map(|(n, p)| ((n.folder.clone(), n.path.clone()), *p)).collect();
        let metas: Vec<&Meta> =
            data.all.iter().filter(|m| !model::hidden(&m.path) && (!model::is_summary(&m.path) || m.path.ends_with("_summary.md"))).collect();
        let mut nodes = Vec::with_capacity(metas.len());
        let mut labels: HashMap<String, String> = HashMap::new();
        for root in &data.tree {
            fn walk(c: &model::Cat, labels: &mut HashMap<String, String>) {
                labels.insert(c.path.clone(), c.label.clone());
                for ch in &c.children {
                    walk(ch, labels);
                }
            }
            walk(root, &mut labels);
        }
        for m in &metas {
            let f = data.facets.get(&(m.folder.clone(), m.path.clone()));
            let hub = m.path.ends_with("_summary.md");
            let dir = model::dir_of(&m.path).to_string();
            let title = if hub { labels.get(&dir).cloned().unwrap_or_else(|| m.title.clone()) } else { m.title.clone() };
            nodes.push(Node {
                folder: m.folder.clone(),
                path: m.path.clone(),
                title,
                group: group_of(&m.path, f),
                hub,
                author: m.author.clone(),
                ai: m.ai.clone(),
                tags: f.map(|f| f.tags.clone()).unwrap_or_default(),
                usage: data.usage.get(&(m.folder.clone(), m.path.clone())).copied().unwrap_or(0),
            });
        }
        // une catégorie sans résumé a quand même son nœud (dossier vide : on ouvre la catégorie)
        let have: HashSet<String> = nodes.iter().filter(|n| n.hub).map(|n| model::dir_of(&n.path).to_string()).collect();
        let mut cats = Vec::new();
        for root in &data.tree {
            fn walk(c: &model::Cat, out: &mut Vec<(String, String)>) {
                if c.path.contains('/') && c.count > 0 {
                    out.push((c.path.clone(), c.label.clone()));
                }
                for ch in &c.children {
                    walk(ch, out);
                }
            }
            walk(root, &mut cats);
        }
        for (dir, label) in cats {
            if have.contains(&dir) {
                continue;
            }
            let path = format!("{dir}/_summary.md");
            let group = group_of(&path, None);
            nodes.push(Node {
                folder: String::new(),
                path,
                title: label,
                group,
                hub: true,
                author: String::new(),
                ai: String::new(),
                tags: Vec::new(),
                usage: 0,
            });
        }
        // les noms par lesquels on lie une note (chemin, nom du fichier, titre)
        let mut by_name: HashMap<String, usize> = HashMap::new();
        for (i, n) in nodes.iter().enumerate() {
            let stem = n.path.trim_end_matches(".md").to_lowercase();
            by_name.entry(stem.clone()).or_insert(i);
            if let Some(last) = stem.rsplit('/').next() {
                by_name.entry(last.to_string()).or_insert(i);
            }
            by_name.entry(cortex_core::note::slug(&n.title)).or_insert(i);
            by_name.entry(cortex_core::note::fold(&n.title)).or_insert(i);
        }
        let index: HashMap<(String, String), usize> = nodes.iter().enumerate().map(|(i, n)| ((n.folder.clone(), n.path.clone()), i)).collect();
        let mut edges = Vec::new();
        let mut seen = HashSet::new();
        for (f, p, dst) in &data.links {
            let Some(&a) = index.get(&(f.clone(), p.clone())) else {
                continue;
            };
            let d = dst.trim().trim_end_matches(".md").to_lowercase();
            let b = by_name.get(&d).or_else(|| by_name.get(&cortex_core::note::slug(&d))).or_else(|| by_name.get(&cortex_core::note::fold(&d)));
            if let Some(&b) = b {
                if a != b && seen.insert((a.min(b), a.max(b))) {
                    edges.push((a, b, false));
                }
            }
        }
        // chaque note reliée au résumé de sa catégorie (ou du plus proche parent qui en a un)
        let summaries: HashMap<String, usize> = nodes.iter().enumerate().filter(|(_, n)| n.hub).map(|(i, n)| (model::dir_of(&n.path).to_string(), i)).collect();
        for (i, n) in nodes.iter().enumerate() {
            let mut dir = model::dir_of(&n.path).to_string();
            if n.hub {
                dir = model::dir_of(&dir).to_string();
            }
            loop {
                if let Some(&s) = summaries.get(&dir) {
                    if s != i && seen.insert((i.min(s), i.max(s))) {
                        edges.push((i, s, true));
                    }
                    break;
                }
                if dir.is_empty() {
                    break;
                }
                dir = model::dir_of(&dir).to_string();
            }
        }
        // les groupes, les plus gros d'abord ; « autres » à la fin
        let mut count: HashMap<String, usize> = HashMap::new();
        for n in &nodes {
            let e = count.entry(n.group.clone()).or_default();
            if !n.folder.is_empty() {
                *e += 1;
            }
        }
        let mut groups: Vec<Group> = count
            .into_iter()
            .map(|(k, c)| {
                let label = labels.get(&format!("projects/{k}")).filter(|_| k != "autres").cloned().unwrap_or_else(|| k.clone());
                Group { key: k, label, count: c }
            })
            .collect();
        groups.sort_by(|a, b| (a.key == "autres").cmp(&(b.key == "autres")).then(b.count.cmp(&a.count)).then(a.label.cmp(&b.label)));
        // les places : les anciennes, sinon autour du centre du groupe (un cercle de groupes)
        let gi: HashMap<&str, usize> = groups.iter().enumerate().map(|(i, g)| (g.key.as_str(), i)).collect();
        let ng = groups.len().max(1) as f32;
        let known: Vec<Option<Vec2>> = nodes.iter().map(|n| old.get(&(n.folder.clone(), n.path.clone())).copied()).collect();
        let fresh = !known.iter().any(Option::is_some);
        let added = known.iter().any(Option::is_none);
        let pos: Vec<Vec2> = nodes
            .iter()
            .enumerate()
            .map(|(i, n)| {
                if let Some(p) = known[i] {
                    return p;
                }
                let h = hash(&n.path);
                let jitter = vec2((h & 0xffff) as f32 / 65535.0 - 0.5, ((h >> 16) & 0xffff) as f32 / 65535.0 - 0.5);
                // une note ajoutée : près des voisines déjà placées
                let near: Vec<Vec2> = edges.iter().filter_map(|&(a, b, _)| if a == i { known[b] } else if b == i { known[a] } else { None }).collect();
                if !near.is_empty() {
                    return near.iter().fold(Vec2::ZERO, |s, p| s + *p) / near.len() as f32 + jitter * 40.0;
                }
                let a = gi.get(n.group.as_str()).copied().unwrap_or(0) as f32 / ng * std::f32::consts::TAU;
                vec2(a.cos(), a.sin()) * SIZE * 0.3 + if n.hub { Vec2::ZERO } else { jitter * 160.0 }
            })
            .collect();
        self.nodes = nodes;
        self.edges = edges;
        self.groups = groups;
        self.pos = pos;
        if fresh {
            // le premier placement : en entier, sans le montrer
            self.temp = SIZE / 10.0;
            self.steps = STEPS;
            self.hidden = !self.nodes.is_empty();
        } else if added {
            // des notes ajoutées : une reprise douce ; rien d'ajouté (une note changée, retirée) : rien ne bouge
            self.temp = self.temp.max(SIZE / 60.0);
            self.steps = self.steps.max(WARM_STEPS);
        }
        self.built = true;
    }

    /// Quelques pas du placement, dans le temps donné ; rend s'il reste à faire.
    pub fn settle(&mut self, budget: Duration) -> bool {
        let start = Instant::now();
        let n = self.nodes.len();
        if n == 0 {
            self.steps = 0;
            return false;
        }
        let k = (SIZE * SIZE / n as f32).sqrt() * 0.55;
        let mut degree = vec![0usize; n];
        for &(a, b, _) in &self.edges {
            degree[a] += 1;
            degree[b] += 1;
        }
        // la répulsion ne porte qu'à 6 k : une grille de cette taille, seules les cases voisines comptent
        let cell = k * 6.0;
        let mut grid: HashMap<(i32, i32), Vec<usize>> = HashMap::new();
        while self.steps > 0 && start.elapsed() < budget {
            let mut disp = vec![Vec2::ZERO; n];
            grid.clear();
            let key = |p: Vec2| ((p.x / cell).floor() as i32, (p.y / cell).floor() as i32);
            for (i, p) in self.pos.iter().enumerate() {
                grid.entry(key(*p)).or_default().push(i);
            }
            for i in 0..n {
                let (cx, cy) = key(self.pos[i]);
                for gx in cx - 1..=cx + 1 {
                    for gy in cy - 1..=cy + 1 {
                        let Some(list) = grid.get(&(gx, gy)) else { continue };
                        for &j in list {
                            if j <= i {
                                continue;
                            }
                            let mut d = self.pos[i] - self.pos[j];
                            let mut dist = d.length();
                            if dist < 0.01 {
                                d = vec2(((i * 7 + j) % 5) as f32 - 2.0, ((i + j * 3) % 5) as f32 - 2.0) * 0.1 + vec2(0.05, 0.0);
                                dist = d.length();
                            }
                            if dist > cell {
                                continue;
                            }
                            let f = k * k / dist;
                            let v = d / dist * f;
                            disp[i] += v;
                            disp[j] -= v;
                        }
                    }
                }
            }
            for &(a, b, member) in &self.edges {
                let d = self.pos[a] - self.pos[b];
                let dist = d.length().max(0.01);
                let f = dist * dist / k * if member { 0.6 } else { 1.0 };
                let v = d / dist * f;
                disp[a] -= v;
                disp[b] += v;
            }
            for (i, d) in disp.iter_mut().enumerate() {
                // vers le centre : les îlots ne partent pas
                let pull = if degree[i] == 0 { 0.12 } else { 0.03 };
                *d -= self.pos[i] * pull * k / 10.0;
                let len = d.length();
                if len > 0.0 {
                    self.pos[i] += *d / len * len.min(self.temp);
                }
            }
            self.temp = (self.temp * 0.985).max(0.5);
            self.steps -= 1;
        }
        if self.steps == 0 {
            self.hidden = false;
        }
        self.steps > 0
    }

    /// Les nœuds montrés, selon les filtres.
    pub fn visible(&self) -> Vec<bool> {
        let f = &self.filters;
        let mut v: Vec<bool> = self
            .nodes
            .iter()
            .map(|n| {
                if n.folder.is_empty() {
                    return !f.hidden.contains(&n.group);
                }
                let me = n.author.is_empty() || n.author == "@user";
                let private = matches!(Ai::decode(&n.ai), Ai::No);
                !f.hidden.contains(&n.group) && (if me { f.me } else { f.agents }) && (if private { f.private } else { f.ai })
            })
            .collect();
        let focus = self.focus.as_ref().and_then(|(fo, p)| self.nodes.iter().position(|n| &n.folder == fo && &n.path == p));
        if let (Some(start), d) = (focus, f.depth) {
            if d > 0 {
                let mut adj: Vec<Vec<usize>> = vec![Vec::new(); self.nodes.len()];
                for &(a, b, _) in &self.edges {
                    adj[a].push(b);
                    adj[b].push(a);
                }
                let mut dist = vec![u8::MAX; self.nodes.len()];
                dist[start] = 0;
                let mut q = VecDeque::from([start]);
                while let Some(i) = q.pop_front() {
                    if dist[i] >= d {
                        continue;
                    }
                    for &j in &adj[i] {
                        if dist[j] == u8::MAX {
                            dist[j] = dist[i] + 1;
                            q.push_back(j);
                        }
                    }
                }
                for (i, ok) in v.iter_mut().enumerate() {
                    *ok = *ok && dist[i] != u8::MAX || i == start;
                }
            }
        }
        // le nœud d'une catégorie sans résumé ne reste que s'il lui reste une note montrée
        let mut keep: Vec<bool> = self.nodes.iter().zip(&v).map(|(n, v)| *v && !n.folder.is_empty()).collect();
        let mut changed = true;
        while changed {
            changed = false;
            for &(a, b, member) in &self.edges {
                if member {
                    for (x, y) in [(a, b), (b, a)] {
                        if keep[x] && !keep[y] && v[y] && self.nodes[y].folder.is_empty() {
                            keep[y] = true;
                            changed = true;
                        }
                    }
                }
            }
        }
        for (i, n) in self.nodes.iter().enumerate() {
            if n.folder.is_empty() && !keep[i] {
                v[i] = false;
            }
        }
        v
    }

    fn color(&self, t: &Tokens, group: &str) -> Color32 {
        if group == "autres" {
            t.text3
        } else {
            t.domain_color(group)
        }
    }
}

/// Le graphe au centre.
pub fn show(ui: &mut Ui, cx: &mut Cx, g: &mut Graph) {
    let t = cx.t;
    if !g.built {
        g.build(cx.data);
    }
    // le premier placement se fait sans le montrer (30 ms par image) ; une reprise, sous les yeux mais douce
    let first = g.hidden;
    if g.settle(Duration::from_millis(if first { 30 } else { 8 })) {
        ui.ctx().request_repaint();
    }
    let visible = g.visible();
    let shown = visible.iter().zip(&g.nodes).filter(|(v, n)| **v && !n.folder.is_empty()).count();
    let links = g.edges.iter().filter(|(a, b, m)| !m && visible[*a] && visible[*b]).count();
    let mut center = false;
    egui::Frame::new().inner_margin(egui::Margin { left: 20, right: 20, top: 0, bottom: 0 }).show(ui, |ui| {
        ui.allocate_ui_with_layout(vec2(ui.available_width(), 44.0), egui::Layout::left_to_right(egui::Align::Center), |ui| {
            widgets::text(ui, "Graphe", theme::bold(theme::TEXT), t.text1);
            widgets::text(ui, &format!("{shown} notes · {links} liens"), theme::body(theme::SMALL), t.text2);
            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                if widgets::button(ui, &t, None, "Centrer", widgets::Kind::Quiet, true).clicked() {
                    center = true;
                }
            });
        });
    });
    widgets::hline(ui, &t);
    let rect = ui.available_rect_before_wrap();
    let resp = ui.allocate_rect(rect, Sense::click_and_drag());
    if center {
        g.manual = false;
    }
    if g.hidden {
        // la progression du placement, pas les nœuds
        let done = 1.0 - g.steps as f32 / STEPS as f32;
        let p = ui.painter_at(rect);
        p.text(rect.center() - vec2(0.0, 16.0), Align2::CENTER_CENTER, "Placement des notes…", theme::body(theme::TEXT), t.text2);
        let bar = Rect::from_center_size(rect.center() + vec2(0.0, 10.0), vec2(220.0, 6.0));
        p.rect_filled(bar, 3.0, t.sunken);
        p.rect_filled(Rect::from_min_size(bar.min, vec2(bar.width() * done, bar.height())), 3.0, t.accent);
        return;
    }
    if !g.manual {
        // la vue glisse vers son cadre (sans sauter d'une image à l'autre), d'un coup au premier affichage
        let (z, o) = fit(g, &visible, rect);
        if first || g.zoom.is_nan() {
            (g.zoom, g.offset) = (z, o);
        } else {
            let a = 0.18;
            let (nz, no) = (g.zoom + (z - g.zoom) * a, g.offset + (o - g.offset) * a);
            if (nz - z).abs() > 1e-3 || (no - o).length() > 0.3 {
                (g.zoom, g.offset) = (nz, no);
                ui.ctx().request_repaint();
            } else {
                (g.zoom, g.offset) = (z, o);
            }
        }
    }
    if resp.dragged() {
        g.offset += resp.drag_delta();
        g.manual = true;
    }
    if resp.hovered() {
        let (scroll, pinch, at) = ui.input(|i| (i.smooth_scroll_delta.y, i.zoom_delta(), i.pointer.hover_pos()));
        let k = pinch * (scroll * 0.002).exp();
        if (k - 1.0).abs() > 1e-4 {
            let new = (g.zoom * k).clamp(0.2, 5.0);
            if let Some(at) = at {
                // le point sous la souris reste sous la souris
                let c = rect.center().to_vec2() + g.offset;
                let world = (at.to_vec2() - c) / g.zoom;
                g.offset = at.to_vec2() - rect.center().to_vec2() - world * new;
            }
            g.zoom = new;
            g.manual = true;
        }
    }
    let to_screen = |p: Vec2| -> Pos2 { (rect.center().to_vec2() + g.offset + p * g.zoom).to_pos2() };
    let painter = ui.painter_at(rect);
    // le nœud sous la souris
    let pointer = ui.input(|i| i.pointer.hover_pos()).filter(|p| rect.contains(*p));
    let radius = |n: &Node| if n.hub { 12.0 } else { 5.0 } * g.zoom.sqrt();
    g.hovered = pointer.and_then(|p| {
        (0..g.nodes.len())
            .filter(|&i| visible[i])
            .min_by(|&a, &b| {
                let da = to_screen(g.pos[a]).distance(p);
                let db = to_screen(g.pos[b]).distance(p);
                da.total_cmp(&db)
            })
            .filter(|&i| to_screen(g.pos[i]).distance(p) <= radius(&g.nodes[i]) + 6.0)
    });
    let focus = g.focus.as_ref().and_then(|(fo, p)| g.nodes.iter().position(|n| &n.folder == fo && &n.path == p));
    let lit = g.hovered.or(focus);
    for &(a, b, member) in &g.edges {
        if !visible[a] || !visible[b] {
            continue;
        }
        let on = lit.is_some_and(|h| h == a || h == b);
        let c = if on { t.text2 } else { theme::mix(t.line_strong, t.surface, if member { 0.35 } else { 0.0 }) };
        painter.line_segment([to_screen(g.pos[a]), to_screen(g.pos[b])], Stroke::new(if on { 2.0 } else { 1.0 }, c));
    }
    for (i, n) in g.nodes.iter().enumerate() {
        if !visible[i] {
            continue;
        }
        let p = to_screen(g.pos[i]);
        let r = radius(n);
        let color = g.color(&t, &n.group);
        painter.circle_filled(p, r, color);
        if Some(i) == lit {
            painter.circle_stroke(p, r + 4.0, Stroke::new(1.5, t.accent));
        }
        let label = n.hub || Some(i) == lit || g.zoom >= 1.6;
        if label {
            let font = if n.hub { theme::body(theme::SMALL) } else { theme::body(theme::CAPTION) };
            painter.text(p + vec2(0.0, r + 9.0), Align2::CENTER_CENTER, &n.title, font, t.text1);
        }
    }
    // la carte de la note survolée (ou d'où l'on vient)
    if let Some(i) = lit {
        let n = &g.nodes[i];
        let card = Rect::from_min_size(rect.min + vec2(24.0, 24.0), vec2(300.0, 112.0));
        let mut child = ui.new_child(egui::UiBuilder::new().max_rect(card));
        egui::Frame::new()
            .fill(t.raised)
            .stroke(Stroke::new(1.0, t.line))
            .corner_radius(CornerRadius::same(theme::RADIUS))
            .inner_margin(egui::Margin::symmetric(14, 12))
            .show(&mut child, |ui| {
                ui.set_width(272.0);
                ui.spacing_mut().item_spacing.y = 4.0;
                let what = match (n.folder.is_empty(), g.hovered.is_some()) {
                    (true, _) => "Catégorie",
                    (false, true) => "Note survolée",
                    (false, false) => "Note d'où l'on vient",
                };
                widgets::text(ui, what, theme::body(theme::CAPTION), t.text2);
                widgets::text(ui, &widgets::ellipsis(ui, &n.title, &theme::bold(theme::H3), 272.0), theme::bold(theme::H3), t.text1);
                let sub = if n.folder.is_empty() {
                    let count = g.edges.iter().filter(|(a, b, m)| *m && (g.nodes[*a].path == n.path || g.nodes[*b].path == n.path)).count();
                    format!("{} · {count} note{}", model::dir_of(&n.path), if count > 1 { "s" } else { "" })
                } else {
                    format!("{} · {} · {} séance{}", model::dir_of(&n.path), model::author(&n.author), n.usage, if n.usage > 1 { "s" } else { "" })
                };
                widgets::text(ui, &widgets::ellipsis(ui, &sub, &theme::body(theme::CAPTION), 272.0), theme::body(theme::CAPTION), t.text2);
                ui.horizontal(|ui| {
                    ui.spacing_mut().item_spacing.x = 6.0;
                    if !n.folder.is_empty() {
                        widgets::ai_badge(ui, &t, &Ai::decode(&n.ai), false);
                    }
                    for tag in n.tags.iter().take(3) {
                        widgets::tag(ui, &t, tag);
                    }
                });
            });
    }
    if g.hovered.is_some() {
        ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
    }
    if resp.clicked() {
        if let Some(i) = g.hovered {
            let n = &g.nodes[i];
            if n.folder.is_empty() {
                cx.go(Route::Cat(model::dir_of(&n.path).to_string()));
            } else {
                cx.go(Route::Note { folder: n.folder.clone(), path: n.path.clone() });
            }
        }
    }
    if shown == 0 {
        painter.text(rect.center(), Align2::CENTER_CENTER, "Aucune note avec ces filtres", theme::body(theme::TEXT), t.text2);
    }
}

/// Le zoom et le décalage qui font tenir les nœuds montrés, centrés.
fn fit(g: &Graph, visible: &[bool], rect: Rect) -> (f32, Vec2) {
    let mut r = Rect::NOTHING;
    for (i, p) in g.pos.iter().enumerate() {
        if visible[i] {
            r.extend_with(p.to_pos2());
        }
    }
    if !r.is_finite() || r.min.x > r.max.x {
        return (1.0, Vec2::ZERO);
    }
    let size = r.size() + vec2(120.0, 120.0);
    let zoom = (rect.width() / size.x).min(rect.height() / size.y).clamp(0.2, 2.0);
    (zoom, -r.center().to_vec2() * zoom)
}

/// Le panneau des filtres.
pub fn panel(ui: &mut Ui, t: &Tokens, g: &mut Graph) {
    egui::ScrollArea::vertical().id_salt("graph-filters").auto_shrink([false, false]).show(ui, |ui| {
        egui::Frame::new().inner_margin(egui::Margin::symmetric(16, 14)).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 6.0;
            widgets::text(ui, "Filtres", theme::bold(theme::H3), t.text1);
            ui.add_space(6.0);
            widgets::text(ui, "Domaines et projets", theme::body(theme::SMALL), t.text2);
            let groups = g.groups.clone();
            for gr in &groups {
                let mut on = !g.filters.hidden.contains(&gr.key);
                let color = g.color(t, &gr.key);
                if check(ui, t, &mut on, Some(color), &gr.label, Some(gr.count)) {
                    if on {
                        g.filters.hidden.remove(&gr.key);
                    } else {
                        g.filters.hidden.insert(gr.key.clone());
                    }
                }
            }
            ui.add_space(8.0);
            widgets::text(ui, "Auteur", theme::body(theme::SMALL), t.text2);
            check(ui, t, &mut g.filters.me, None, "moi", None);
            check(ui, t, &mut g.filters.agents, None, "les agents", None);
            ui.add_space(8.0);
            widgets::text(ui, "Visibilité", theme::body(theme::SMALL), t.text2);
            ui.horizontal(|ui| {
                let mut on = g.filters.ai;
                if check_box(ui, t, &mut on) {
                    g.filters.ai = on;
                }
                widgets::pill(ui, "Vu par l'IA", Some(Icon::Sparkle), t.ai_bg, t.ai_ink, None);
            });
            ui.horizontal(|ui| {
                let mut on = g.filters.private;
                if check_box(ui, t, &mut on) {
                    g.filters.private = on;
                }
                widgets::pill(ui, "Privé", Some(Icon::Lock), t.priv_bg, t.priv_ink, None);
            });
            ui.add_space(8.0);
            widgets::text(ui, "Profondeur autour de la note", theme::body(theme::SMALL), t.text2);
            let has_focus = g.focus.is_some();
            ui.horizontal(|ui| {
                ui.spacing_mut().item_spacing.x = 0.0;
                for (d, label) in [(1u8, "1"), (2, "2"), (3, "3"), (0, "tout")] {
                    let on = if has_focus { g.filters.depth == d } else { d == 0 };
                    let w = if d == 0 { 50.0 } else { 34.0 };
                    let (r, resp) = ui.allocate_exact_size(vec2(w, 30.0), if has_focus { Sense::click() } else { Sense::hover() });
                    let p = ui.painter();
                    p.rect(r, CornerRadius::ZERO, if on { t.accent } else { t.raised }, Stroke::new(1.0, t.line_strong), StrokeKind::Inside);
                    p.text(
                        r.center(),
                        Align2::CENTER_CENTER,
                        label,
                        theme::body(theme::SMALL),
                        if on {
                            t.on_accent
                        } else if has_focus {
                            t.text1
                        } else {
                            t.text3
                        },
                    );
                    if resp.clicked() {
                        g.filters.depth = d;
                    }
                }
            });
            if !has_focus {
                widgets::wrapped(
                    ui,
                    "Ouvert depuis une note (Mémoire › Graphe de la note), le graphe se limite à ses voisines.",
                    theme::body(theme::CAPTION),
                    t.text3,
                );
            }
        });
    });
}

/// Une case à cocher et son texte ; rend si elle a changé.
fn check(ui: &mut Ui, t: &Tokens, on: &mut bool, dot: Option<Color32>, label: &str, count: Option<usize>) -> bool {
    let mut changed = false;
    ui.horizontal(|ui| {
        ui.spacing_mut().item_spacing.x = 8.0;
        changed = check_box(ui, t, on);
        if let Some(c) = dot {
            widgets::dot(ui, c);
        }
        if widgets::text(ui, label, theme::body(theme::TEXT), t.text1).interact(Sense::click()).clicked() {
            *on = !*on;
            changed = true;
        }
        if let Some(n) = count {
            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                widgets::text(ui, &n.to_string(), theme::body(theme::CAPTION), t.text3);
            });
        }
    });
    changed
}

fn check_box(ui: &mut Ui, t: &Tokens, on: &mut bool) -> bool {
    let (r, resp) = ui.allocate_exact_size(vec2(18.0, 18.0), Sense::click());
    let p = ui.painter();
    if *on {
        p.rect_filled(r, 4.0, t.accent);
        crate::icons::paint(p, r.shrink(3.0), Icon::Check, t.on_accent);
    } else {
        p.rect(r, 4.0, t.raised, Stroke::new(1.0, t.line_strong), StrokeKind::Inside);
    }
    if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
        *on = !*on;
        return true;
    }
    false
}

#[cfg(test)]
mod tests {
    use super::*;

    fn meta(path: &str, title: &str) -> Meta {
        Meta {
            folder: "perso".into(),
            path: path.into(),
            title: title.into(),
            kind: "note".into(),
            author: String::new(),
            updated: "2026-11-21".into(),
            valid: true,
            ai: "yes".into(),
            lang: String::new(),
            conflict_of: String::new(),
        }
    }

    #[test]
    fn nodes_edges_groups() {
        let all = vec![
            meta("domains/dev/fasmarm/_summary.md", "fasmarm"),
            meta("domains/dev/fasmarm/pieges.md", "Pièges FASMARM"),
            meta("projects/korin/_summary.md", "Korin OS"),
            meta("projects/korin/wifi.md", "Wi-Fi"),
            meta("inbox/x.md", "x"),
        ];
        let data = Data {
            tree: model::tree(&all),
            links: vec![("perso".into(), "projects/korin/wifi.md".into(), "pièges fasmarm".into())],
            all,
            ..Default::default()
        };
        let mut g = Graph::default();
        g.build(&data);
        // quatre notes, et le nœud de « dev » qui n'a pas de résumé
        assert_eq!(g.nodes.len(), 5);
        let at = |p: &str| g.nodes.iter().position(|n| n.path == p).unwrap();
        assert!(g.nodes[at("domains/dev/_summary.md")].folder.is_empty());
        assert!(g.edges.contains(&(at("domains/dev/fasmarm/_summary.md"), at("domains/dev/_summary.md"), true)));
        assert_eq!(g.nodes[at("projects/korin/_summary.md")].title, "Korin OS");
        assert_eq!(g.nodes[at("domains/dev/fasmarm/pieges.md")].group, "fasmarm");
        // le lien par le titre, et l'appartenance au résumé
        assert!(g.edges.contains(&(at("projects/korin/wifi.md"), at("domains/dev/fasmarm/pieges.md"), false)));
        assert!(g.edges.contains(&(at("projects/korin/wifi.md"), at("projects/korin/_summary.md"), true)));
        assert_eq!(g.groups.iter().find(|x| x.key == "korin").unwrap().label, "Korin OS");
        while g.settle(Duration::from_millis(50)) {}
        // la profondeur 1 autour de Wi-Fi : ses deux voisines
        g.focus = Some(("perso".into(), "projects/korin/wifi.md".into()));
        g.filters.depth = 1;
        assert_eq!(g.visible().iter().filter(|v| **v).count(), 3);
        g.filters.hidden.insert("fasmarm".into());
        assert_eq!(g.visible().iter().filter(|v| **v).count(), 2);
    }

    #[test]
    fn stays_still_when_reloaded() {
        let mut all: Vec<Meta> = (0..40).map(|i| meta(&format!("projects/p{}/n{i}.md", i % 4), &format!("Note {i}"))).collect();
        let data = Data { tree: model::tree(&all), all: all.clone(), ..Default::default() };
        let mut g = Graph::default();
        g.build(&data);
        assert!(g.hidden, "le premier placement ne se montre pas");
        while g.settle(Duration::from_millis(50)) {}
        let before: HashMap<String, Vec2> = g.nodes.iter().zip(&g.pos).map(|(n, p)| (n.path.clone(), *p)).collect();
        let now = |g: &Graph| -> HashMap<String, Vec2> { g.nodes.iter().zip(&g.pos).map(|(n, p)| (n.path.clone(), *p)).collect() };
        // relu sans note nouvelle (une note changée) : rien ne bouge
        g.invalidate();
        g.build(&data);
        assert_eq!((g.steps, g.hidden), (0, false));
        assert!(!g.settle(Duration::from_millis(50)));
        assert_eq!(now(&g), before);
        // une note ajoutée : une reprise douce, sans cacher le graphe ; les autres bougent peu
        all.push(meta("projects/p1/nouvelle.md", "Nouvelle"));
        let data = Data { tree: model::tree(&all), all, ..Default::default() };
        g.invalidate();
        g.build(&data);
        assert!(!g.hidden && g.steps == WARM_STEPS);
        while g.settle(Duration::from_millis(50)) {}
        let after = now(&g);
        let worst = before.iter().map(|(k, p)| (after[k] - *p).length()).fold(0.0f32, f32::max);
        assert!(worst < SIZE / 6.0, "{worst}");
    }
}
