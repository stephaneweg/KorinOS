// Muse Chat : une conversation de bureau avec la Muse (paquet musegadget, docs/MUSECHAT.md) et un avatar aux
// deux yeux cyan expressifs dessines en direct sur l'UIKit. L'envoi passe par envoi.py, le programme d'aide pose
// a cote de l'executable (/apps/musechat.app/envoi.py), lance dans un thread pour ne pas figer la fenetre.
#include <uikit.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <mutex>
#include <chrono>
#include <unistd.h>
#include <sys/wait.h>
#include <poll.h>

static struct ui_vars ui;
static const unsigned *s_jet;
static unsigned jet(int j) { return s_jet[j / 4] & 0xFFFFFF; }
#define TR(s) ((const char *)ui_tr((long)(s)))	// (data/lang-en.txt : le source est en francais)

static const int W = 780, H = 660, PANEL_H = 196;

enum Expr { NEUTRE, CURIEUX, PERPLEXE, AMUSE, FACHE, AMOUREUX, REFLEXION };
static Expr g_expr = NEUTRE;
static Expr g_pending_expr = NEUTRE;
static bool g_has_pending = false;
static double g_expr_since = 0;
static int g_mouse_x = W / 2, g_mouse_y = 300;
static long g_history = 0, g_input = 0, g_send = 0;
static std::string g_transcript;
static std::string g_status;
static std::string g_me;	// le nom de l'utilisateur dans l'historique ($USER, sinon « Moi »)
static std::string g_helper;	// le chemin de envoi.py

static std::mutex g_mu;
static bool g_busy = false, g_done = false;
static std::string g_result;
static int g_exit_code = 0;

static double now_s()
{
    using namespace std::chrono;
    return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
}

static std::string lower_ascii(std::string s)
{
    for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}
static bool has(const std::string &s, const char *w) { return s.find(w) != std::string::npos; }

// -1 : aucune emotion demandee
static int detect_emotion(const std::string &raw)
{
    std::string s = lower_ascii(raw);
    if (has(s, "amoureux") || has(s, "amoureuse") || has(s, "en amour")) return AMOUREUX;
    if (has(s, "fache") || has(s, "f\xc3\xa2" "ch") || has(s, "enerve") || has(s, "\xc3\xa9nerv") || has(s, "en colere")) return FACHE;
    if (has(s, "amuse") || has(s, "amus\xc3\xa9") || has(s, "joyeux") || has(s, "content")) return AMUSE;
    if (has(s, "perplexe") || has(s, "interrogatif") || has(s, "interrogation") || has(s, "confus")) return PERPLEXE;
    if (has(s, "curieux") || has(s, "curieuse")) return CURIEUX;
    if (has(s, "neutre") || has(s, "calme")) return NEUTRE;
    return -1;
}
static Expr expr_from_reply(const std::string &raw)
{
    int e = detect_emotion(raw);
    if (e >= 0) return (Expr)e;
    std::string s = lower_ascii(raw);
    if (has(s, "haha") || has(s, "rigol") || has(s, "sourire")) return AMUSE;
    if (has(s, "coeur") || has(s, "charme")) return AMOUREUX;
    return NEUTRE;
}
static const char *expr_name(Expr e)
{
    switch (e) {
    case CURIEUX: return TR("curieux");
    case PERPLEXE: return TR("perplexe");
    case AMUSE: return TR("amus\u00e9");
    case FACHE: return TR("f\u00e2ch\u00e9");
    case AMOUREUX: return TR("amoureux");
    case REFLEXION: return TR("je r\u00e9fl\u00e9chis...");
    default: return TR("content");
    }
}

