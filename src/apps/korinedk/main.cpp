// Korin EDK -- client eD2k/eDonkey natif en C++ pour Korin OS (docs/KORINEDK.md).
// Sans argument : la fenetre UIKit a onglets (Serveurs, Recherches, Transferts, Lecteur). Avec --selftest, --search,
// --download-link... : les modes console (--help).
#include "ed2k.h"
#include "multi.h"
#include <dirent.h>
#include <sys/stat.h>
#include <uikit.h>
#include <mediakit.h>
#include <mediakit_abi.h>
#include <audiokit_abi.h>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <atomic>

using namespace edk;

#define TR(s) ((const char *)ui_tr((long)(s)))	// (data/lang-en.txt : le source est en francais)

// Les telechargements : HOME/downloads/korinedk/ (le dossier Telechargements des acces rapides, un sous-dossier
// pour les .part et .part.met), ou KORINEDK_DIR ; cree au besoin.
static std::string downloadsDir() {
    static std::string dir;
    if (dir.empty()) {
        const char *env = getenv("KORINEDK_DIR");
        if (env && *env) dir = env;
        else {
            std::string home = getenv("HOME") && *getenv("HOME") ? getenv("HOME") : "/home";
            mkdir((home + "/downloads").c_str(), 0755);
            dir = home + "/downloads/korinedk";
        }
        if (dir.back() != '/') dir += '/';
        mkdir(dir.substr(0, dir.size() - 1).c_str(), 0755);
    }
    return dir;
}

static bool selfTest() {
    bool ok = true;
    auto check = [&](const char *what, const std::string &got, const std::string &want) {
        bool good = got == want;
        printf("%s %s\n  obtenu : %s\n  attendu: %s\n", good ? "OK " : "KO ", what, got.c_str(), want.c_str());
        ok = ok && good;
    };
    check("MD4(vide)", toHex(md4Of("", 0)), "31d6cfe0d16ae931b73c59d7e0c089c0");
    check("MD4(abc)", toHex(md4Of("abc", 3)), "a448017aaf21d8525fc10ae87aa6729d");
    check("MD4(message digest)", toHex(md4Of("message digest", 14)), "d9130a8164549fe818874806e1c7014b");
    Ed2kLink link;
    bool parsed = parseLink("ed2k://|file|exemple%20libre.txt|12345|31d6cfe0d16ae931b73c59d7e0c089c0|/", link);
    printf("%s parseur de lien fichier : %s, %llu octets\n", parsed && link.name == "exemple libre.txt" ? "OK " : "KO ",
           link.name.c_str(), (unsigned long long)link.size);
    ok = ok && parsed;
    Ed2kLink slink;
    parsed = parseLink("ed2k://|server|176.123.5.89|4725|/", slink);
    printf("%s parseur de lien serveur : %s:%u\n", parsed ? "OK " : "KO ", slink.ip.c_str(), slink.port);
    ok = ok && parsed;
    check("categorie mp3", fileCategories()[categoryOf("morceau.mp3")].label, "Audio");
    check("categorie mkv", fileCategories()[categoryOf("film.mkv")].label, "Vid\u00e9o");
    check("categorie pdf", fileCategories()[categoryOf("livre.pdf")].label, "Documents");
    check("categorie iso", fileCategories()[categoryOf("debian.iso")].label, "Images disque");
    check("categorie inconnue", fileCategories()[categoryOf("truc.xyz")].label, "Autres");
    {
        MetData m;
        m.file.name = "exemple libre.bin";
        m.file.size = PART_SIZE + 12345;
        fromHex("31d6cfe0d16ae931b73c59d7e0c089c0", m.file.hash);
        m.hashset = {m.file.hash, m.file.hash};
        m.blocks.assign((size_t)blockCount(m.file.size), 0);
        m.blocks[0] = 1; m.blocks[1] = 1;
        m.partsVerified = {1, 0};
        Source src; src.ip = "127.0.0.1"; src.port = 4662; src.highId = true;
        m.sources = {src};
        std::string base = "/tmp/korinedk-selftest.bin";
        bool saved = saveMet(base, m);
        MetData back;
        bool loaded = saved && loadMetFile(metPathFor(base), back);
        bool same = loaded && back.file.name == m.file.name && back.file.size == m.file.size &&
                    back.blocks == m.blocks && back.partsVerified == m.partsVerified &&
                    back.hashset.size() == 2 && back.sources.size() == 1 &&
                    back.presentBytes() == 2 * BLOCK_SIZE;
        printf("%s aller-retour .part.met (reprise)\n", same ? "OK " : "KO ");
        ok = ok && same;
        remove(metPathFor(base).c_str());
    }
    return ok;
}

static Server *connectFirst(std::function<void(const std::string&)> log) {
    int only = getenv("KORINEDK_SERVER") ? atoi(getenv("KORINEDK_SERVER")) : -1;
    int idx = 0;
    for (auto &srv : knownServers()) {
        if (only >= 0 && idx++ != only) continue;
        auto *s = new Server();
        s->log = log;
        log("connexion a " + srv.name + " (" + srv.ip + ":" + std::to_string(srv.port) + ")...");
        if (s->login(srv)) return s;
        delete s;
    }
    return nullptr;
}

static int cliSearch(const std::string &query, bool tryDownload, int category = 0) {
    auto log = [](const std::string &m){ printf("[%s]\n", m.c_str()); fflush(stdout); };
    Server *srv = connectFirst(log);
    if (!srv) { printf("aucun serveur joignable\n"); return 1; }
    const char *typeValue = fileCategories()[category].serverValue;
    printf("recherche : %s (type %s, filtre serveur '%s')\n", query.c_str(),
           fileCategories()[category].label, typeValue);
    auto results = srv->search(query, 20, typeValue);
    size_t rawCount = results.size();
    if (category > 0)
        results.erase(std::remove_if(results.begin(), results.end(),
                      [category](const SearchResult &r){
                          return categoryOf(r.name, r.type) != category; }),
                      results.end());
    printf("%zu resultats (%zu avant filtre client par extension)\n", results.size(), rawCount);
    for (size_t i = 0; i < results.size() && i < 30; i++) {
        auto &r = results[i];
        printf("%2zu. %-60s %10s  sources %u (completes %u)  %s\n", i, r.name.substr(0,60).c_str(),
               humanSize(r.size).c_str(), r.sources, r.completeSources, toHex(r.hash).c_str());
        printf("     %llu octets, type %s\n", (unsigned long long)r.size, fileCategories()[categoryOf(r.name, r.type)].label);
    }
    if (tryDownload && !results.empty()) {
        // plus petit fichier avec des sources completes, pour le test
        uint64_t minSize = getenv("KORINEDK_DL_MIN") ? strtoull(getenv("KORINEDK_DL_MIN"), nullptr, 10) : 10240;
        uint64_t maxSize = getenv("KORINEDK_DL_MAX") ? strtoull(getenv("KORINEDK_DL_MAX"), nullptr, 10) : 20*1024*1024;
        SearchResult *best = nullptr;
        for (auto &r : results)
            if (r.size >= minSize && r.size < maxSize && r.completeSources > 0 &&
                (!best || r.completeSources > best->completeSources ||
                 (r.completeSources == best->completeSources && r.size < best->size))) best = &r;
        if (!best) { printf("pas de petit fichier telechargeable dans les resultats\n"); return 0; }
        printf("telechargement de test : %s (%s)\n", best->name.c_str(), humanSize(best->size).c_str());
        auto sources = srv->getSources(best->hash, best->size);
        printf("%zu sources, dont %zu High ID\n", sources.size(),
               (size_t)std::count_if(sources.begin(), sources.end(), [](const Source&s){return s.highId;}));
        Download dl;
        dl.file = *best;
        std::string safe = best->name;
        for (auto &c : safe) if (c == '/' || c == '\\') c = '_';
        dl.path = downloadsDir() + safe;
        DlStats st;
        long long lastPrint = 0;
        bool ok = downloadMulti(*srv, sources, dl,
            [&lastPrint](const Download &d, const DlStats &s){
                long long now = (long long)time(nullptr);
                if (now == lastPrint && !d.done) return;
                lastPrint = now;
                printf("\r  %s / %s - sources actives %d, en file %d, connues %d, parties verifiees %d/%d   ",
                       humanSize(d.received).c_str(), humanSize(d.file.size).c_str(),
                       s.sourcesActive, s.sourcesQueued, s.sourcesKnown,
                       s.partsVerified, s.partsTotal);
                fflush(stdout);
            },
            [srv, best]{ return srv->getSources(best->hash, best->size); },
            1800, &st);
        printf("\n%s : %s (pic %d source(s) active(s), repris %s)\n", ok ? "OK" : "KO",
               dl.path.c_str(), st.peakActive, humanSize(st.resumedBytes).c_str());
        return ok ? 0 : 2;
    }
    return 0;
}

