// Moteur eD2k natif pour Korin OS - implementation originale.
// Protocole : constantes/opcodes d'interoperabilite eDonkey/eMule (reference :
// documentation publique du protocole et comportement des clients aMule/eMule).
#pragma once
#include "md4.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <zlib.h>

namespace edk {

constexpr uint64_t PART_SIZE = 9728000;      // 9,28 Mo
constexpr uint32_t BLOCK_SIZE = 184320;      // bloc demande a un pair
constexpr uint16_t CLIENT_PORT = 4662;

// --- petit tampon binaire little-endian ---
struct Buf {
    std::vector<uint8_t> d;
    size_t pos = 0;
    void u8(uint8_t v) { d.push_back(v); }
    void u16(uint16_t v) { d.push_back(v & 255); d.push_back((v >> 8) & 255); }
    void u32(uint32_t v) { for (int i = 0; i < 4; i++) d.push_back((v >> (8*i)) & 255); }
    void u64(uint64_t v) { for (int i = 0; i < 8; i++) d.push_back((uint8_t)(v >> (8*i))); }
    void bytes(const void *p, size_t n) { const uint8_t *b=(const uint8_t*)p; d.insert(d.end(), b, b+n); }
    void hash(const Hash &h) { bytes(h.data(), 16); }
    void str16(const std::string &s) { u16((uint16_t)std::min<size_t>(s.size(), 65535)); bytes(s.data(), std::min<size_t>(s.size(), 65535)); }
    bool ok(size_t n) const { return pos + n <= d.size(); }
    uint8_t ru8() { return ok(1) ? d[pos++] : 0; }
    uint16_t ru16() { uint16_t v = ok(2) ? (d[pos] | (d[pos+1] << 8)) : 0; pos += 2; return v; }
    uint32_t ru32() { uint32_t v = 0; for (int i = 0; i < 4; i++) if (ok(1)) v |= (uint32_t)d[pos++] << (8*i); return v; }
    uint64_t ru64() { uint64_t v = 0; for (int i = 0; i < 8; i++) if (ok(1)) v |= (uint64_t)d[pos++] << (8*i); return v; }
    Hash rhash() { Hash h{}; for (int i = 0; i < 16; i++) h[i] = ru8(); return h; }
    std::string rstr16() { uint16_t n = ru16(); std::string s; if (ok(n)) { s.assign((const char*)&d[pos], n); pos += n; } else pos = d.size(); return s; }
    std::string rstr32() { uint32_t n = ru32(); std::string s; if (ok(n)) { s.assign((const char*)&d[pos], n); pos += n; } else pos = d.size(); return s; }
};

// --- tags eD2k (ancien et nouveau style) ---
struct Tag {
    uint8_t id = 0;          // 0 si nom texte
    std::string name;
    uint8_t type = 0;        // 2 chaine, 3 u32, 4 float, 7 blob, 8 u16, 9 u8, 11 u64
    std::string sval;
    uint64_t ival = 0;
};
inline void writeTagStr(Buf &b, uint8_t id, const std::string &v) {
    b.u8(0x82); b.u8(id); b.str16(v);   // nouveau style : type|0x80, id direct
}
inline void writeTagU32(Buf &b, uint8_t id, uint32_t v) {
    b.u8(0x83); b.u8(id); b.u32(v);
}
inline bool readTag(Buf &b, Tag &t) {
    if (!b.ok(1)) return false;
    uint8_t type = b.ru8();
    bool newStyle = (type & 0x80) != 0;
    t.type = type & 0x7f;
    if (newStyle) {
        t.id = b.ru8();
    } else {
        uint16_t nl = b.ru16();
        if (nl == 1) t.id = b.ru8();
        else if (b.ok(nl)) { t.name.assign((const char*)&b.d[b.pos], nl); b.pos += nl; }
        else return false;
    }
    switch (t.type) {
        case 2: t.sval = b.rstr16(); break;
        case 3: t.ival = b.ru32(); break;
        case 4: { uint32_t f = b.ru32(); float fv; memcpy(&fv, &f, 4); t.ival = (uint64_t)fv; t.sval = std::to_string(fv); break; }
        case 7: { uint32_t n = b.ru32(); if (b.ok(n)) { t.sval.assign((const char*)&b.d[b.pos], n); b.pos += n; } break; }
        case 8: t.ival = b.ru16(); break;
        case 9: t.ival = b.ru8(); break;
        case 11: t.ival = b.ru64(); break;
        default: return false;
    }
    return true;
}
inline std::vector<Tag> readTags(Buf &b) {
    std::vector<Tag> out;
    uint32_t n = b.ru32();
    if (n > 200) n = 200;
    for (uint32_t i = 0; i < n; i++) { Tag t; if (!readTag(b, t)) break; out.push_back(t); }
    return out;
}

// --- socket TCP simple (BSD sur NetKit) ---
struct Conn {
    int fd = -1;
    std::string peer;
    bool connectTo(const std::string &ip, uint16_t port, int timeoutMs = 15000) {
        fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return false;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        if (inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1) { close(); return false; }
        // connect bloque toujours sous Korin ; le delai systeme fait foi.
        (void)timeoutMs;
        if (::connect(fd, (sockaddr*)&a, sizeof a) != 0) { close(); return false; }
        peer = ip + ":" + std::to_string(port);
        return true;
    }
    void close() { if (fd >= 0) { ::close(fd); fd = -1; } }
    bool sendAll(const uint8_t *p, size_t n) {
        while (n) {
            ssize_t w = ::send(fd, p, n, 0);
            if (w <= 0) return false;
            p += w; n -= (size_t)w;
        }
        return true;
    }
    // lit exactement n octets avant l'echeance (ms depuis maintenant), -1 si timeout/ferme
    bool recvAll(uint8_t *p, size_t n, int timeoutMs) {
        auto deadline = time(nullptr) + timeoutMs / 1000 + 1;
        while (n) {
            pollfd pfd{fd, POLLIN, 0};
            int remain = (int)(deadline - time(nullptr)) * 1000;
            if (remain < 0) remain = 0;
            int r = ::poll(&pfd, 1, remain > 1000 ? 1000 : remain);
            if (r < 0) return false;
            if (r == 0) { if (time(nullptr) >= deadline) return false; continue; }
            ssize_t got = ::recv(fd, p, n, 0);
            if (got <= 0) return false;
            p += got; n -= (size_t)got;
        }
        return true;
    }
};

struct Packet { uint8_t proto = 0; uint8_t opcode = 0; Buf body; };

inline bool sendPacket(Conn &c, uint8_t proto, uint8_t opcode, const Buf &body) {
    Buf h;
    h.u8(proto);
    h.u32((uint32_t)body.d.size() + 1);
    h.u8(opcode);
    return c.sendAll(h.d.data(), h.d.size()) &&
           (body.d.empty() || c.sendAll(body.d.data(), body.d.size()));
}
inline bool recvPacket(Conn &c, Packet &p, int timeoutMs) {
    uint8_t head[5];
    if (!c.recvAll(head, 5, timeoutMs)) return false;
    p.proto = head[0];
    uint32_t size = head[1] | (head[2] << 8) | ((uint32_t)head[3] << 16) | ((uint32_t)head[4] << 24);
    if (size == 0 || size > 64u*1024*1024) return false;
    std::vector<uint8_t> raw(size);
    if (!c.recvAll(raw.data(), size, timeoutMs)) return false;
    p.opcode = raw[0];
    p.body.d.assign(raw.begin() + 1, raw.end());
    p.body.pos = 0;
    if (p.proto == 0xD4) {  // paquet compresse zlib (opcode deja en clair)
        std::vector<uint8_t> out;
        z_stream zs{};
        if (inflateInit(&zs) != Z_OK) return false;
        zs.next_in = p.body.d.data();
        zs.avail_in = (uInt)p.body.d.size();
        uint8_t chunk[65536];
        int zr;
        do {
            zs.next_out = chunk; zs.avail_out = sizeof chunk;
            zr = inflate(&zs, 0);
            if (zr != Z_OK && zr != Z_STREAM_END) { inflateEnd(&zs); return false; }
            out.insert(out.end(), chunk, chunk + (sizeof chunk - zs.avail_out));
        } while (zr != Z_STREAM_END);
        inflateEnd(&zs);
        p.body.d = out; p.body.pos = 0; p.proto = 0xE3;
    }
    return true;
}

// --- types publics ---
struct ServerInfo { std::string name, ip; uint16_t port = 0; };
struct SearchResult {
    Hash hash{};
    std::string name;
    uint64_t size = 0;
    uint32_t sources = 0, completeSources = 0;
    std::string type;
};
struct Source { uint32_t id = 0; uint16_t port = 0; std::string ip; bool highId = false; };

// Categories du selecteur de type (onglet Recherches), comme aMule/eMule.
// serverValue = valeur du tag FT_FILETYPE dans la requete de recherche
// (filtre cote serveur) ; le filtrage client par extension complete, car
// certains serveurs ignorent le filtre ou classent mal.
struct FileCategory { const char *label; const char *serverValue; };
inline const std::vector<FileCategory> &fileCategories() {
    static const std::vector<FileCategory> cats = {
        {"Tous", ""},
        {"Audio", "Audio"},
        {"Vid\u00e9o", "Video"},
        {"Images", "Image"},
        {"Documents", "Doc"},
        {"Archives", "Arc"},
        {"Programmes", "Pro"},
        {"Images disque", "CD-Image"},
        {"Autres", ""},   // pas de valeur serveur : filtrage client seul
    };
    return cats;
}
inline std::string fileExtension(const std::string &name) {
    size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return "";
    std::string e = name.substr(dot + 1);
    if (e.size() > 8) return "";
    for (auto &c : e) c = (char)tolower((uint8_t)c);
    return e;
}
// Index dans fileCategories() selon l'extension, sinon selon le type serveur.
inline int categoryOf(const std::string &name, const std::string &serverType = "") {
    static const std::vector<std::pair<int, std::vector<std::string>>> byExt = {
        {1, {"mp3","ogg","flac","wav","m4a","aac","opus","wma","ape","mpc","mid","midi","aif","aiff"}},
        {2, {"avi","mkv","mp4","webm","mpg","mpeg","mov","wmv","flv","m4v","ts","vob","ogv","divx","3gp"}},
        {3, {"jpg","jpeg","png","gif","bmp","webp","svg","tif","tiff","ico","ppm","pgm"}},
        {4, {"pdf","epub","txt","doc","docx","odt","rtf","djvu","chm","mobi","azw3","tex","md","xls","xlsx","ppt","pptx","odp","ods"}},
        {5, {"zip","rar","7z","gz","tar","bz2","xz","cab","z","tgz","ace","arj","lz4","zst"}},
        {6, {"exe","msi","deb","rpm","apk","appimage","com","bat","sh","run","pkg"}},
        {7, {"iso","img","nrg","cue","mdf","toast","dmg","bin","vmdk","vdi","qcow2"}},
    };
    std::string e = fileExtension(name);
    for (auto &kv : byExt)
        for (auto &x : kv.second) if (e == x) return kv.first;
    // repli : type annonce par le serveur (tag FT_FILETYPE)
    for (size_t i = 1; i < fileCategories().size(); i++)
        if (!serverType.empty() && serverType == fileCategories()[i].serverValue) return (int)i;
    return 8;   // Autres
}


inline std::string ipFromId(uint32_t id) {
    char buf[32];
    snprintf(buf, sizeof buf, "%u.%u.%u.%u", id & 255, (id >> 8) & 255, (id >> 16) & 255, (id >> 24) & 255);
    return buf;
}
inline std::string humanSize(uint64_t n) {
    char buf[64];
    if (n < 1024) snprintf(buf, sizeof buf, "%llu o", (unsigned long long)n);
    else if (n < 1024*1024) snprintf(buf, sizeof buf, "%.1f Ko", n / 1024.0);
    else if (n < 1024ull*1024*1024) snprintf(buf, sizeof buf, "%.1f Mo", n / 1048576.0);
    else snprintf(buf, sizeof buf, "%.2f Go", n / 1073741824.0);
    return buf;
}

// lien ed2k://|file|nom|taille|hash|/ ou ed2k://|server|ip|port|/
struct Ed2kLink { bool isServer = false; std::string name, ip; uint64_t size = 0; uint16_t port = 0; Hash hash{}; };
inline std::string urlDecode(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto v = [](char c){ return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1; };
            int hi = v(s[i+1]), lo = v(s[i+2]);
            if (hi >= 0 && lo >= 0) { o += (char)(hi*16+lo); i += 2; continue; }
        }
        o += s[i] == '+' ? ' ' : s[i];
    }
    return o;
}
inline bool parseLink(const std::string &text, Ed2kLink &out) {
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= text.size()) {
        size_t bar = text.find('|', i);
        parts.push_back(text.substr(i, bar == std::string::npos ? bar : bar - i));
        if (bar == std::string::npos) break;
        i = bar + 1;
    }
    // ed2k:// , file/server, ...
    if (parts.size() < 5 || parts[0].rfind("ed2k:", 0) != 0) return false;
    if (parts[1] == "file") {
        out.isServer = false;
        out.name = urlDecode(parts[2]);
        out.size = strtoull(parts[3].c_str(), nullptr, 10);
        return fromHex(parts[4], out.hash);
    }
    if (parts[1] == "server") {
        out.isServer = true;
        out.ip = parts[2];
        out.port = (uint16_t)atoi(parts[3].c_str());
        return out.port != 0;
    }
    return false;
}
inline std::string makeFileLink(const SearchResult &r) {
    return "ed2k://|file|" + r.name + "|" + std::to_string(r.size) + "|" + toHex(r.hash) + "|/";
}