// ---------- dessin de l'avatar ----------
static void ellipse(double cx, double cy, double rx, double ry, unsigned col)
{
    int32_t pts[28 * 2];
    for (int i = 0; i < 28; i++) {
        double a = i * 2 * M_PI / 28;
        pts[i * 2] = (int32_t)((cx + rx * cos(a)) * 16);
        pts[i * 2 + 1] = (int32_t)((cy + ry * sin(a)) * 16);
    }
    ui_vp_poly((long)pts, 28, col);
}
static void thick_line(double x0, double y0, double x1, double y1, double th, unsigned col)
{
    ui_vp_line((long)(x0 * 16), (long)(y0 * 16), (long)(x1 * 16), (long)(y1 * 16), (long)(th * 16), col);
}
static void arc(double cx, double cy, double rx, double ry, double a0, double a1, double th, unsigned col)
{
    int n = 18;
    for (int i = 0; i < n; i++) {
        double t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        thick_line(cx + rx * cos(t0), cy + ry * sin(t0), cx + rx * cos(t1), cy + ry * sin(t1), th, col);
    }
}
static void heart(double cx, double cy, double s, unsigned col)
{
    ellipse(cx - s * 0.42, cy - s * 0.30, s * 0.46, s * 0.46, col);
    ellipse(cx + s * 0.42, cy - s * 0.30, s * 0.46, s * 0.46, col);
    int32_t pts[6] = {(int32_t)((cx - s * 0.86) * 16), (int32_t)((cy - s * 0.12) * 16),
                      (int32_t)((cx + s * 0.86) * 16), (int32_t)((cy - s * 0.12) * 16),
                      (int32_t)(cx * 16), (int32_t)((cy + s * 0.95) * 16)};
    ui_vp_poly((long)pts, 3, col);
}

static long g_avatar_cv;    // le panneau de l'avatar : dessine dans ce canevas, puis montre d'un coup (sans scintillement)

static void paint_avatar(double t)
{
    if (g_avatar_cv) ui_canvas_begin(g_avatar_cv);
    const unsigned fond = 0x0B1220, fond2 = 0x14213D;
    const unsigned cyan = 0x3FE3EC, cyan_clair = 0xB8FBFF, rose = 0xFF6FA5, orange = 0xFFB347;
    ui_rbox(0, 0, W, PANEL_H, 0, fond2, fond);
    // petites etoiles / points de fond
    for (int i = 0; i < 26; i++) {
        int x = (i * 137 + 41) % W, y = (i * 53 + 17) % (PANEL_H - 24);
        ui_vp_disc(x * 16, y * 16, 18, 0x2A4A73);
    }
    ui_text((long)"Muse Chat", 22, 40, 0xFFFFFF, 22, (long)ui.font_b, 0);
    std::string sub = std::string(TR("avatar")) + " : " + expr_name(g_expr);
    ui_text((long)sub.c_str(), 22, 64, 0x9FD8E8, 13, (long)ui.font, 0);

    double cx = W / 2.0, cy = 104;
    double bob = sin(t * 1.7) * 3;
    cy += bob;
    // regard : suit la souris, sinon vagabonde
    double gx = (g_mouse_x - cx) / W * 16 + sin(t * 0.6) * 3;
    double gy = (g_mouse_y - cy) / H * 10 + cos(t * 0.45) * 2;
    if (g_expr == REFLEXION) { gx = sin(t * 2.2) * 7; gy = -8; }
    if (g_expr == CURIEUX) { gy -= 3; }
    // clignement
    double phase = fmod(t, 3.6);
    double blink = (phase > 3.42) ? 0.08 : 1.0;
    if (g_expr == AMUSE || g_expr == AMOUREUX) blink = 1.0;

    double ex[2] = {cx - 62, cx + 62};
    double ey[2] = {cy, cy};
    double rx = 27, ry = 36;
    unsigned eye_col = cyan;
    if (g_expr == CURIEUX) { ry = 42; ey[0] -= 5; }
    if (g_expr == PERPLEXE) { ey[0] -= 7; ey[1] += 4; }
    if (g_expr == FACHE) { ry = 24; eye_col = orange; }
    if (g_expr == REFLEXION) { ry = 28; }

    for (int i = 0; i < 2; i++) {
        double ryi = ry * blink;
        if (i == 1 && g_expr == PERPLEXE) ryi *= 0.62;
        if (g_expr == AMOUREUX) {
            double s = 30 + sin(t * 5 + i) * 2.5;
            heart(ex[i], ey[i], s, rose);
        } else if (g_expr == AMUSE) {
            arc(ex[i], ey[i] + 8, 27, 24, M_PI * 1.08, M_PI * 1.92, 9, cyan);
        } else {
            // halo puis oeil
            ellipse(ex[i], ey[i], rx + 9, ryi + 9, 0x123A4D);
            ellipse(ex[i] + gx * 0.35, ey[i] + gy * 0.35, rx, ryi, eye_col);
            if (blink > 0.5)
                ellipse(ex[i] + gx * 0.35 - 8, ey[i] + gy * 0.35 - ryi * 0.38, 6, 8, cyan_clair);
        }
    }
    // sourcils
    unsigned brow = 0xD9F6FF;
    if (g_expr == FACHE) {
        thick_line(ex[0] - 30, ey[0] - 52, ex[0] + 26, ey[0] - 30, 9, orange);
        thick_line(ex[1] + 30, ey[1] - 52, ex[1] - 26, ey[1] - 30, 9, orange);
    } else if (g_expr == CURIEUX) {
        arc(ex[0], ey[0] - 34, 30, 16, M_PI * 1.15, M_PI * 1.85, 6, brow);
        arc(ex[1], ey[1] - 26, 30, 13, M_PI * 1.15, M_PI * 1.85, 6, brow);
    } else if (g_expr == PERPLEXE) {
        thick_line(ex[0] - 28, ey[0] - 46, ex[0] + 28, ey[0] - 56, 6, brow);
        thick_line(ex[1] - 28, ey[1] - 38, ex[1] + 28, ey[1] - 30, 6, brow);
    }
    // bouche
    double my = cy + 62;
    if (g_expr == AMUSE) arc(cx, my - 12, 30, 22, M_PI * 0.12, M_PI * 0.88, 7, cyan);
    else if (g_expr == FACHE) arc(cx, my + 16, 24, 16, M_PI * 1.15, M_PI * 1.85, 7, orange);
    else if (g_expr == PERPLEXE) {
        for (int i = 0; i < 8; i++)
            thick_line(cx - 24 + i * 6, my + ((i % 2) ? -4 : 4), cx - 18 + i * 6, my + ((i % 2) ? 4 : -4), 5, cyan);
    } else if (g_expr == AMOUREUX) arc(cx, my - 8, 20, 15, M_PI * 0.15, M_PI * 0.85, 6, rose);
    else if (g_expr == CURIEUX) ellipse(cx, my, 8, 10, cyan);
    else if (g_expr == REFLEXION) {
        for (int i = 0; i < 3; i++) {
            double r = 4 + 2.5 * (0.5 + 0.5 * sin(t * 6 - i * 1.1));
            ui_vp_disc((long)((cx - 26 + i * 26) * 16), (long)(my * 16), (long)(r * 16), cyan);
        }
    } else arc(cx, my - 10, 22, 15, M_PI * 0.18, M_PI * 0.82, 6, cyan);
    if (g_avatar_cv) {
        ui_canvas_end();
        ui_w_draw(g_avatar_cv);
    }
    ui_update(0, 0, W, PANEL_H);
}