// Telecharge (ou reprend) un lien ed2k://|file|... en multi-sources.
static int cliDownloadLink(const std::string &linkText) {
    Ed2kLink link;
    if (!parseLink(linkText, link) || link.isServer) {
        printf("lien fichier ed2k illisible\n");
        return 1;
    }
    auto log = [](const std::string &m){ printf("[%s]\n", m.c_str()); fflush(stdout); };
    Server *srv = connectFirst(log);
    if (!srv) { printf("aucun serveur joignable\n"); return 1; }
    Download dl;
    dl.file.name = link.name;
    dl.file.size = link.size;
    dl.file.hash = link.hash;
    std::string safe = link.name;
    for (auto &c : safe) if (c == '/' || c == '\\') c = '_';
    dl.path = downloadsDir() + safe;
    auto sources = srv->getSources(link.hash, link.size);
    printf("%zu sources, dont %zu High ID\n", sources.size(),
           (size_t)std::count_if(sources.begin(), sources.end(), [](const Source &x){ return x.highId; }));
    DlStats st;
    long long lastPrint = 0;
    bool ok = downloadMulti(*srv, sources, dl,
        [&lastPrint](const Download &d, const DlStats &s){
            long long now = (long long)time(nullptr);
            if (now == lastPrint && !d.done) return;
            lastPrint = now;
            printf("  %s / %s (%d %%) - sources actives %d, en file %d, connues %d, parties verifiees %d/%d - %s\n",
                   humanSize(d.received).c_str(), humanSize(d.file.size).c_str(),
                   d.file.size ? (int)(100 * d.received / d.file.size) : 0,
                   s.sourcesActive, s.sourcesQueued, s.sourcesKnown,
                   s.partsVerified, s.partsTotal, d.state.c_str());
            fflush(stdout);
        },
        [srv, link]{ return srv->getSources(link.hash, link.size); },
        1800, &st);
    printf("%s : %s\n  pic %d source(s) active(s), repris %s, parties verifiees %d/%d, parties corrompues refaites %d\n",
           ok ? "OK" : "KO", dl.path.c_str(), st.peakActive,
           humanSize(st.resumedBytes).c_str(), st.partsVerified, st.partsTotal, st.partsCorrupt);
    return ok ? 0 : 2;
}
static int cliPartInfo(const std::string &metPath) {
    MetData m;
    if (!loadMetFile(metPath, m)) { printf("met illisible : %s\n", metPath.c_str()); return 1; }
    int blocks = 0, parts = 0;
    for (uint8_t b : m.blocks) blocks += b;
    for (uint8_t b : m.partsVerified) parts += b;
    printf("%s\n  taille %s, hash %s\n  blocs presents %d/%zu (%s, %d %%), parties verifiees %d/%zu, hashset %zu, sources connues %zu\n",
           m.file.name.c_str(), humanSize(m.file.size).c_str(), toHex(m.file.hash).c_str(),
           blocks, m.blocks.size(), humanSize(m.presentBytes()).c_str(),
           m.file.size ? (int)(100 * m.presentBytes() / m.file.size) : 0,
           parts, m.partsVerified.size(), m.hashset.size(), m.sources.size());
    return 0;
}

// ---------------- interface Korin, facon aMule/eMule/Shareaza ----------------
// Barre d'outils en haut (Connexion, Kad, Serveurs, Recherches, Transferts,
// Partages, Lecteur), onglets a pages, barre de statut en bas.
static struct ui_vars ui;
static const unsigned *s_jet = nullptr;
static unsigned jet(int j) { return s_jet[j / 4] & 0xFFFFFF; }
static int W = 1120, H = 780;      // taille courante de la fenetre (layout, appele par on_resize)
static const int TOOLBAR_H = 64, STATUS_H = 30, BTN_H = 38;

enum Tab { TAB_SERVERS, TAB_SEARCH, TAB_TRANSFERS, TAB_PLAYER };
static int g_tab = TAB_SERVERS;

// widgets
static long wToolConnect, wToolKad, wToolServers, wToolSearch, wToolTransfers, wToolShared, wToolPlayer;
static long wSrvList, wSrvConnect, wSrvDisconnect, wJournal;
static long wSearchBox, wSearchType, wSearchBtn, wSearchDl, wResults;
static long wTransfers, wTrPreview, wTrPause, wTrCancel, wTrOpenFolder;
static long wPlayPath, wPlayBtn, wPlayPause, wPlayStop;
static std::vector<long> g_tabWidgets[4];
static int g_toolX[7], g_toolW = 104, g_typeX = 546;   // (layout)

static std::mutex g_mu;
static std::string g_status = "Non connect\u00e9";   // (traduit a l'affichage quand c'est un texte fixe)
static std::string g_journalText;
static std::vector<SearchResult> g_found;
struct UiDownload {
    Download dl;
    DlStats stats;
    int sources = 0;
    double speed = 0;              // octets/s, mesure entre deux rafraichissements
    uint64_t lastReceived = 0;
    long long lastMs = 0;
    std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>>(false);
    bool paused = false;
    bool running = false;
    bool cancelled = false;        // annulation : le partiel est supprime
};
static std::vector<UiDownload> g_dls;
static std::atomic<bool> g_dirty{true};
static Server *g_srv = nullptr;
static std::atomic<bool> g_connecting{false};
static std::mutex g_srvMu;         // une requete serveur a la fois
static int g_searchType = 0;       // index dans fileCategories()