// --- client serveur ---
class Server {
public:
    using LogFn = std::function<void(const std::string &)>;
    LogFn log = [](const std::string &){};
    Conn conn;
    ServerInfo info;
    uint32_t myId = 0;
    uint32_t users = 0, files = 0;   // annonces par le serveur (OP_SERVERSTATUS)
    bool connected = false;
    Hash userHash{};
    std::string nick = "KorinEDK";

    bool login(const ServerInfo &srv) {
        info = srv;
        // hash utilisateur pseudo-aleatoire, octets 5 et 14 marques comme eMule
        srand((unsigned)(time(nullptr) ^ getpid()));
        for (auto &b : userHash) b = (uint8_t)rand();
        userHash[5] = 14; userHash[14] = 111;
        if (!conn.connectTo(srv.ip, srv.port)) { log("connexion impossible a " + srv.ip); return false; }
        Buf b;
        b.hash(userHash); b.u32(0); b.u16(CLIENT_PORT);
        b.u32(4);
        writeTagStr(b, 0x01, nick);          // CT_NAME
        writeTagU32(b, 0x11, 60);            // CT_VERSION
        writeTagU32(b, 0x20, 0x18);          // CT_SERVER_FLAGS : nouveaux tags + unicode
        writeTagU32(b, 0xFB, (50u << 10) | (1u << 7));  // CT_EMULE_VERSION 0.50a
        if (!sendPacket(conn, 0xE3, 0x01, b)) return false;   // OP_LOGINREQUEST
        auto deadline = time(nullptr) + 30;
        while (time(nullptr) < deadline) {
            Packet p;
            if (!recvPacket(conn, p, 10000)) break;
            handleServerPacket(p);
            if (myId != 0) { connected = true; break; }
        }
        if (!connected) { log("pas d'ID recu du serveur"); conn.close(); return false; }
        // ne rien publier pour l'instant
        Buf offer; offer.u32(0);
        sendPacket(conn, 0xE3, 0x15, offer);  // OP_OFFERFILES (vide)
        log(std::string("connecte, ID ") + std::to_string(myId) +
            (myId < 16777216 ? " (Low ID)" : " (High ID, " + ipFromId(myId) + ")"));
        return true;
    }
    void handleServerPacket(Packet &p) {
        switch (p.opcode) {
            case 0x38: { std::string m = p.body.rstr16(); if (m.size() > 240) m = m.substr(0, 240) + "..."; log("serveur : " + m); break; }
            case 0x34: { uint32_t u = p.body.ru32(), f = p.body.ru32(); users = u; files = f;
                         log("serveur : " + std::to_string(u) + " utilisateurs, " + std::to_string(f) + " fichiers"); break; }
            case 0x40: myId = p.body.ru32(); break;   // OP_IDCHANGE
            case 0x41: { p.body.rhash(); uint32_t ip = p.body.ru32(); uint16_t port = p.body.ru16();
                         auto tags = readTags(p.body);
                         for (auto &t : tags) if (t.id == 0x01) info.name = t.sval;
                         log("serveur identifie : " + info.name + " (" + ipFromId(ip) + ":" + std::to_string(port) + ")");
                         break; }
            default: break;
        }
    }
    // expression de recherche : AND entre mots
    static void writeSearchExpr(Buf &b, const std::vector<std::string> &terms, size_t lo, size_t hi) {
        if (hi - lo == 1) { b.u8(0x01); b.str16(terms[lo]); return; }
        b.u8(0x00); b.u8(0x00);   // operateur AND
        size_t mid = lo + (hi - lo) / 2;
        writeSearchExpr(b, terms, lo, mid);
        writeSearchExpr(b, terms, mid, hi);
    }
    std::vector<SearchResult> search(const std::string &query, int timeoutSec = 20,
                                     const std::string &typeValue = "") {
        std::vector<SearchResult> results;
        std::vector<std::string> terms;
        std::string cur;
        for (char c : query + " ") {
            if (c == ' ' || c == '\t') { if (cur.size() >= 2) terms.push_back(cur); cur.clear(); }
            else cur += (char)tolower((uint8_t)c);
        }
        if (terms.empty()) return results;
        Buf b;
        if (typeValue.empty()) {
            writeSearchExpr(b, terms, 0, terms.size());
        } else {
            // AND(mots-cles, type de fichier) : noeud meta FT_FILETYPE (0x03)
            b.u8(0x00); b.u8(0x00);
            writeSearchExpr(b, terms, 0, terms.size());
            b.u8(0x02); b.str16(typeValue); b.u16(1); b.u8(0x03);
        }
        if (!sendPacket(conn, 0xE3, 0x16, b)) return results;  // OP_SEARCHREQUEST
        auto deadline = time(nullptr) + timeoutSec;
        bool got = false;
        while (time(nullptr) < deadline) {
            Packet p;
            if (!recvPacket(conn, p, 5000)) { if (got) break; continue; }
            if (p.opcode == 0x33) {   // OP_SEARCHRESULT
                got = true;
                uint32_t count = p.body.ru32();
                for (uint32_t i = 0; i < count && p.body.ok(22); i++) {
                    SearchResult r;
                    r.hash = p.body.rhash();
                    p.body.ru32(); p.body.ru16();   // id/port du publieur, sans interet ici
                    auto tags = readTags(p.body);
                    uint32_t sizeHi = 0;
                    for (auto &t : tags) {
                        if (t.id == 0x01) r.name = t.sval;
                        else if (t.id == 0x02) r.size = t.ival;
                        else if (t.id == 0x3a) sizeHi = (uint32_t)t.ival;
                        else if (t.id == 0x03) r.type = t.sval;
                        else if (t.id == 0x15) r.sources = (uint32_t)t.ival;
                        else if (t.id == 0x30) r.completeSources = (uint32_t)t.ival;
                    }
                    if (sizeHi) r.size |= (uint64_t)sizeHi << 32;
                    if (!r.name.empty()) results.push_back(r);
                }
                break;
            }
            handleServerPacket(p);
        }
        std::sort(results.begin(), results.end(),
                  [](const SearchResult &a, const SearchResult &c){ return a.sources > c.sources; });
        return results;
    }
    std::vector<Source> getSources(const Hash &hash, uint64_t size, int timeoutSec = 15) {
        std::vector<Source> out;
        Buf b;
        b.hash(hash);
        b.u32(size < 0x100000000ull ? (uint32_t)size : 0);
        if (size >= 0x100000000ull) b.u64(size);
        if (!sendPacket(conn, 0xE3, 0x19, b)) return out;  // OP_GETSOURCES
        auto deadline = time(nullptr) + timeoutSec;
        while (time(nullptr) < deadline) {
            Packet p;
            if (!recvPacket(conn, p, 5000)) continue;
            if (p.opcode == 0x42 || p.opcode == 0x44) {  // OP_FOUNDSOURCES(_OBFU)
                p.body.rhash();
                uint8_t count = p.body.ru8();
                for (int i = 0; i < count; i++) {
                    Source s;
                    s.id = p.body.ru32(); s.port = p.body.ru16();
                    if (p.opcode == 0x44) p.body.ru8();  // octet d'obfuscation
                    s.highId = s.id >= 16777216;
                    if (s.highId) s.ip = ipFromId(s.id);
                    out.push_back(s);
                }
                break;
            }
            handleServerPacket(p);
        }
        return out;
    }
};