// ---------- envoi a Muse (thread separe) ----------
// envoi.py est dans le dossier de l'app : on le retrouve par /proc/self/exe (le seul fichier de /proc sous Korin).
static std::string find_helper()
{
    char exe[512];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = 0;
        std::string dir(exe);
        size_t slash = dir.rfind('/');
        if (slash != std::string::npos) {
            std::string p = dir.substr(0, slash) + "/envoi.py";
            if (access(p.c_str(), R_OK) == 0) return p;
        }
    }
    return "/apps/musechat.app/envoi.py";
}

// La reponse est la sortie de envoi.py ; sa sortie d'erreur porte les reprises du SDK (« VM fetch... ») et,
// en dernier, la raison d'un echec : seule cette derniere ligne est montree, et seulement sans reponse.
static void worker(std::string msg)
{
    std::string out, err;
    int code = -1;
    int inpipe[2], outpipe[2], errpipe[2];
    if (pipe(inpipe) == 0 && pipe(outpipe) == 0 && pipe(errpipe) == 0) {
        pid_t pid = fork();
        if (pid == 0) {
            dup2(inpipe[0], 0);
            dup2(outpipe[1], 1);
            dup2(errpipe[1], 2);
            close(inpipe[0]); close(inpipe[1]); close(outpipe[0]); close(outpipe[1]);
            close(errpipe[0]); close(errpipe[1]);
            // envoi.py ouvre sa propre session Link (docs/MUSECHAT.md, « Le programme d'aide »).
            execl("/bin/python3", "python3", g_helper.c_str(), (char *)nullptr);
            _exit(127);
        }
        close(inpipe[0]); close(outpipe[1]); close(errpipe[1]);
        const char *p = msg.data();
        size_t left = msg.size();
        while (left > 0) {
            ssize_t n = write(inpipe[1], p, left);
            if (n <= 0) break;
            p += n; left -= (size_t)n;
        }
        close(inpipe[1]);
        // les deux sorties a la fois : un canal plein ne doit pas bloquer l'autre
        struct pollfd fds[2] = {{outpipe[0], POLLIN, 0}, {errpipe[0], POLLIN, 0}};
        std::string *dst[2] = {&out, &err};
        int open_fds = 2;
        char buf[4096];
        while (open_fds > 0) {
            if (poll(fds, 2, -1) < 0) break;
            for (int i = 0; i < 2; i++) {
                if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
                ssize_t n = read(fds[i].fd, buf, sizeof(buf));
                if (n > 0) dst[i]->append(buf, (size_t)n);
                else { close(fds[i].fd); fds[i].fd = -1; open_fds--; }
            }
        }
        for (auto &f : fds) if (f.fd >= 0) close(f.fd);
        int st = 0;
        waitpid(pid, &st, 0);
        code = WIFEXITED(st) ? WEXITSTATUS(st) : -2;
    }
    // sans reponse : la derniere ligne de la sortie d'erreur dit pourquoi
    size_t last = out.find_first_not_of(" \n");
    if (last == std::string::npos) {
        while (!err.empty() && (err.back() == '\n' || err.back() == ' ')) err.pop_back();
        size_t nl = err.rfind('\n');
        out = (nl == std::string::npos) ? err : err.substr(nl + 1);
    }
    std::lock_guard<std::mutex> lk(g_mu);
    g_result = out;
    g_exit_code = code;
    g_done = true;
}