static long long nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void uiLog(const std::string &m) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_journalText += m + "\n";
    if (g_journalText.size() > 12000) g_journalText.erase(0, g_journalText.size() - 12000);
    g_dirty = true;
}
static void setStatus(const std::string &m) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_status = m;
    g_dirty = true;
}
static std::string safeName(std::string n) {
    for (auto &c : n) if (c == '/' || c == '\\') c = '_';
    return n;
}
static std::string extOf(const std::string &n) {
    size_t p = n.rfind('.');
    std::string e = p == std::string::npos ? "" : n.substr(p + 1);
    for (auto &c : e) c = (char)tolower((uint8_t)c);
    return e;
}
static std::string typeOf(const SearchResult &r) {
    return fileCategories()[categoryOf(r.name, r.type)].label;
}

// ---------- connexion / recherche / telechargement (threads) ----------
static bool connectTo(int index) {
    if (g_srv && g_srv->connected) return true;
    if (g_connecting.exchange(true)) return false;
    auto &servers = knownServers();
    std::vector<int> order;
    if (index >= 0 && index < (int)servers.size()) order.push_back(index);
    for (int i = 0; i < (int)servers.size(); i++) if (i != index) order.push_back(i);
    Server *found = nullptr;
    for (int i : order) {
        auto *s = new Server();
        s->log = [](const std::string &m){ uiLog(m); };
        setStatus(std::string(TR("Connexion \u00e0")) + " " + servers[i].name + "...");
        uiLog("connexion a " + servers[i].name + " (" + servers[i].ip + ":" +
              std::to_string(servers[i].port) + ")...");
        if (s->login(servers[i])) { found = s; break; }
        delete s;
        if (index >= 0) break;   // serveur choisi explicitement : pas de repli silencieux
    }
    g_srv = found;
    g_connecting = false;
    if (!found) { setStatus("Aucun serveur joignable"); g_dirty = true; return false; }
    setStatus(found->info.name + " - ID " + std::to_string(found->myId) +
              (found->myId < 16777216 ? " (Low ID)" : " (High ID)"));
    g_dirty = true;
    return true;
}
static bool ensureServer() {
    if (g_srv && g_srv->connected) return true;
    return connectTo(-1);
}
static void disconnectServer() {
    if (g_srv) { g_srv->conn.close(); delete g_srv; g_srv = nullptr; }
    setStatus("Non connect\u00e9");
    uiLog("deconnecte du serveur");
    g_dirty = true;
}
static void doSearch(std::string query, int category) {
    if (!ensureServer()) return;
    const char *typeValue = fileCategories()[category].serverValue;
    uiLog("recherche : " + query + " (type " + fileCategories()[category].label +
          (typeValue[0] ? std::string(", filtre serveur '") + typeValue + "'" : std::string(", filtre client")) + ")");
    std::vector<SearchResult> results;
    {
        std::lock_guard<std::mutex> lk(g_srvMu);
        results = g_srv->search(query, 20, typeValue);
    }
    size_t raw = results.size();
    if (category > 0)
        results.erase(std::remove_if(results.begin(), results.end(),
                      [category](const SearchResult &r){
                          return categoryOf(r.name, r.type) != category; }),
                      results.end());
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_found = results;
    }
    uiLog(std::to_string(results.size()) + " resultats" +
          (category > 0 ? " (" + std::to_string(raw) + " avant filtre client par extension)" : ""));
    g_dirty = true;
}
// Lance ou reprend le transfert du slot (multi-sources, .part/.part.met).
static void runDownload(int slot) {
    SearchResult file;
    std::shared_ptr<std::atomic<bool>> cancel;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (slot < 0 || slot >= (int)g_dls.size() || g_dls[slot].running) return;
        g_dls[slot].running = true;
        g_dls[slot].paused = false;
        g_dls[slot].cancelled = false;
        g_dls[slot].cancel->store(false);
        g_dls[slot].dl.cancel = g_dls[slot].cancel.get();
        g_dls[slot].dl.state = "recherche de sources";
        file = g_dls[slot].dl.file;
        cancel = g_dls[slot].cancel;
    }
    g_dirty = true;
    if (!ensureServer()) {
        std::lock_guard<std::mutex> lk(g_mu);
        if (slot < (int)g_dls.size()) {
            g_dls[slot].running = false;
            g_dls[slot].paused = true;
            g_dls[slot].dl.state = "en pause (pas de serveur, reprise possible)";
        }
        g_dirty = true;
        return;
    }
    std::vector<Source> initial;
    {
        std::lock_guard<std::mutex> lk(g_srvMu);
        initial = g_srv->getSources(file.hash, file.size);
    }
    uiLog(std::to_string(initial.size()) + " sources pour " + file.name);
    Download work;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (slot >= (int)g_dls.size()) return;
        work = g_dls[slot].dl;
        work.cancel = cancel.get();
    }
    DlStats st;
    downloadMulti(*g_srv, initial, work,
        [slot](const Download &d, const DlStats &stats){
            std::lock_guard<std::mutex> lk(g_mu);
            if (slot < (int)g_dls.size()) {
                g_dls[slot].dl = d;
                g_dls[slot].stats = stats;
                g_dls[slot].sources = stats.sourcesKnown;
            }
            g_dirty = true;
        },
        [file](){
            std::lock_guard<std::mutex> lk(g_srvMu);
            return g_srv ? g_srv->getSources(file.hash, file.size)
                         : std::vector<Source>();
        }, 1800, &st);
    bool wasCancelled = false;
    std::string path;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (slot < (int)g_dls.size()) {
            g_dls[slot].dl = work;
            g_dls[slot].stats = st;
            g_dls[slot].running = false;
            g_dls[slot].paused = !work.done && !work.failed;
            wasCancelled = g_dls[slot].cancelled;
            path = g_dls[slot].dl.path;
            if (wasCancelled) g_dls[slot].dl.state = "annul\u00e9 (partiel supprim\u00e9)";
        }
    }
    if (wasCancelled && !path.empty()) {
        remove(partPathFor(path).c_str());
        remove(metPathFor(path).c_str());
        uiLog("transfert annule, fichier partiel supprime : " + file.name);
    }
    g_dirty = true;
}
static int addDownloadEntry(const SearchResult &file) {
    UiDownload entry;
    entry.dl.file = file;
    entry.dl.path = downloadsDir() + safeName(file.name);
    entry.dl.state = "en attente";
    entry.lastMs = nowMs();
    std::lock_guard<std::mutex> lk(g_mu);
    for (size_t i = 0; i < g_dls.size(); i++)
        if (g_dls[i].dl.file.hash == file.hash && g_dls[i].dl.file.size == file.size)
            return (int)i;   // deja dans les transferts : reprise du meme slot
    g_dls.push_back(entry);
    return (int)g_dls.size() - 1;
}
static void doDownload(int index) {
    SearchResult file;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (index < 0 || index >= (int)g_found.size()) return;
        file = g_found[index];
    }
    runDownload(addDownloadEntry(file));
}
// Au lancement : les .part.met du dossier deviennent des transferts en pause.
static void scanPartFiles() {
    DIR *dir = opendir(downloadsDir().c_str());
    if (!dir) return;
    const std::string suffix = ".part.met";
    while (dirent *e = readdir(dir)) {
        std::string name = e->d_name;
        if (name.size() <= suffix.size() ||
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        MetData met;
        if (!loadMetFile(downloadsDir() + name, met)) continue;
        UiDownload entry;
        entry.dl.file = met.file;
        entry.dl.path = downloadsDir() + name.substr(0, name.size() - suffix.size());
        entry.dl.received = met.presentBytes();
        entry.dl.state = "en pause (repris du disque)";
        entry.paused = true;
        entry.sources = (int)met.sources.size();
        entry.stats.sourcesKnown = (int)met.sources.size();
        entry.stats.resumedBytes = met.presentBytes();
        entry.stats.blocksTotal = (int)met.blocks.size();
        entry.stats.partsTotal = (int)met.partsVerified.size();
        for (uint8_t b : met.blocks) entry.stats.blocksPresent += b;
        for (uint8_t b : met.partsVerified) entry.stats.partsVerified += b;
        entry.lastMs = nowMs();
        entry.lastReceived = entry.dl.received;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            g_dls.push_back(entry);
        }
        uiLog("transfert repris du disque : " + met.file.name + " (" +
              humanSize(met.presentBytes()) + " / " + humanSize(met.file.size) + ")");
    }
    closedir(dir);
}

