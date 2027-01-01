//! Les icônes de Cortex, dessinées au trait comme celles des maquettes (docs/maquettes/cortex) : pas de police
//! d'icônes, le même rendu sous Korin (dessin par le CPU) et sur le bureau. Une icône occupe un carré ; le trait est
//! de 1,4 px à 16 px.

use egui::epaint::{CubicBezierShape, PathShape, PathStroke};
use egui::{pos2, vec2, Color32, Painter, Pos2, Rect, Shape, Stroke};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Icon {
    Doc,
    Folder,
    User,
    Inbox,
    Lock,
    Code,
    Tag,
    Skill,
    Search,
    Sparkle,
    Link,
    Branch,
    Back,
    Forward,
    Sidebar,
    Panel,
    Check,
    Close,
    Pencil,
    Copy,
    Plus,
    ChevronRight,
    ChevronDown,
    More,
    Clock,
    Type,
    Eye,
    Refresh,
    Warning,
    Trash,
    Up,
    /// ☰ : le menu du cadre de Windows
    Menu,
    /// une commande (Bash), une séance
    Terminal,
    /// arrêter le tour
    Stop,
    /// envoyer
    Send,
    /// un filtre (entonnoir)
    Filter,
    /// trier
    Sort,
    /// le graphe des notes
    Graph,
    /// la capture rapide
    Bolt,
    /// un tableau
    Table,
    /// l'Accueil
    Home,
}