static std::string wrap_text(const std::string &text, size_t width)
{
    std::string out, line;
    size_t i = 0;
    while (i <= text.size()) {
        size_t sp = text.find_first_of(" \n", i);
        std::string word = text.substr(i, sp == std::string::npos ? sp : sp - i);
        if (!word.empty()) {
            if (!line.empty() && line.size() + 1 + word.size() > width) { out += line + "\n"; line.clear(); }
            if (!line.empty()) line += " ";
            line += word;
        }
        if (sp == std::string::npos) break;
        if (text[sp] == '\n') { out += line + "\n"; line.clear(); }
        i = sp + 1;
    }
    out += line;
    return out;
}

static void append_history(const std::string &who, const std::string &text)
{
    if (!g_transcript.empty()) g_transcript += "\n";
    g_transcript += wrap_text(who + " : " + text, 86) + "\n";
    ui_w_set_text(g_history, (long)g_transcript.c_str());
    ui_textarea_goto(g_history, (long)g_transcript.size());
    ui_w_draw(g_history);
}

static void set_expr(Expr e)
{
    g_expr = e;
    g_expr_since = now_s();
}

static void send_message()
{
    if (g_busy) return;
    const char *raw = (const char *)ui_w_get_text(g_input);
    std::string msg = raw ? raw : "";
    while (!msg.empty() && (msg.back() == ' ' || msg.back() == '\n')) msg.pop_back();
    if (msg.empty()) return;
    ui_w_set_text(g_input, (long)"");
    ui_w_draw(g_input);
    append_history(g_me, msg);
    int e = detect_emotion(msg);
    std::string low = lower_ascii(msg);
    if (e >= 0 && (has(low, "sois") || msg.size() < 40)) {
        set_expr((Expr)e);
        g_pending_expr = (Expr)e;
        g_has_pending = true;
    } else {
        g_has_pending = false;
    }
    g_busy = true;
    g_done = false;
    g_status = TR("Muse r\u00e9fl\u00e9chit...");
    std::thread(worker, msg).detach();
}

static void paint_all(double t)
{
    ui_fill(0, PANEL_H, W, H - PANEL_H, jet(TJ_FACE));
    paint_avatar(t);
    ui_w_draw(0);
    ui_text((long)g_status.c_str(), 18, H - 14, jet(TJ_TEXT2), 13, (long)ui.font, W - 36);
    ui_update_all();
}