// ---------- lecteur integre (apercu, fichiers partiels compris) ----------
struct Player {
    std::string path, title, info, state = "aucun fichier";
    long audio = -1;
    long mk = -1;
    long snd = -1;
    struct mk_info minfo{};
    struct mk_frame frame{};
    bool haveFrame = false, video = false, paused = false, audioEnd = true;
    long long t0 = 0, pausedAt = 0;
    bool active() const { return audio >= 0 || mk >= 0; }
    void stop() {
        if (audio >= 0) { ak_play_stop(audio); audio = -1; }
        if (snd >= 0) { ak_close(snd); snd = -1; }
        if (mk >= 0) { mk_close(mk); mk = -1; }
        haveFrame = false; video = false; paused = false;
    }
    bool open(const std::string &p) {
        stop();
        path = p;
        title = p.substr(p.rfind('/') == std::string::npos ? 0 : p.rfind('/') + 1);
        info.clear();
        std::string e = extOf(p);
        bool maybeVideo = e == "webm" || e == "mkv" || e == "mp4" || e == "m4v" || e == "avi";
        if (maybeVideo && mediakit_kit_open()) {
            long h = mk_open((long)p.c_str());
            if (h >= 0) {
                mk_info(h, (long)&minfo);
                if (minfo.vtrack >= 0 && minfo.vok) {
                    mk = h; video = true;
                    info = std::string(minfo.container) + " " + minfo.vname + " " +
                           std::to_string(minfo.width) + "x" + std::to_string(minfo.height);
                    if (minfo.atrack >= 0 && minfo.aok && audiokit_kit_open() &&
                        mk_audio_open(h, 44100) == 0) {
                        snd = ak_open(44100, 2, 16, 0);
                        audioEnd = snd < 0;
                        if (snd >= 0) info += std::string(" + ") + minfo.aname;
                    }
                    if (snd < 0) { mk_select(h, minfo.vtrack, -1); audioEnd = true; }
                    haveFrame = mk_video_next(mk, (long)&frame) == 1;
                    t0 = nowMs();
                    state = "lecture vid\u00e9o";
                    uiLog("lecteur : " + title + " (" + info + ")");
                    return true;
                }
                info = std::string(TR("vid\u00e9o non d\u00e9codable par MediaKit")) + " (" + minfo.vname +
                       ") ; " + TR("H.264/AAC non pris en charge");
                mk_close(h);
            } else {
                info = std::string("MediaKit : ") + (const char *)mk_error_text(h);
            }
        }
        if (!audiokit_kit_open()) { state = "AudioKit absent"; return false; }
        long a = ak_play((long)p.c_str(), 0);
        if (a < 0) {
            state = "format non lu par AudioKit/MediaKit";
            uiLog("lecteur : impossible de lire " + title + " (" + info + ")");
            return false;
        }
        audio = a;
        long dec = ak_play_decoder(a);
        if (dec > 0) {
            long inf[AKI_SIZE / 8] = {0};
            ak_dec_info(dec, (long)inf);
            info = std::to_string(inf[AKI_RATE / 8]) + " Hz, " +
                   std::to_string(inf[AKI_CHANNELS / 8]) + " " + std::string(TR("canaux")) + ", " +
                   std::to_string(inf[AKI_DURATION / 8] / 1000) + " s (" + TR("selon l'en-t\u00eate") + ")";
        }
        state = "lecture audio";
        uiLog("lecteur : " + title + " (" + info + ")");
        return true;
    }
    void togglePause() {
        if (audio >= 0) {
            paused = !paused;
            ak_play_pause(audio, paused ? 1 : 0);
            state = paused ? "pause" : "lecture audio";
        } else if (mk >= 0) {
            if (!paused) { paused = true; pausedAt = nowMs(); state = "pause"; }
            else { paused = false; t0 += nowMs() - pausedAt; state = "lecture vid\u00e9o"; }
        }
        g_dirty = true;
    }
    void pump() {
        if (audio >= 0) {
            long st = ak_play_state(audio);
            if (st == 3 || st == 4) {
                state = st == 3 ? "termin\u00e9" : "erreur de lecture";
                stop();
                g_dirty = true;
            }
            return;
        }
        if (mk < 0 || paused) return;
        static short pcm[1024 * 2];
        while (!audioEnd && snd >= 0 && ak_space(snd) >= 1024 * 4) {
            long n = mk_audio_read(mk, (long)pcm, 1024, 0);
            if (n <= 0) { audioEnd = true; break; }
            ak_write(snd, (long)pcm, n * 4);
        }
        long long elapsedUs = (nowMs() - t0) * 1000;
        int guard = 0;
        while (haveFrame && frame.pts <= elapsedUs && guard++ < 8) {
            drawFrame();
            haveFrame = mk_video_next(mk, (long)&frame) == 1;
        }
        if (!haveFrame) {
            state = "termin\u00e9 (ou fin des donn\u00e9es pr\u00e9sentes)";
            stop();
            g_dirty = true;
        }
    }
    void drawFrame();
};
static Player g_player;
static int VIDEO_X = 24, VIDEO_Y = TOOLBAR_H + 118, VIDEO_W = W - 48, VIDEO_H = 440;   // (layout)
void Player::drawFrame() {
    if (mk < 0 || minfo.width <= 0 || minfo.height <= 0) return;
    long w = VIDEO_W, h = w * minfo.height / minfo.width;
    if (h > VIDEO_H) { h = VIDEO_H; w = h * minfo.width / minfo.height; }
    long x = VIDEO_X + (VIDEO_W - w) / 2, y = VIDEO_Y + (VIDEO_H - h) / 2;
    if (mk_video_convert(mk, (long)(ui.surf + y * ui.w + x), ui.w * 4, w, h) == 0)
        ui_update(x, y, w, h);
}