/// Dessine `icon` dans `rect` (un carré, centré s'il ne l'est pas).
pub fn paint(p: &Painter, rect: Rect, icon: Icon, color: Color32) {
    let s = rect.width().min(rect.height());
    let r = Rect::from_center_size(rect.center(), vec2(s, s));
    let k = s / 16.0;
    // un point de la grille de 16 × 16
    let at = |x: f32, y: f32| pos2(r.min.x + x * k, r.min.y + y * k);
    let st = Stroke::new((1.4 * k).max(1.0), color);
    let line = |a: (f32, f32), b: (f32, f32)| p.line_segment([at(a.0, a.1), at(b.0, b.1)], st);
    let poly = |pts: &[(f32, f32)], closed: bool| {
        let v: Vec<Pos2> = pts.iter().map(|&(x, y)| at(x, y)).collect();
        p.add(if closed { PathShape::closed_line(v, st) } else { PathShape::line(v, st) });
    };
    let rrect = |x0: f32, y0: f32, x1: f32, y1: f32, rad: f32| {
        p.rect_stroke(Rect::from_min_max(at(x0, y0), at(x1, y1)), rad * k, st, egui::StrokeKind::Middle);
    };
    let circle = |x: f32, y: f32, rad: f32| p.circle_stroke(at(x, y), rad * k, st);
    let dot = |x: f32, y: f32, rad: f32| p.circle_filled(at(x, y), rad * k, color);
    match icon {
        Icon::Doc => {
            poly(&[(4.0, 1.8), (9.5, 1.8), (12.5, 4.8), (12.5, 14.2), (4.0, 14.2)], true);
            poly(&[(9.5, 1.8), (9.5, 4.8), (12.5, 4.8)], false);
            line((6.0, 8.0), (10.5, 8.0));
            line((6.0, 10.5), (10.5, 10.5));
        }
        Icon::Folder => poly(&[(1.8, 3.5), (6.0, 3.5), (7.5, 5.0), (14.2, 5.0), (14.2, 12.8), (1.8, 12.8)], true),
        Icon::User => {
            circle(8.0, 5.5, 2.7);
            let v: Vec<Pos2> = [(2.8, 14.0), (3.4, 10.2), (8.0, 9.4), (12.6, 10.2), (13.2, 14.0)].iter().map(|&(x, y)| at(x, y)).collect();
            p.add(PathShape::line(v, st));
        }
        Icon::Inbox => {
            poly(&[(1.8, 9.0), (3.8, 3.0), (12.2, 3.0), (14.2, 9.0), (14.2, 13.2), (1.8, 13.2)], true);
            poly(&[(1.8, 9.0), (5.5, 9.0), (6.5, 10.8), (9.5, 10.8), (10.5, 9.0), (14.2, 9.0)], false);
        }
        Icon::Lock => {
            rrect(3.0, 7.0, 13.0, 14.0, 1.5);
            poly(&[(5.2, 7.0), (5.2, 5.0), (6.2, 3.0), (8.0, 2.4), (9.8, 3.0), (10.8, 5.0), (10.8, 7.0)], false);
        }
        Icon::Code => {
            poly(&[(5.5, 4.0), (1.8, 8.0), (5.5, 12.0)], false);
            poly(&[(10.5, 4.0), (14.2, 8.0), (10.5, 12.0)], false);
        }
        Icon::Tag => {
            poly(&[(1.8, 2.0), (8.0, 2.0), (14.2, 8.2), (8.2, 14.2), (1.8, 8.0)], true);
            dot(5.0, 5.2, 1.1);
        }
        Icon::Skill => {
            poly(&[(9.0, 1.5), (3.0, 9.0), (7.8, 9.0), (7.0, 14.5), (13.0, 7.0), (8.2, 7.0)], true);
        }
        Icon::Search => {
            circle(6.8, 6.8, 4.6);
            line((10.2, 10.2), (14.2, 14.2));
        }
        Icon::Sparkle => {
            poly(&[(7.0, 2.0), (8.3, 6.0), (12.0, 7.3), (8.3, 8.6), (7.0, 12.6), (5.7, 8.6), (2.0, 7.3), (5.7, 6.0)], true);
            line((12.5, 10.5), (12.5, 14.5));
            line((10.5, 12.5), (14.5, 12.5));
        }
        Icon::Link => {
            p.add(Shape::CubicBezier(CubicBezierShape::from_points_stroke(
                [at(7.0, 9.0), at(5.0, 11.5), at(3.0, 13.5), at(2.5, 11.0)],
                false,
                Color32::TRANSPARENT,
                PathStroke::new(st.width, color),
            )));
            rrect(1.8, 7.2, 8.8, 11.8, 2.3);
            rrect(7.2, 4.2, 14.2, 8.8, 2.3);
        }
        Icon::Branch => {
            circle(4.5, 3.5, 1.7);
            circle(4.5, 12.5, 1.7);
            circle(11.5, 5.5, 1.7);
            line((4.5, 5.2), (4.5, 10.8));
            p.add(Shape::CubicBezier(CubicBezierShape::from_points_stroke(
                [at(11.5, 7.2), at(11.5, 10.0), at(4.5, 8.5), at(4.5, 10.8)],
                false,
                Color32::TRANSPARENT,
                PathStroke::new(st.width, color),
            )));
        }
        Icon::Back => {
            line((13.5, 8.0), (2.5, 8.0));
            poly(&[(7.0, 3.5), (2.5, 8.0), (7.0, 12.5)], false);
        }
        Icon::Forward => {
            line((2.5, 8.0), (13.5, 8.0));
            poly(&[(9.0, 3.5), (13.5, 8.0), (9.0, 12.5)], false);
        }
        Icon::Sidebar => {
            rrect(1.8, 2.8, 14.2, 13.2, 1.5);
            line((5.8, 2.8), (5.8, 13.2));
        }
        Icon::Panel => {
            rrect(1.8, 2.8, 14.2, 13.2, 1.5);
            line((10.2, 2.8), (10.2, 13.2));
        }
        Icon::Check => poly(&[(2.8, 8.4), (6.2, 11.8), (13.2, 4.5)], false),
        Icon::Close => {
            line((3.5, 3.5), (12.5, 12.5));
            line((12.5, 3.5), (3.5, 12.5));
        }
        Icon::Pencil => {
            poly(&[(2.5, 13.5), (3.2, 10.4), (10.8, 2.8), (13.2, 5.2), (5.6, 12.8)], true);
            line((9.2, 4.4), (11.6, 6.8));
        }
        Icon::Copy => {
            rrect(5.2, 5.2, 14.0, 14.0, 1.5);
            poly(&[(10.8, 5.2), (10.8, 2.0), (2.0, 2.0), (2.0, 10.8), (5.2, 10.8)], false);
        }
        Icon::Plus => {
            line((8.0, 2.5), (8.0, 13.5));
            line((2.5, 8.0), (13.5, 8.0));
        }
        Icon::ChevronRight => poly(&[(6.0, 3.5), (10.5, 8.0), (6.0, 12.5)], false),
        Icon::ChevronDown => poly(&[(3.5, 6.0), (8.0, 10.5), (12.5, 6.0)], false),
        Icon::More => {
            dot(3.0, 8.0, 1.3);
            dot(8.0, 8.0, 1.3);
            dot(13.0, 8.0, 1.3);
        }
        Icon::Clock => {
            circle(8.0, 8.0, 6.0);
            poly(&[(8.0, 4.5), (8.0, 8.0), (10.6, 9.6)], false);
        }
        Icon::Type => {
            line((3.0, 3.5), (13.0, 3.5));
            line((8.0, 3.5), (8.0, 13.5));
        }
        Icon::Eye => {
            poly(&[(1.5, 8.0), (4.0, 4.8), (8.0, 3.6), (12.0, 4.8), (14.5, 8.0), (12.0, 11.2), (8.0, 12.4), (4.0, 11.2)], true);
            circle(8.0, 8.0, 2.0);
        }
        Icon::Refresh => {
            poly(&[(13.0, 3.0), (13.0, 6.5), (9.5, 6.5)], false);
            poly(&[(12.6, 6.2), (11.0, 3.9), (8.0, 3.0), (4.6, 4.2), (3.0, 7.4), (3.6, 10.6), (6.0, 12.8), (9.2, 13.0), (12.0, 11.2)], false);
        }
        Icon::Warning => {
            poly(&[(8.0, 2.0), (14.5, 13.5), (1.5, 13.5)], true);
            line((8.0, 6.5), (8.0, 9.5));
            dot(8.0, 11.6, 0.9);
        }
        Icon::Trash => {
            line((2.5, 4.0), (13.5, 4.0));
            poly(&[(6.0, 4.0), (6.0, 2.2), (10.0, 2.2), (10.0, 4.0)], false);
            poly(&[(3.8, 4.0), (4.6, 14.0), (11.4, 14.0), (12.2, 4.0)], false);
        }
        Icon::Up => {
            line((8.0, 13.5), (8.0, 2.5));
            poly(&[(3.5, 7.0), (8.0, 2.5), (12.5, 7.0)], false);
        }
        Icon::Menu => {
            line((2.5, 4.0), (13.5, 4.0));
            line((2.5, 8.0), (13.5, 8.0));
            line((2.5, 12.0), (13.5, 12.0));
        }
        Icon::Terminal => {
            rrect(1.8, 2.5, 14.2, 13.5, 1.5);
            poly(&[(4.5, 6.0), (6.8, 8.0), (4.5, 10.0)], false);
            line((8.2, 10.4), (11.5, 10.4));
        }
        Icon::Stop => {
            p.rect_filled(Rect::from_min_max(at(4.0, 4.0), at(12.0, 12.0)), 1.5 * k, color);
        }
        Icon::Send => {
            line((8.0, 13.5), (8.0, 3.0));
            poly(&[(3.8, 7.2), (8.0, 3.0), (12.2, 7.2)], false);
        }
        Icon::Filter => poly(&[(2.0, 3.0), (14.0, 3.0), (9.4, 8.6), (9.4, 13.4), (6.6, 12.0), (6.6, 8.6)], true),
        Icon::Sort => {
            line((5.0, 13.5), (5.0, 2.5));
            poly(&[(2.5, 5.0), (5.0, 2.5), (7.5, 5.0)], false);
            line((11.0, 2.5), (11.0, 13.5));
            poly(&[(8.5, 11.0), (11.0, 13.5), (13.5, 11.0)], false);
        }
        Icon::Graph => {
            circle(4.0, 4.0, 2.0);
            circle(12.0, 6.0, 2.0);
            circle(6.5, 12.5, 2.0);
            line((5.9, 4.5), (10.1, 5.5));
            line((4.6, 5.9), (5.9, 10.6));
            line((10.6, 7.5), (7.9, 11.0));
        }
        Icon::Bolt => poly(&[(9.5, 1.5), (3.5, 9.0), (7.8, 9.0), (6.5, 14.5), (12.5, 7.0), (8.2, 7.0)], true),
        Icon::Home => {
            poly(&[(1.8, 7.8), (8.0, 2.4), (14.2, 7.8)], false);
            poly(&[(3.6, 6.4), (3.6, 13.6), (12.4, 13.6), (12.4, 6.4)], false);
            poly(&[(6.5, 13.6), (6.5, 9.4), (9.5, 9.4), (9.5, 13.6)], false);
        }
        Icon::Table => {
            rrect(1.8, 2.8, 14.2, 13.2, 1.5);
            line((1.8, 6.2), (14.2, 6.2));
            line((1.8, 9.7), (14.2, 9.7));
            line((6.2, 2.8), (6.2, 13.2));
        }
    }
}