int main()
{
    if (!uikit_open(&ui)) return 1;
    {
        char lang[80];
        snprintf(lang, sizeof lang, "/apps/musechat.app/lang-%s.txt", (const char *)ui_lang());
        ui_tr_load((long)lang);
    }
    s_jet = (const unsigned *)ui_tokens();
    g_helper = find_helper();
    const char *user = getenv("USER");
    g_me = (user && *user && strcmp(user, "root") != 0) ? user : TR("Moi");
    g_status = TR("Pr\u00eat. \u00c9cris-moi quelque chose !");
    if (ui_window_ex(-1, -1, W, H, (long)"Muse Chat", WF_GLYPH_LIGHT) <= 0) return 1;
    g_avatar_cv = ui_canvas(0, 0, W, PANEL_H);
    g_history = ui_textarea(16, PANEL_H + 14, W - 32, H - PANEL_H - 118, UTF_READONLY | UTA_VSCROLL);
    g_input = ui_textbox(16, H - 88, W - 150, 38, 0);
    ui_textbox_hint(g_input, (long)TR("\u00c9cris \u00e0 Muse... (essaie : sois amoureux)"));
    g_send = ui_pushbutton(W - 118, H - 88, 102, 38, (long)TR("Envoyer"), UB_DEFAULT);
    append_history("Muse", TR("Salut ! Je suis Muse, dans une fen\u00eatre Korin. "
                              "Demande-moi quelque chose, ou dis-moi : sois f\u00e2ch\u00e9, sois amoureux, "
                              "sois amus\u00e9, sois curieux, sois perplexe."));
    paint_all(now_s());
    ui_w_focus(g_input);
    double start = now_s(), last_paint = 0;
    std::string shown_status;
    for (;;) {
        long ev = ui_event(40);
        double t = now_s();
        if (ev == WEV_CLOSE) break;
        if (ev == WEV_MOUSE) {
            g_mouse_x = ui_ev_field(&ui, EV_X);
            g_mouse_y = ui_ev_field(&ui, EV_Y);
        }
        if (ev > 0) {
            long code = 0, taken = 0;
            long w = uikit_w_event(&code, &taken);
            if (code == UN_ACTIVATE && (w == g_send || w == g_input)) send_message();
        } else {
            ui_w_idle();
        }
        // passage en mode reflexion apres avoir montre l'emotion demandee
        if (g_busy && g_expr != REFLEXION && t - g_expr_since > 1.2) set_expr(REFLEXION);
        // reponse arrivee ?
        bool done = false;
        std::string result;
        int code_exit = 0;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            if (g_done) { done = true; result = g_result; code_exit = g_exit_code; g_done = false; }
        }
        if (done) {
            g_busy = false;
            // nettoyer les lignes techniques eventuelles
            std::string clean;
            size_t pos = 0;
            while (pos < result.size()) {
                size_t nl = result.find('\n', pos);
                std::string line = result.substr(pos, nl == std::string::npos ? nl : nl - pos);
                if (line.find("platform dependent") == std::string::npos) clean += line + "\n";
                if (nl == std::string::npos) break;
                pos = nl + 1;
            }
            while (!clean.empty() && (clean.back() == '\n' || clean.back() == ' ')) clean.pop_back();
            if (clean.empty())
                clean = std::string("(") + TR("pas de r\u00e9ponse, code du programme d'aide") + " " + std::to_string(code_exit) + ")";
            append_history("Muse", clean);
            set_expr(g_has_pending ? g_pending_expr : expr_from_reply(clean));
            g_has_pending = false;
            g_status = TR("Pr\u00eat.");
            ui_w_focus(g_input);
        }
        // l'avatar : 25 images par seconde au plus, meme si la souris envoie plus d'evenements
        if (t - last_paint >= 0.04) {
            last_paint = t;
            paint_avatar(t - start);
        }
        // statut : seulement s'il a change
        if (shown_status != g_status) {
            shown_status = g_status;
            ui_fill(0, H - 34, W, 34, jet(TJ_FACE));
            ui_text((long)g_status.c_str(), 18, H - 14, jet(TJ_TEXT2), 13, (long)ui.font, W - 36);
            ui_update(0, H - 34, W, 34);
        }
    }
    return 0;
}