// ---------- dessin ----------
static void showTab(int tab) {
    g_tab = tab;
    for (int t = 0; t < 4; t++)
        for (long w : g_tabWidgets[t]) ui_w_show(w, t == tab ? 1 : 0);
    g_dirty = true;
}
static std::string barText(int pct) {
    std::string b;
    int filled = pct / 5;
    for (int i = 0; i < 20; i++) b += i < filled ? "\u2588" : "\u2591";
    return b + " " + std::to_string(pct) + " %";
}
static void refreshUi() {
    std::string status, journal;
    std::vector<SearchResult> found;
    long long now = nowMs();
    double totalSpeed = 0;
    int active = 0;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        status = g_status; journal = g_journalText; found = g_found;
        for (auto &e : g_dls) {
            long long dt = now - e.lastMs;
            if (dt >= 500) {
                e.speed = (double)(e.dl.received - e.lastReceived) * 1000.0 / (double)dt;
                e.lastReceived = e.dl.received;
                e.lastMs = now;
            }
            if (!e.dl.done && !e.dl.failed && !e.cancel->load()) active++;
            totalSpeed += e.speed;
        }
    }
    // fond + barre d'outils facon eMule
    ui_fill(0, 0, W, H, jet(TJ_FACE));
    ui_fill(0, 0, W, TOOLBAR_H, jet(TJ_SURFACE));
    ui_fill(0, TOOLBAR_H - 1, W, 1, jet(TJ_LINE));
    if (g_toolX[0] >= 180) {      // (fenetre etroite : les boutons prennent la place du titre)
        ui_text((long)"Korin EDK", 16, 28, jet(TJ_TEXT1), 19, (long)ui.font, 160);
        ui_text((long)"eDonkey / eD2k", 16, 50, jet(TJ_TEXT2), 12, (long)ui.font, 160);
    }
    // onglet courant souligne sous son bouton d'outils (Serveurs, Recherches, Transferts, Lecteur)
    static const int toolOfTab[4] = {2, 3, 4, 6};
    ui_fill(g_toolX[toolOfTab[g_tab]], TOOLBAR_H - 4, g_toolW, 3, jet(TJ_ACCENT));
    ui_w_set_text(wToolConnect, (long)(g_srv && g_srv->connected ? TR("D\u00e9connexion") : TR("Connexion")));

    if (g_tab == TAB_SERVERS) {
        ui_text((long)TR("Serveurs eD2k"), 16, TOOLBAR_H + 30, jet(TJ_TEXT1), 16, (long)ui.font, 400);
        ui_list_clear(wSrvList);
        for (auto &s : knownServers()) {
            bool current = g_srv && g_srv->connected && g_srv->info.ip == s.ip && g_srv->info.port == s.port;
            std::string row = std::string(current ? "\u25cf " : "") + s.name + "\t" + s.ip + ":" +
                std::to_string(s.port) + "\t" +
                (current && g_srv->users ? std::to_string(g_srv->users) : std::string("?")) + "\t" +
                (current && g_srv->files ? std::to_string(g_srv->files) : std::string("?")) + "\t" +
                (current ? TR("connect\u00e9") : "");
            ui_list_add(wSrvList, (long)row.c_str(), 0);
        }
        ui_w_set_text(wJournal, (long)journal.c_str());
        ui_textarea_goto(wJournal, (long)journal.size());
    } else if (g_tab == TAB_SEARCH) {
        ui_text((long)TR("Recherche sur le serveur"), 16, TOOLBAR_H + 30, jet(TJ_TEXT1), 16, (long)ui.font, g_typeX - 32);
        ui_text((long)TR("Type de fichier :"), g_typeX, TOOLBAR_H + 30, jet(TJ_TEXT2), 13, (long)ui.font, 170);
        long sel = ui_w_get_value(wResults);
        ui_list_clear(wResults);
        for (auto &r : found) {
            std::string row = r.name + "\t" + humanSize(r.size) + "\t" + std::to_string(r.sources) +
                "\t" + std::to_string(r.completeSources) + "\t" + TR(typeOf(r).c_str()) + "\t" + toHex(r.hash);
            ui_list_add(wResults, (long)row.c_str(), 0);
        }
        if (sel >= 0 && sel < (long)found.size()) ui_w_set_value(wResults, sel);
        char n[160];
        snprintf(n, sizeof n, TR("%zu r\u00e9sultats - double-clic ou bouton pour t\u00e9l\u00e9charger"), found.size());
        ui_text((long)n, 16, H - STATUS_H - 14, jet(TJ_TEXT2), 13, (long)ui.font, W - 32);
    } else if (g_tab == TAB_TRANSFERS) {
        ui_text((long)TR("Transferts"), 16, TOOLBAR_H + 30, jet(TJ_TEXT1), 16, (long)ui.font, 400);
        long sel = ui_w_get_value(wTransfers);
        ui_list_clear(wTransfers);
        std::lock_guard<std::mutex> lk(g_mu);
        for (auto &e : g_dls) {
            int pct = e.dl.file.size ? (int)(100 * e.dl.received / e.dl.file.size) : 0;
            std::string srcs = std::to_string(e.stats.sourcesActive) + "/" +
                std::to_string(e.stats.sourcesQueued) + "/" +
                std::to_string(std::max(e.stats.sourcesKnown, e.sources));
            std::string row = e.dl.file.name + "\t" + humanSize(e.dl.file.size) + "\t" + barText(pct) +
                "\t" + (e.speed > 0 ? humanSize((uint64_t)e.speed) + "/s" : std::string("-")) +
                "\t" + srcs + "\t" + TR(e.dl.state.c_str());
            ui_list_add(wTransfers, (long)row.c_str(), 0);
        }
        if (sel >= 0 && sel < (long)g_dls.size()) ui_w_set_value(wTransfers, sel);
        ui_w_set_text(wTrPause, (long)(sel >= 0 && sel < (long)g_dls.size() &&
                      g_dls[sel].paused && !g_dls[sel].running ? TR("Reprendre") : TR("Pause")));
        ui_text((long)TR("Sources : actives / en file / connues. Aper\u00e7u : lit le d\u00e9but du fichier pendant le t\u00e9l\u00e9chargement (blocs demand\u00e9s dans l'ordre)."),
                16, H - STATUS_H - 14, jet(TJ_TEXT2), 13, (long)ui.font, W - 32);
    } else if (g_tab == TAB_PLAYER) {
        ui_text((long)TR("Lecteur / aper\u00e7u"), 16, TOOLBAR_H + 30, jet(TJ_TEXT1), 16, (long)ui.font, 400);
        ui_fill(VIDEO_X, VIDEO_Y, VIDEO_W, VIDEO_H, jet(TJ_SUNKEN));
        std::string line = g_player.title.empty() ? TR("Aucun fichier") : g_player.title;
        ui_text((long)line.c_str(), VIDEO_X, VIDEO_Y + VIDEO_H + 28, jet(TJ_TEXT1), 15, (long)ui.font, VIDEO_W);
        std::string line2 = TR(g_player.state.c_str()) + (g_player.info.empty() ? "" : " - " + g_player.info);
        ui_text((long)line2.c_str(), VIDEO_X, VIDEO_Y + VIDEO_H + 52, jet(TJ_TEXT2), 13, (long)ui.font, VIDEO_W);
        if (!g_player.active())
            ui_text((long)TR("Choisissez un transfert puis Aper\u00e7u, ou collez le chemin d'un fichier m\u00e9dia ci-dessus."),
                    VIDEO_X + 24, VIDEO_Y + VIDEO_H / 2, jet(TJ_TEXT2), 15, (long)ui.font, VIDEO_W - 48);
        if (g_player.video) g_player.drawFrame();
    }
    // barre de statut facon eMule
    ui_fill(0, H - STATUS_H, W, STATUS_H, jet(TJ_SURFACE));
    ui_fill(0, H - STATUS_H, W, 1, jet(TJ_LINE));
    std::string left = std::string(g_srv && g_srv->connected ? "\u25cf " : "\u25cb ") + TR(status.c_str());
    int rightX = std::max(W / 2, W - 520);
    ui_text((long)left.c_str(), 12, H - 9, jet(TJ_TEXT1), 13, (long)ui.font, rightX - 24);
    std::string right = "\u2193 " + humanSize((uint64_t)totalSpeed) + "/s   \u2191 0 o/s   " +
        std::to_string(active) + " " + TR("t\u00e9l\u00e9chargement(s)") +
        (g_srv && g_srv->users ? "   " + std::to_string(g_srv->users) + " " + TR("utilisateurs") : "");
    ui_text((long)right.c_str(), rightX, H - 9, jet(TJ_TEXT2), 13, (long)ui.font, W - rightX - 12);
    ui_w_draw(0);
    ui_update_all();
}