// hash eD2k d'un fichier : MD4 des MD4 de chaque partie de 9,28 Mo
inline bool hashFile(const std::string &path, Hash &out, std::vector<Hash> *partHashes = nullptr) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<Hash> parts;
    std::vector<uint8_t> buf(1024*1024);
    for (;;) {
        Md4 m;
        uint64_t got = 0;
        while (got < PART_SIZE) {
            size_t want = (size_t)std::min<uint64_t>(buf.size(), PART_SIZE - got);
            size_t r = fread(buf.data(), 1, want, f);
            if (!r) break;
            m.update(buf.data(), r);
            got += r;
        }
        if (!got && !parts.empty()) break;
        parts.push_back(m.finish());
        if (got < PART_SIZE) break;
    }
    fclose(f);
    if (partHashes) *partHashes = parts;
    if (parts.size() == 1) { out = parts[0]; return true; }
    Md4 m;
    for (auto &h : parts) m.update(h.data(), 16);
    out = m.finish();
    return true;
}

struct Download {
    SearchResult file;
    std::string path;
    uint64_t received = 0;
    std::string state = "en attente";
    bool done = false, failed = false;
    std::atomic<bool> *cancel = nullptr;  // pose par l UI (pause/annuler)
};

// Ancien telechargement depuis UNE source High ID (remplace par multi.h). Rend true si fichier complet et hash OK.
// progress(download) est appele a chaque bloc recu.
inline bool downloadFromSource(Server &srv, const Source &src, Download &dl,
                               const std::function<void(const Download &)> &progress,
                               int timeoutSec = 180) {
    auto log = srv.log;
    if (!src.highId) { dl.state = "source Low ID ignor\u00e9e"; return false; }
    Conn c;
    log("connexion a la source " + src.ip + ":" + std::to_string(src.port));
    if (!c.connectTo(src.ip, src.port)) { dl.state = "source injoignable"; log(dl.state); return false; }
    // OP_HELLO : 0x10, hash, id, port, tags
    {
        Buf b; b.u8(0x10); b.hash(srv.userHash); b.u32(srv.myId); b.u16(CLIENT_PORT);
        b.u32(5);
        writeTagStr(b, 0x01, srv.nick);
        writeTagU32(b, 0x11, 60);
        writeTagU32(b, 0xFB, (50u << 10) | (1u << 7));   // version eMule annoncee
        writeTagU32(b, 0xFA, 0);                          // options diverses
        writeTagU32(b, 0xF9, (4672u << 16) | 4665u);      // ports UDP
        {   // serveur courant, comme le fait eMule en fin de HELLO
            unsigned a=0,b2=0,c2=0,d2=0;
            sscanf(srv.info.ip.c_str(), "%u.%u.%u.%u", &a,&b2,&c2,&d2);
            b.u8((uint8_t)a); b.u8((uint8_t)b2); b.u8((uint8_t)c2); b.u8((uint8_t)d2);
            b.u16(srv.info.port);
        }
        if (!sendPacket(c, 0xE3, 0x01, b)) return false;
    }
    FILE *out = fopen(dl.path.c_str(), "wb");
    if (!out) { dl.state = "impossible d'\u00e9crire " + dl.path; return false; }
    uint64_t size = dl.file.size;
    uint64_t nextOffset = 0;          // prochain octet a demander
    uint64_t requestedEnd = 0;        // fin de la demande en cours
    bool accepted = false, asked = false;
    std::vector<Hash> hashset;
    auto deadline = time(nullptr) + timeoutSec;
    auto requestBlocks = [&]() {
        Buf b; b.hash(dl.file.hash);
        uint64_t starts[3], ends[3];
        for (int i = 0; i < 3; i++) {
            starts[i] = nextOffset + (uint64_t)i * BLOCK_SIZE;
            ends[i] = std::min(starts[i] + BLOCK_SIZE, size);
            if (starts[i] >= size) { starts[i] = ends[i] = 0; }
        }
        requestedEnd = ends[2] ? ends[2] : (ends[1] ? ends[1] : ends[0]);
        if (size < 0x100000000ull) {
            for (int i = 0; i < 3; i++) b.u32((uint32_t)starts[i]);
            for (int i = 0; i < 3; i++) b.u32((uint32_t)ends[i]);
            sendPacket(c, 0xE3, 0x47, b);      // OP_REQUESTPARTS
        } else {
            for (int i = 0; i < 3; i++) b.u64(starts[i]);
            for (int i = 0; i < 3; i++) b.u64(ends[i]);
            sendPacket(c, 0xC5, 0xA3, b);      // OP_REQUESTPARTS_I64
        }
    };
    bool ok = false;
    while (time(nullptr) < deadline) {
        if (dl.cancel && dl.cancel->load()) { dl.state = "annul\u00e9"; break; }
        Packet p;
        if (!recvPacket(c, p, 20000)) {
            if (dl.received >= size && size > 0) { ok = true; }
            break;
        }
        if (p.proto == 0xC5 && p.opcode == 0x01) {
            // OP_EMULEINFO : repondre minimalement
            Buf b; b.u8(0x01); b.u8(0x01); b.u32(0);
            sendPacket(c, 0xC5, 0x02, b);
            continue;
        }
        switch (p.opcode) {
            case 0x4C: {  // OP_HELLOANSWER
                log("pair salue, demande du fichier");
                Buf b; b.hash(dl.file.hash);
                sendPacket(c, 0xE3, 0x4F, b);          // OP_SETREQFILEID
                sendPacket(c, 0xE3, 0x58, b);          // OP_REQUESTFILENAME
                if (size > PART_SIZE) sendPacket(c, 0xE3, 0x51, b);  // OP_HASHSETREQUEST
                break; }
            case 0x50:    // OP_FILESTATUS
            case 0x59:    // OP_REQFILENAMEANSWER
                if (!asked) {
                    asked = true;
                    Buf b; b.hash(dl.file.hash);
                    sendPacket(c, 0xE3, 0x54, b);      // OP_STARTUPLOADREQ
                    dl.state = "en file d'attente";
                    progress(dl);
                }
                break;
            case 0x52: {  // OP_HASHSETANSWER : hash fichier, compteur, parties
                p.body.rhash();
                uint16_t n = p.body.ru16();
                std::vector<Hash> hs;
                for (int i = 0; i < n; i++) hs.push_back(p.body.rhash());
                hashset = hs;
                log("hashset recu : " + std::to_string(n) + " entrees");
                break; }
            case 0x55:    // OP_ACCEPTUPLOADREQ
                accepted = true;
                dl.state = "t\u00e9l\u00e9chargement";
                log("slot d'upload accepte");
                requestBlocks();
                break;
            case 0x5C:    // OP_QUEUERANK (ancien)
            case 0x60: {  // OP_QUEUERANKING (eMule, proto 0xC5)
                uint32_t rank = p.body.ru32();
                dl.state = "file d'attente, rang " + std::to_string(rank);
                log(dl.state);
                progress(dl);
                break; }
            case 0x46:    // OP_SENDINGPART
            case 0xA2: {  // OP_SENDINGPART_I64
                p.body.rhash();
                uint64_t start, end;
                if (p.opcode == 0x46) { start = p.body.ru32(); end = p.body.ru32(); }
                else { start = p.body.ru64(); end = p.body.ru64(); }
                size_t dataLen = p.body.d.size() - p.body.pos;
                if (end > start && dataLen >= end - start) {
                    fseek(out, (long)start, SEEK_SET);
                    fwrite(&p.body.d[p.body.pos], 1, (size_t)(end - start), out);
                    fflush(out);
                    if (end > dl.received) dl.received = end;
                    progress(dl);
                }
                if (dl.received >= size) { ok = true; deadline = 0; }
                else if (dl.received >= requestedEnd && accepted) {
                    nextOffset = dl.received;
                    requestBlocks();
                }
                break; }
            case 0x40: {  // OP_COMPRESSEDPART (proto 0xC5) / aussi IDCHANGE cote serveur
                if (p.proto != 0xC5) break;
                p.body.rhash();
                uint64_t start = p.body.ru32();
                uint32_t compSize = p.body.ru32();
                size_t avail = p.body.d.size() - p.body.pos;
                if (compSize > avail) compSize = (uint32_t)avail;
                std::vector<uint8_t> raw(BLOCK_SIZE + 1024);
                z_stream zs{};
                if (inflateInit(&zs) == Z_OK) {
                    zs.next_in = &p.body.d[p.body.pos]; zs.avail_in = compSize;
                    zs.next_out = raw.data(); zs.avail_out = (uInt)raw.size();
                    int zr = inflate(&zs, Z_FINISH);
                    if (zr == Z_OK || zr == Z_STREAM_END) {
                        size_t got = raw.size() - zs.avail_out;
                        fseek(out, (long)start, SEEK_SET);
                        fwrite(raw.data(), 1, got, out); fflush(out);
                        if (start + got > dl.received) dl.received = start + got;
                        progress(dl);
                    }
                    inflateEnd(&zs);
                }
                if (dl.received >= size) { ok = true; deadline = 0; }
                else if (dl.received >= requestedEnd && accepted) { nextOffset = dl.received; requestBlocks(); }
                break; }
            case 0x48:    // OP_FILEREQANSNOFIL
                dl.state = "le pair n'a pas le fichier";
                log(dl.state); deadline = 0;
                break;
            case 0x57:    // OP_OUTOFPARTREQS : attendre puis redemander
                log("pair sans bloc a donner pour l'instant");
                sleep(5);
                if (accepted && dl.received < size) { nextOffset = dl.received; requestBlocks(); }
                break;
            default:
                break;
        }
        if (deadline == 0) break;
    }
    fclose(out);
    c.close();
    if (ok || (size > 0 && dl.received >= size)) {
        Hash h; std::vector<Hash> parts;
        if (hashFile(dl.path, h, &parts) && h == dl.file.hash) {
            dl.done = true;
            dl.state = "termin\u00e9, hash v\u00e9rifi\u00e9";
            log("telechargement termine et hash MD4 verifie : " + toHex(h));
            progress(dl);
            return true;
        }
        dl.state = "termin\u00e9 mais hash diff\u00e9rent !";
        dl.failed = true;
        log(dl.state + " (attendu " + toHex(dl.file.hash) + ", obtenu " + toHex(h) + ")");
        progress(dl);
        return false;
    }
    if (dl.state == "t\u00e9l\u00e9chargement" || dl.state == "en file d'attente")
        dl.state = "incomplet (" + humanSize(dl.received) + " / " + humanSize(size) + ")";
    progress(dl);
    return false;
}

inline const std::vector<ServerInfo> &knownServers() {
    static const std::vector<ServerInfo> servers = {
        {"eMule Sunrise", "176.123.5.89", 4725},
        {"emule-qt.org eNode", "176.125.242.230", 5555},
        {"ed2k-rust", "85.17.116.222", 6082},
        {"eDonkey Server 1", "91.148.135.254", 9197},
        {"eMule Cosmic", "212.95.35.240", 4232},
    };
    return servers;
}

} // namespace edk