static long toolBtn(const char *label, bool enabled = true) {
    long b = ui_pushbutton(0, 14, 104, BTN_H, (long)TR(label), UB_GHOST);   // (place par layout)
    if (!enabled) ui_w_enable(b, 0);
    return b;
}
static void previewTransfer(long sel) {
    std::string path;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (sel < 0 || sel >= (long)g_dls.size()) return;
        path = g_dls[sel].dl.path;
        if (!g_dls[sel].dl.done) {
            FILE *probe = fopen(partPathFor(path).c_str(), "rb");
            if (probe) { fclose(probe); path = partPathFor(path); }
        }
    }
    showTab(TAB_PLAYER);
    ui_w_set_text(wPlayPath, (long)path.c_str());
    g_player.open(path);
    g_dirty = true;
}
// Place les widgets d'apres la taille de la fenetre (mode poche : plein ecran ; ui_min_size 760 x 520). Rien
// d'interactif sous les boutons de la fenetre, en haut a droite (FRAME_CAP_W).
static void layout(long w, long h) {
    W = (int)w; H = (int)h;
    // barre d'outils : 7 boutons, apres le titre si la place le permet
    int start = W >= 1000 ? 190 : 16, gap = 6, limit = W - FRAME_CAP_W - 8;
    g_toolW = std::max(72, std::min(118, (limit - start - 6 * gap) / 7));
    long tools[7] = {wToolConnect, wToolKad, wToolServers, wToolSearch, wToolTransfers, wToolShared, wToolPlayer};
    for (int i = 0; i < 7; i++) {
        g_toolX[i] = start + i * (g_toolW + gap);
        ui_w_move(tools[i], g_toolX[i], 14, g_toolW, BTN_H);
    }
    const int top = TOOLBAR_H + 44, bottom = H - STATUS_H - 16;
    // Serveurs : liste, boutons, journal
    int srvH = std::max(120, std::min(300, (bottom - top) * 45 / 100));
    ui_w_move(wSrvList, 16, top, W - 32, srvH);
    ui_w_move(wSrvConnect, 16, top + srvH + 12, 180, 36);
    ui_w_move(wSrvDisconnect, 208, top + srvH + 12, 180, 36);
    ui_w_move(wJournal, 16, top + srvH + 62, W - 32, std::max(60, bottom - (top + srvH + 62)));
    // Recherches : champ, type, boutons alignes a droite, resultats
    int dlX = W - 16 - 160, searchX = dlX - 10 - 140;
    g_typeX = searchX - 10 - 170;
    ui_w_move(wSearchBox, 16, top, g_typeX - 26, BTN_H);
    ui_w_move(wSearchType, g_typeX, top, 170, BTN_H);
    ui_w_move(wSearchBtn, searchX, top, 140, BTN_H);
    ui_w_move(wSearchDl, dlX, top, 160, BTN_H);
    ui_w_move(wResults, 16, top + 52, W - 32, std::max(80, H - STATUS_H - top - 92));
    // Transferts : liste, boutons dessous
    int trH = std::max(80, H - STATUS_H - top - BTN_H - 64);
    ui_w_move(wTransfers, 16, top, W - 32, trH);
    ui_w_move(wTrPreview, 16, top + trH + 14, 180, BTN_H);
    ui_w_move(wTrPause, 206, top + trH + 14, 130, BTN_H);
    ui_w_move(wTrCancel, 346, top + trH + 14, 130, BTN_H);
    ui_w_move(wTrOpenFolder, 486, top + trH + 14, 200, BTN_H);
    // Lecteur : chemin, boutons, zone de l'image
    ui_w_move(wPlayPath, 16, TOOLBAR_H + 44, W - 470, BTN_H);
    ui_w_move(wPlayBtn, W - 442, TOOLBAR_H + 44, 130, BTN_H);
    ui_w_move(wPlayPause, W - 300, TOOLBAR_H + 44, 130, BTN_H);
    ui_w_move(wPlayStop, W - 158, TOOLBAR_H + 44, 142, BTN_H);
    VIDEO_X = 24; VIDEO_Y = TOOLBAR_H + 118; VIDEO_W = W - 48;
    VIDEO_H = std::max(80, H - STATUS_H - VIDEO_Y - 66);
}
static long onResize(long w, long h) {
    layout(w, h);
    refreshUi();
    return 0;
}
static int runUi() {
    if (!uikit_open(&ui)) return 1;
    s_jet = (const unsigned *)ui_tokens();
    {
        char lang[96];
        snprintf(lang, sizeof lang, "/apps/korinedk.app/lang-%s.txt", (const char *)ui_lang());
        ui_tr_load((long)lang);
    }
    if (ui_window_ex(-1, -1, W, H, (long)"Korin EDK", WF_RESIZABLE) <= 0) return 1;
    ui_min_size(760, 520);
    // barre d'outils facon eMule/Shareaza (placee par layout)
    wToolConnect = toolBtn("Connexion");
    wToolKad = toolBtn("Kad", false);
    wToolServers = toolBtn("Serveurs");
    wToolSearch = toolBtn("Recherches");
    wToolTransfers = toolBtn("Transferts");
    wToolShared = toolBtn("Partag\u00e9s", false);
    wToolPlayer = toolBtn("Lecteur");
    ui_w_tip(wToolKad, (long)TR("Kad : bient\u00f4t"));
    ui_w_tip(wToolShared, (long)TR("Partage/upload : bient\u00f4t"));
    // --- onglet Serveurs ---
    wSrvList = ui_list(0, 0, 100, 100, UL_HEADER | UL_STRIPES);
    ui_list_column(wSrvList, (long)TR("Nom du serveur"), 380, 0);
    ui_list_column(wSrvList, (long)TR("Adresse"), 240, 0);
    ui_list_column(wSrvList, (long)TR("Utilisateurs"), 160, ULC_RIGHT);
    ui_list_column(wSrvList, (long)TR("Fichiers"), 160, ULC_RIGHT);
    ui_list_column(wSrvList, (long)TR("\u00c9tat"), 140, 0);
    wSrvConnect = ui_pushbutton(0, 0, 180, 36, (long)TR("Connecter"), UB_DEFAULT);
    wSrvDisconnect = ui_pushbutton(0, 0, 180, 36, (long)TR("D\u00e9connecter"), 0);
    wJournal = ui_textarea(0, 0, 100, 100, UTF_READONLY | UTA_VSCROLL);
    g_tabWidgets[TAB_SERVERS] = {wSrvList, wSrvConnect, wSrvDisconnect, wJournal};
    // --- onglet Recherches ---
    wSearchBox = ui_textbox(0, 0, 100, BTN_H, 0);
    ui_textbox_hint(wSearchBox, (long)TR("Rechercher sur eD2k... (ex. sintel, debian)"));
    {
        std::string items;
        for (size_t i = 0; i < fileCategories().size(); i++)
            items += (i ? "|" : "") + std::string(TR(fileCategories()[i].label));
        wSearchType = ui_dropdown(0, 0, 170, BTN_H, (long)items.c_str());
    }
    wSearchBtn = ui_pushbutton(0, 0, 140, BTN_H, (long)TR("Rechercher"), UB_DEFAULT);
    wSearchDl = ui_pushbutton(0, 0, 160, BTN_H, (long)TR("T\u00e9l\u00e9charger"), 0);
    wResults = ui_list(0, 0, 100, 100, UL_HEADER | UL_STRIPES);
    ui_list_column(wResults, (long)TR("Nom"), 430, 0);
    ui_list_column(wResults, (long)TR("Taille"), 110, ULC_RIGHT);
    ui_list_column(wResults, (long)TR("Sources"), 90, ULC_RIGHT);
    ui_list_column(wResults, (long)TR("Compl\u00e8tes"), 90, ULC_RIGHT);
    ui_list_column(wResults, (long)TR("Type"), 110, 0);
    ui_list_column(wResults, (long)TR("Hash eD2k"), 250, 0);
    g_tabWidgets[TAB_SEARCH] = {wSearchBox, wSearchType, wSearchBtn, wSearchDl, wResults};
    // --- onglet Transferts ---
    wTransfers = ui_list(0, 0, 100, 100, UL_HEADER | UL_STRIPES);
    ui_list_column(wTransfers, (long)TR("Nom"), 320, 0);
    ui_list_column(wTransfers, (long)TR("Taille"), 100, ULC_RIGHT);
    ui_list_column(wTransfers, (long)TR("Avancement"), 230, 0);
    ui_list_column(wTransfers, (long)TR("Vitesse"), 100, ULC_RIGHT);
    ui_list_column(wTransfers, (long)TR("Sources a/f/c"), 110, ULC_RIGHT);
    ui_list_column(wTransfers, (long)TR("\u00c9tat"), 220, 0);
    wTrPreview = ui_pushbutton(0, 0, 180, BTN_H, (long)TR("\u25b6 Aper\u00e7u / Lire"), UB_DEFAULT);
    wTrPause = ui_pushbutton(0, 0, 130, BTN_H, (long)TR("Pause"), 0);
    wTrCancel = ui_pushbutton(0, 0, 130, BTN_H, (long)TR("Annuler"), 0);
    wTrOpenFolder = ui_pushbutton(0, 0, 200, BTN_H, (long)TR("Ouvrir le dossier"), 0);
    g_tabWidgets[TAB_TRANSFERS] = {wTransfers, wTrPreview, wTrPause, wTrCancel, wTrOpenFolder};
    // --- onglet Lecteur ---
    wPlayPath = ui_textbox(0, 0, 100, BTN_H, 0);
    ui_textbox_hint(wPlayPath, (long)TR("Chemin d'un fichier audio/vid\u00e9o (partiel accept\u00e9)"));
    wPlayBtn = ui_pushbutton(0, 0, 130, BTN_H, (long)TR("\u25b6 Lire"), UB_DEFAULT);
    wPlayPause = ui_pushbutton(0, 0, 130, BTN_H, (long)TR("Pause"), 0);
    wPlayStop = ui_pushbutton(0, 0, 142, BTN_H, (long)TR("Stop"), 0);
    g_tabWidgets[TAB_PLAYER] = {wPlayPath, wPlayBtn, wPlayPause, wPlayStop};
    layout(ui.w, ui.h);
    ui_on_resize((long)onResize, 0);

    scanPartFiles();
    uiLog(TR("Korin EDK pr\u00eat. Onglet Serveurs : choisissez un serveur puis Connecter, ou lancez une recherche."));
    if (const char *typeEnv = getenv("KORINEDK_TYPE")) {
        for (size_t i = 0; i < fileCategories().size(); i++)
            if (!strcmp(typeEnv, fileCategories()[i].label) ||
                !strcmp(typeEnv, fileCategories()[i].serverValue)) {
                g_searchType = (int)i;
                ui_w_set_value(wSearchType, (long)i);
            }
    }
    const char *tabEnv = getenv("KORINEDK_TAB");
    int startTab = TAB_SERVERS;
    if (tabEnv) {
        if (!strcmp(tabEnv, "search")) startTab = TAB_SEARCH;
        else if (!strcmp(tabEnv, "transfers")) startTab = TAB_TRANSFERS;
        else if (!strcmp(tabEnv, "player")) startTab = TAB_PLAYER;
    }
    showTab(startTab);
    refreshUi();
    if (const char *demoBox = getenv("KORINEDK_DEMO"))
        ui_w_set_text(wSearchBox, (long)demoBox);
    std::thread([]{
        const char *srvEnv = getenv("KORINEDK_SERVER");
        if (srvEnv && *srvEnv) connectTo(atoi(srvEnv));
        else ensureServer();
        const char *demo = getenv("KORINEDK_DEMO");
        if (demo && *demo) doSearch(demo, g_searchType);
        const char *autodl = getenv("KORINEDK_AUTODL");
        if (autodl && *autodl) doDownload(atoi(autodl));
        const char *linkEnv = getenv("KORINEDK_LINK");
        if (linkEnv && *linkEnv) {
            Ed2kLink link;
            if (parseLink(linkEnv, link) && !link.isServer) {
                SearchResult file;
                file.name = link.name; file.size = link.size; file.hash = link.hash;
                runDownload(addDownloadEntry(file));
            }
        }
        const char *resumeEnv = getenv("KORINEDK_RESUME");
        if (resumeEnv && *resumeEnv) runDownload(atoi(resumeEnv));
    }).detach();
    const char *playEnv = getenv("KORINEDK_PLAY");
    if (playEnv && *playEnv) {
        ui_w_set_text(wPlayPath, (long)playEnv);
        g_player.open(playEnv);
        g_dirty = true;
    }
    long long lastRefresh = 0;
    for (;;) {
        long ev = ui_event(g_player.video && !g_player.paused ? 16 : 120);
        if (ev == WEV_CLOSE) break;
        if (ev > 0) {
            long code = 0, taken = 0;
            long w = uikit_w_event(&code, &taken);
            if (code == UN_ACTIVATE) {
                if (w == wToolServers) showTab(TAB_SERVERS);
                else if (w == wToolSearch) { showTab(TAB_SEARCH); ui_w_focus(wSearchBox); }
                else if (w == wToolTransfers) showTab(TAB_TRANSFERS);
                else if (w == wToolPlayer) showTab(TAB_PLAYER);
                else if (w == wToolConnect) {
                    if (g_srv && g_srv->connected) disconnectServer();
                    else std::thread([]{ connectTo(-1); }).detach();
                } else if (w == wSrvConnect) {
                    long sel = ui_w_get_value(wSrvList);
                    std::thread([sel]{ connectTo((int)sel); }).detach();
                } else if (w == wSrvDisconnect) disconnectServer();
                else if (w == wSearchBtn || w == wSearchBox) {
                    const char *raw = (const char *)ui_w_get_text(wSearchBox);
                    std::string q = raw ? raw : "";
                    int category = (int)ui_w_get_value(wSearchType);
                    if (category < 0 || category >= (int)fileCategories().size()) category = 0;
                    g_searchType = category;
                    if (!q.empty()) std::thread(doSearch, q, category).detach();
                } else if (w == wSearchDl || w == wResults) {
                    long sel = ui_w_get_value(wResults);
                    if (sel >= 0) { std::thread(doDownload, (int)sel).detach(); showTab(TAB_TRANSFERS); }
                } else if (w == wTrPreview || w == wTransfers) {
                    previewTransfer(ui_w_get_value(wTransfers));
                } else if (w == wTrPause) {
                    long sel = ui_w_get_value(wTransfers);
                    bool resume = false;
                    {
                        std::lock_guard<std::mutex> lk(g_mu);
                        if (sel >= 0 && sel < (long)g_dls.size() && !g_dls[sel].dl.done) {
                            if (g_dls[sel].running) {
                                g_dls[sel].cancel->store(true);
                                g_dls[sel].paused = true;
                                g_dls[sel].dl.state = "pause...";
                            } else {
                                resume = true;
                            }
                        }
                    }
                    if (resume) std::thread(runDownload, (int)sel).detach();
                    g_dirty = true;
                } else if (w == wTrCancel) {
                    long sel = ui_w_get_value(wTransfers);
                    std::string path;
                    bool wasRunning = false;
                    {
                        std::lock_guard<std::mutex> lk(g_mu);
                        if (sel >= 0 && sel < (long)g_dls.size() && !g_dls[sel].dl.done) {
                            g_dls[sel].cancelled = true;
                            g_dls[sel].cancel->store(true);
                            g_dls[sel].dl.state = "annulation...";
                            path = g_dls[sel].dl.path;
                            wasRunning = g_dls[sel].running;
                        }
                    }
                    if (!wasRunning && !path.empty()) {
                        remove(partPathFor(path).c_str());
                        remove(metPathFor(path).c_str());
                        std::lock_guard<std::mutex> lk(g_mu);
                        if (sel >= 0 && sel < (long)g_dls.size())
                            g_dls[sel].dl.state = "annul\u00e9 (partiel supprim\u00e9)";
                    }
                    g_dirty = true;
                } else if (w == wTrOpenFolder) {
                    ui_assoc_open((long)downloadsDir().c_str());
                } else if (w == wPlayBtn || w == wPlayPath) {
                    const char *raw = (const char *)ui_w_get_text(wPlayPath);
                    if (raw && *raw) { g_player.open(raw); g_dirty = true; }
                } else if (w == wPlayPause) g_player.togglePause();
                else if (w == wPlayStop) { g_player.stop(); g_player.state = "arr\u00eat\u00e9"; g_dirty = true; }
            }
        } else {
            ui_w_idle();
        }
        g_player.pump();
        long long now = nowMs();
        bool periodic = now - lastRefresh > 700 &&
            (g_tab == TAB_TRANSFERS || g_player.active() || g_connecting.load());
        if (g_dirty.exchange(false) || periodic) {
            refreshUi();
            lastRefresh = now;
        }
    }
    g_player.stop();
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--selftest") return selfTest() ? 0 : 1;
    if (argc > 2 && std::string(argv[1]) == "--search") return cliSearch(argv[2], false);
    if (argc > 3 && std::string(argv[1]) == "--search-type") {
        for (size_t i = 0; i < fileCategories().size(); i++)
            if (!strcmp(argv[2], fileCategories()[i].label) ||
                !strcmp(argv[2], fileCategories()[i].serverValue))
                return cliSearch(argv[3], false, (int)i);
        printf("type inconnu : %s (Tous, Audio, Video, Images, Documents, Archives, Programmes, Images disque, Autres)\n", argv[2]);
        return 1;
    }
    if (argc > 2 && std::string(argv[1]) == "--download-test") return cliSearch(argv[2], true);
    if (argc > 3 && std::string(argv[1]) == "--download-type-test") {
        for (size_t i = 0; i < fileCategories().size(); i++)
            if (!strcmp(argv[2], fileCategories()[i].label) ||
                !strcmp(argv[2], fileCategories()[i].serverValue))
                return cliSearch(argv[3], true, (int)i);
        return 1;
    }
    if (argc > 2 && std::string(argv[1]) == "--download-link") return cliDownloadLink(argv[2]);
    if (argc > 2 && std::string(argv[1]) == "--part-info") return cliPartInfo(argv[2]);
    if (argc > 1 && std::string(argv[1]) == "--help") {
        printf("Korin EDK\n  (sans argument)      fenetre Korin (onglets Serveurs/Recherches/Transferts/Lecteur)\n"
               "  --selftest           vecteurs MD4 et parseur de liens\n"
               "  --search \"mots\"     connexion serveur + recherche\n"
               "  --search-type Audio \"mots\"  recherche filtree par type\n"
               "  --download-link \"ed2k://|file|...\"  telecharge/reprend en multi-sources\n"
               "  --part-info fichier.part.met  etat de reprise\n"
               "  --download-test \"mots\"  idem + telecharge le plus petit fichier\n"
               "  KORINEDK_TAB=servers|search|transfers|player  onglet de depart\n"
               "  KORINEDK_PLAY=chemin  ouvre le lecteur sur ce fichier\n");
        return 0;
    }
    return runUi();
}
