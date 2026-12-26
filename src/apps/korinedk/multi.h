// Korin EDK - telechargement multi-sources + reprise + verification par partie.
// S'ajoute au moteur de ed2k.h (qui reste la couche serveur/recherche).
//
// Principe : le fichier est decoupe en blocs de 180 Ko (BLOCK_SIZE). Chaque
// pair connecte recoit jusqu'a 3 blocs distincts a la fois (OP_REQUESTPARTS),
// choisis dans l'ordre croissant pour que le debut du fichier arrive en
// premier (apercu lecteur). Un bloc n'est marque present que lorsque sa
// couverture complete est recue. Des qu'une partie de 9 728 000 octets est
// complete, son MD4 est compare au hashset ; une partie fausse est effacee
// et retelechargee, pas tout le fichier.
//
// Reprise : les donnees vivent dans <nom>.part, l'etat dans <nom>.part.met
// (texte : nom, taille, hash, hashset, bitmap des blocs, parties verifiees,
// sources connues). L'etat est reecrit a chaque bloc complete (au plus toutes
// les 2 s) et a la pause. A la fin, .part est renomme en <nom> et le .met
// supprime. Pause, fermeture de l'app ou redemarrage : on repart des blocs
// presents. Les blocs en cours de reception (< 180 Ko par pair) sont perdus.
#pragma once
#include "ed2k.h"
#include <mutex>
#include <thread>
#include <chrono>
#include <map>
#include <set>
#include <utility>

namespace edk {

struct DlStats {
    int sourcesKnown = 0;
    int sourcesActive = 0;      // slot d'upload accepte, blocs en cours
    int sourcesQueued = 0;      // en file d'attente chez le pair
    int sourcesConnecting = 0;  // connexion / HELLO en cours
    int peakActive = 0;         // maximum de sources actives simultanees
    uint64_t verifiedBytes = 0;
    uint64_t resumedBytes = 0;  // octets deja presents a la reprise
    int partsVerified = 0, partsTotal = 0;
    int partsCorrupt = 0;       // parties rejetees puis retelechargees
    int blocksPresent = 0, blocksTotal = 0;
};

inline std::string partPathFor(const std::string &path) { return path + ".part"; }
inline std::string metPathFor(const std::string &path) { return path + ".part.met"; }
inline uint64_t blockCount(uint64_t size) { return (size + BLOCK_SIZE - 1) / BLOCK_SIZE; }
inline uint64_t partCount(uint64_t size) { return size ? (size + PART_SIZE - 1) / PART_SIZE : 0; }
inline uint64_t blockLen(uint64_t size, uint64_t b) {
    uint64_t start = b * BLOCK_SIZE;
    return start >= size ? 0 : std::min<uint64_t>(BLOCK_SIZE, size - start);
}
inline uint64_t partLen(uint64_t size, uint64_t p) {
    uint64_t start = p * PART_SIZE;
    return start >= size ? 0 : std::min<uint64_t>(PART_SIZE, size - start);
}

struct MetData {
    SearchResult file;
    std::vector<Hash> hashset;          // vide si pas encore recu
    std::vector<uint8_t> blocks;        // 1 = bloc present sur disque
    std::vector<uint8_t> partsVerified; // 1 = MD4 de la partie verifie
    std::vector<Source> sources;        // sources connues (ip:port)
    uint64_t presentBytes() const {
        uint64_t n = 0;
        for (size_t i = 0; i < blocks.size(); i++) if (blocks[i]) n += blockLen(file.size, i);
        return n;
    }
};

inline bool saveMet(const std::string &finalPath, const MetData &m) {
    std::string tmp = metPathFor(finalPath) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    std::string name = m.file.name;
    for (auto &c : name) if (c == '\n' || c == '\r') c = ' ';
    fprintf(f, "KORINEDK-MET-1\n");
    fprintf(f, "name=%s\n", name.c_str());
    fprintf(f, "size=%llu\n", (unsigned long long)m.file.size);
    fprintf(f, "hash=%s\n", toHex(m.file.hash).c_str());
    fprintf(f, "hashset=");
    for (size_t i = 0; i < m.hashset.size(); i++)
        fprintf(f, "%s%s", i ? "," : "", toHex(m.hashset[i]).c_str());
    fprintf(f, "\nblocks=");
    for (uint8_t b : m.blocks) fputc(b ? '1' : '0', f);
    fprintf(f, "\nparts=");
    for (uint8_t b : m.partsVerified) fputc(b ? '1' : '0', f);
    fprintf(f, "\nsources=");
    bool first = true;
    for (auto &s : m.sources) {
        if (s.ip.empty() || !s.port) continue;
        fprintf(f, "%s%s:%u", first ? "" : ",", s.ip.c_str(), s.port);
        first = false;
    }
    fprintf(f, "\n");
    bool ok = fclose(f) == 0;
    if (!ok) { remove(tmp.c_str()); return false; }
    remove(metPathFor(finalPath).c_str());
    return rename(tmp.c_str(), metPathFor(finalPath).c_str()) == 0;
}

inline bool loadMetFile(const std::string &metPath, MetData &m) {
    FILE *f = fopen(metPath.c_str(), "rb");
    if (!f) return false;
    std::string all;
    char buf[8192];
    size_t r;
    while ((r = fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, r);
    fclose(f);
    if (all.rfind("KORINEDK-MET-1", 0) != 0) return false;
    std::map<std::string, std::string> kv;
    size_t i = 0;
    while (i < all.size()) {
        size_t eol = all.find('\n', i);
        std::string line = all.substr(i, eol == std::string::npos ? eol : eol - i);
        size_t eq = line.find('=');
        if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
        if (eol == std::string::npos) break;
        i = eol + 1;
    }
    m = MetData();
    m.file.name = kv["name"];
    m.file.size = strtoull(kv["size"].c_str(), nullptr, 10);
    if (!m.file.size || !fromHex(kv["hash"], m.file.hash)) return false;
    std::string hs = kv["hashset"];
    while (hs.size() >= 32) {
        Hash h;
        if (!fromHex(hs.substr(0, 32), h)) break;
        m.hashset.push_back(h);
        hs = hs.size() > 33 ? hs.substr(33) : "";
    }
    for (char c : kv["blocks"]) m.blocks.push_back(c == '1' ? 1 : 0);
    for (char c : kv["parts"]) m.partsVerified.push_back(c == '1' ? 1 : 0);
    if (m.blocks.size() != blockCount(m.file.size)) return false;
    if (m.partsVerified.size() != partCount(m.file.size))
        m.partsVerified.assign((size_t)partCount(m.file.size), 0);
    std::string srcs = kv["sources"];
    size_t j = 0;
    while (j < srcs.size()) {
        size_t comma = srcs.find(',', j);
        std::string one = srcs.substr(j, comma == std::string::npos ? comma : comma - j);
        size_t colon = one.rfind(':');
        if (colon != std::string::npos) {
            Source s;
            s.ip = one.substr(0, colon);
            s.port = (uint16_t)atoi(one.c_str() + colon + 1);
            s.highId = true;
            if (!s.ip.empty() && s.port) m.sources.push_back(s);
        }
        if (comma == std::string::npos) break;
        j = comma + 1;
    }
    return true;
}

// Reception annulable : rend 1 = paquet, 0 = rien recu dans le delai
// (connexion toujours synchronisee), -1 = ferme / desynchronise / annule.
inline int recvExactCancellable(int fd, uint8_t *p, size_t n, int timeoutMs,
                                const std::atomic<bool> *cancel, bool &anyByte) {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    size_t got = 0;
    while (got < n) {
        if (cancel && cancel->load()) return -1;
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return anyByte || got ? -1 : 0;
        long remain = (long)std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        pollfd pfd{fd, POLLIN, 0};
        int r = ::poll(&pfd, 1, (int)std::min<long>(remain, 200));
        if (r < 0) return -1;
        if (r == 0) continue;
        ssize_t g = ::recv(fd, p + got, n - got, 0);
        if (g <= 0) return -1;
        anyByte = true;
        got += (size_t)g;
    }
    return 1;
}
inline int recvPacketCancellable(Conn &c, Packet &p, int timeoutMs,
                                 const std::atomic<bool> *cancel) {
    uint8_t head[5];
    bool any = false;
    int r = recvExactCancellable(c.fd, head, 5, timeoutMs, cancel, any);
    if (r != 1) return r;
    p.proto = head[0];
    uint32_t size = head[1] | (head[2] << 8) | ((uint32_t)head[3] << 16) | ((uint32_t)head[4] << 24);
    if (size == 0 || size > 64u * 1024 * 1024) return -1;
    std::vector<uint8_t> raw(size);
    any = true;
    if (recvExactCancellable(c.fd, raw.data(), size, 60000, cancel, any) != 1) return -1;
    p.opcode = raw[0];
    p.body.d.assign(raw.begin() + 1, raw.end());
    p.body.pos = 0;
    if (p.proto == 0xD4) {
        std::vector<uint8_t> out;
        z_stream zs{};
        if (inflateInit(&zs) != Z_OK) return -1;
        zs.next_in = p.body.d.data();
        zs.avail_in = (uInt)p.body.d.size();
        uint8_t chunk[65536];
        int zr;
        do {
            zs.next_out = chunk; zs.avail_out = sizeof chunk;
            zr = inflate(&zs, 0);
            if (zr != Z_OK && zr != Z_STREAM_END) { inflateEnd(&zs); return -1; }
            out.insert(out.end(), chunk, chunk + (sizeof chunk - zs.avail_out));
        } while (zr != Z_STREAM_END);
        inflateEnd(&zs);
        p.body.d = out; p.body.pos = 0; p.proto = 0xE3;
    }
    return 1;
}

class MultiDownloader {
public:
    Server &srv;
    Download &dl;
    std::function<void(const Download &, const DlStats &)> progress;
    std::function<std::vector<Source>()> sourceProvider;  // re-demande au serveur
    int maxPeers = 8;
    int timeoutSec = 1800;
    DlStats stats;

    MultiDownloader(Server &s, Download &d) : srv(s), dl(d) {}

    bool run(const std::vector<Source> &initial);

private:
    std::mutex mu;
    FILE *out = nullptr;
    std::vector<uint8_t> blockState;   // 0 manquant, 1 en cours, 2 present
    std::vector<int> blockOwner;
    std::vector<std::vector<std::pair<uint64_t, uint64_t>>> intervals;
    std::vector<uint8_t> partVerified;
    std::vector<Hash> hashset;
    uint64_t presentBytes = 0;
    std::set<std::string> knownKeys;   // sources en file ou connectees
    std::map<std::string, std::chrono::steady_clock::time_point> lastTry;
    std::vector<Source> pending;
    std::vector<Source> knownSources;  // toutes les sources vues (pour le .met)
    int aliveThreads = 0, connecting = 0, queued = 0, active = 0, peakActive = 0;
    int nextPeerId = 1;
    int partsCorrupt = 0;
    bool finished = false;
    std::chrono::steady_clock::time_point startedAt, lastSaveAt, lastQueryAt;
    bool queriedOnce = false;

    uint64_t size() const { return dl.file.size; }
    bool cancelled() const { return dl.cancel && dl.cancel->load(); }
    bool expired() const {
        return std::chrono::steady_clock::now() - startedAt >
               std::chrono::seconds(timeoutSec);
    }
    void log(const std::string &m) { srv.log(m); }

    MetData snapshotLocked() {
        MetData m;
        m.file = dl.file;
        m.hashset = hashset;
        m.blocks.assign(blockState.size(), 0);
        for (size_t i = 0; i < blockState.size(); i++) m.blocks[i] = blockState[i] == 2 ? 1 : 0;
        m.partsVerified = partVerified;
        m.sources = knownSources;
        return m;
    }
    void saveLocked(bool force = false) {
        auto now = std::chrono::steady_clock::now();
        if (!force && now - lastSaveAt < std::chrono::seconds(2)) return;
        lastSaveAt = now;
        if (out) fflush(out);
        saveMet(dl.path, snapshotLocked());
    }
    DlStats statsLocked() {
        DlStats st;
        st.sourcesKnown = (int)knownSources.size();
        st.sourcesActive = active;
        st.sourcesQueued = queued;
        st.sourcesConnecting = connecting;
        st.peakActive = peakActive;
        st.resumedBytes = stats.resumedBytes;
        st.partsTotal = (int)partCount(size());
        st.partsCorrupt = partsCorrupt;
        st.blocksTotal = (int)blockState.size();
        for (size_t i = 0; i < blockState.size(); i++)
            if (blockState[i] == 2) st.blocksPresent++;
        for (size_t p = 0; p < partVerified.size(); p++)
            if (partVerified[p]) { st.partsVerified++; st.verifiedBytes += partLen(size(), p); }
        return st;
    }
    uint64_t receivedLocked() {
        uint64_t n = presentBytes;
        for (size_t b = 0; b < intervals.size(); b++) {
            if (blockState[b] == 2) continue;
            auto iv = intervals[b];
            std::sort(iv.begin(), iv.end());
            uint64_t curS = 0, curE = 0;
            bool open = false;
            for (auto &pr : iv) {
                if (!open) { curS = pr.first; curE = pr.second; open = true; }
                else if (pr.first <= curE) curE = std::max(curE, pr.second);
                else { n += curE - curS; curS = pr.first; curE = pr.second; }
            }
            if (open) n += curE - curS;
        }
        return std::min(n, size());
    }
    void notifyProgress() {
        Download copy;
        DlStats st;
        {
            std::lock_guard<std::mutex> lk(mu);
            dl.received = receivedLocked();
            st = statsLocked();
            stats = st;
            copy = dl;
        }
        if (progress) progress(copy, st);
    }
    void setState(const std::string &s) {
        {
            std::lock_guard<std::mutex> lk(mu);
            dl.state = s;
        }
        notifyProgress();
    }
    std::string stateTextLocked() {
        DlStats st = statsLocked();
        char buf[256];
        snprintf(buf, sizeof buf,
                 "t\u00e9l\u00e9chargement - %d source(s) active(s), %d en file, parties v\u00e9rifi\u00e9es %d/%d",
                 st.sourcesActive, st.sourcesQueued, st.partsVerified, st.partsTotal);
        return buf;
    }

    // Verifie une partie complete. mu doit etre tenu.
    void verifyPartLocked(size_t p) {
        if (p >= partVerified.size() || partVerified[p]) return;
        Hash expected;
        if (hashset.size() == partCount(size())) expected = hashset[p];
        else if (partCount(size()) == 1) expected = dl.file.hash;
        else return;  // hashset pas encore recu : verification differee
        uint64_t start = p * PART_SIZE, len = partLen(size(), p);
        // tous les blocs de la partie doivent etre presents
        for (uint64_t b = start / BLOCK_SIZE; b * BLOCK_SIZE < start + len; b++)
            if (blockState[(size_t)b] != 2) return;
        if (out) fflush(out);
        FILE *f = fopen(partPathFor(dl.path).c_str(), "rb");
        if (!f) return;
        fseek(f, (long)start, SEEK_SET);
        Md4 md;
        std::vector<uint8_t> buf(1024 * 1024);
        uint64_t left = len;
        while (left) {
            size_t want = (size_t)std::min<uint64_t>(buf.size(), left);
            size_t got = fread(buf.data(), 1, want, f);
            if (!got) break;
            md.update(buf.data(), got);
            left -= got;
        }
        fclose(f);
        if (left) return;  // fichier plus court que prevu : on ne conclut pas
        if (md.finish() == expected) {
            partVerified[p] = 1;
            log("partie " + std::to_string(p + 1) + "/" +
                std::to_string(partCount(size())) + " verifiee (MD4)");
        } else {
            partsCorrupt++;
            log("partie " + std::to_string(p + 1) +
                " corrompue : blocs effaces, retelechargement de cette partie");
            for (uint64_t b = start / BLOCK_SIZE; b * BLOCK_SIZE < start + len; b++) {
                if (blockState[(size_t)b] == 2) presentBytes -= blockLen(size(), b);
                blockState[(size_t)b] = 0;
                blockOwner[(size_t)b] = 0;
                intervals[(size_t)b].clear();
            }
        }
        saveLocked(true);
    }
    void verifyCompletePartsLocked() {
        for (size_t p = 0; p < partVerified.size(); p++) verifyPartLocked(p);
    }
    bool allPresentLocked() const {
        for (uint8_t s : blockState) if (s != 2) return false;
        return true;
    }
    void checkFinishedLocked() {
        if (!allPresentLocked()) return;
        verifyCompletePartsLocked();
        for (uint8_t v : partVerified) if (!v) {
            if (hashset.size() == partCount(size())) return;  // partie a refaire
            // sans hashset, le controle final du hash complet tranchera
        }
        finished = true;
    }

    // Donnees recues d'un pair (peut couvrir plusieurs blocs).
    void addData(uint64_t start, const uint8_t *data, size_t len) {
        if (start >= size() || !len) return;
        if (start + len > size()) len = (size_t)(size() - start);
        {
            std::lock_guard<std::mutex> lk(mu);
            if (!out) return;
            fseek(out, (long)start, SEEK_SET);
            fwrite(data, 1, len, out);
            fflush(out);
            uint64_t end = start + len;
            for (uint64_t b = start / BLOCK_SIZE; b * BLOCK_SIZE < end; b++) {
                if (blockState[(size_t)b] == 2) continue;
                uint64_t bs = b * BLOCK_SIZE, be = bs + blockLen(size(), b);
                intervals[(size_t)b].push_back({std::max(start, bs), std::min(end, be)});
                // couverture complete du bloc ?
                auto iv = intervals[(size_t)b];
                std::sort(iv.begin(), iv.end());
                uint64_t cover = bs;
                for (auto &pr : iv) {
                    if (pr.first > cover) break;
                    cover = std::max(cover, pr.second);
                }
                if (cover >= be) {
                    blockState[(size_t)b] = 2;
                    blockOwner[(size_t)b] = 0;
                    intervals[(size_t)b].clear();
                    presentBytes += blockLen(size(), b);
                    size_t part = (size_t)(bs / PART_SIZE);
                    verifyPartLocked(part);
                    saveLocked();
                }
            }
            dl.state = stateTextLocked();
            checkFinishedLocked();
        }
        notifyProgress();
    }

    struct BlockReq { uint64_t start = 0, end = 0; int block = -1; };
    // Assigne jusqu'a 3 blocs manquants, dans l'ordre (debut du fichier
    // d'abord, pour l'apercu). avail vide = pair complet.
    int assignBlocks(int peerId, const std::vector<uint8_t> &avail, BlockReq reqs[3]) {
        std::lock_guard<std::mutex> lk(mu);
        int n = 0;
        for (size_t b = 0; b < blockState.size() && n < 3; b++) {
            if (blockState[b] != 0) continue;
            size_t part = (size_t)((b * BLOCK_SIZE) / PART_SIZE);
            if (!avail.empty() && (part >= avail.size() || !avail[part])) continue;
            blockState[b] = 1;
            blockOwner[b] = peerId;
            intervals[b].clear();
            reqs[n].start = b * BLOCK_SIZE;
            reqs[n].end = reqs[n].start + blockLen(size(), b);
            reqs[n].block = (int)b;
            n++;
        }
        return n;
    }
    bool peerHasUsefulPart(const std::vector<uint8_t> &avail) {
        std::lock_guard<std::mutex> lk(mu);
        for (size_t b = 0; b < blockState.size(); b++) {
            if (blockState[b] == 2) continue;
            size_t part = (size_t)((b * BLOCK_SIZE) / PART_SIZE);
            if (avail.empty() || (part < avail.size() && avail[part])) return true;
        }
        return false;
    }
    bool myBlocksDone(const BlockReq reqs[3], int n, int peerId) {
        std::lock_guard<std::mutex> lk(mu);
        for (int i = 0; i < n; i++) {
            int b = reqs[i].block;
            if (b >= 0 && blockState[(size_t)b] == 1 && blockOwner[(size_t)b] == peerId)
                return false;   // encore en cours chez ce pair
        }
        return true;
    }
    void releasePeerBlocks(int peerId) {
        std::lock_guard<std::mutex> lk(mu);
        for (size_t b = 0; b < blockState.size(); b++)
            if (blockState[b] == 1 && blockOwner[b] == peerId) {
                blockState[b] = 0;
                blockOwner[b] = 0;
                intervals[b].clear();
            }
    }
    bool isFinished() {
        std::lock_guard<std::mutex> lk(mu);
        return finished;
    }
    void onHashset(const std::vector<Hash> &hs) {
        {
            std::lock_guard<std::mutex> lk(mu);
            std::vector<Hash> parts;
            if (hs.size() == partCount(size()) + 1 && hs[0] == dl.file.hash)
                parts.assign(hs.begin() + 1, hs.end());
            else if (hs.size() >= partCount(size()))
                parts.assign(hs.begin(), hs.begin() + (size_t)partCount(size()));
            else return;
            if (parts == hashset) return;
            bool replacing = hashset.size() == partCount(size());
            hashset = parts;
            if (replacing) {
                log("hashset different recu : parties a re-verifier");
                partVerified.assign(partVerified.size(), 0);
            }
            log("hashset recu : " + std::to_string(hashset.size()) + " parties");
            verifyCompletePartsLocked();
            saveLocked(true);
            checkFinishedLocked();
        }
        notifyProgress();
    }
    bool needHashset() {
        // Toujours demander : confirme le hashset repris du .met (ou le remplace).
        return partCount(size()) > 1;
    }

    void peerThread(Source src, int peerId) {
        {
            std::lock_guard<std::mutex> lk(mu);
            connecting++;
        }
        notifyProgress();
        Conn c;
        // Sous Korin, connect bloque toujours (meme en non bloquant) : le
        // delai systeme fait foi, les autres pairs avancent en parallele.
        bool connected = c.connectTo(src.ip, src.port);
        {
            std::lock_guard<std::mutex> lk(mu);
            connecting--;
        }
        if (!connected) {
            log("source injoignable : " + src.ip + ":" + std::to_string(src.port));
            notifyProgress();
            peerDone(peerId, src);
            return;
        }
        log("source connectee : " + src.ip + ":" + std::to_string(src.port));
        {   // OP_HELLO
            Buf b; b.u8(0x10); b.hash(srv.userHash); b.u32(srv.myId); b.u16(CLIENT_PORT);
            b.u32(5);
            writeTagStr(b, 0x01, srv.nick);
            writeTagU32(b, 0x11, 60);
            writeTagU32(b, 0xFB, (50u << 10) | (1u << 7));
            writeTagU32(b, 0xFA, 0);
            writeTagU32(b, 0xF9, (4672u << 16) | 4665u);
            unsigned a=0,b2=0,c2=0,d2=0;
            sscanf(srv.info.ip.c_str(), "%u.%u.%u.%u", &a,&b2,&c2,&d2);
            b.u8((uint8_t)a); b.u8((uint8_t)b2); b.u8((uint8_t)c2); b.u8((uint8_t)d2);
            b.u16(srv.info.port);
            if (!sendPacket(c, 0xE3, 0x01, b)) { c.close(); peerDone(peerId, src); return; }
        }
        std::vector<uint8_t> avail;      // parties chez ce pair, vide = complet/inconnu
        bool askedUpload = false, accepted = false, countedQueued = false;
        BlockReq reqs[3];
        int nReqs = 0;
        int outOfPartReqs = 0;
        auto lastMsg = std::chrono::steady_clock::now();
        auto lastData = lastMsg;
        auto requestNext = [&]() -> bool {
            nReqs = assignBlocks(peerId, avail, reqs);
            if (!nReqs) return false;
            Buf b; b.hash(dl.file.hash);
            if (size() < 0x100000000ull) {
                for (int i = 0; i < 3; i++) b.u32(i < nReqs ? (uint32_t)reqs[i].start : 0);
                for (int i = 0; i < 3; i++) b.u32(i < nReqs ? (uint32_t)reqs[i].end : 0);
                sendPacket(c, 0xE3, 0x47, b);       // OP_REQUESTPARTS
            } else {
                for (int i = 0; i < 3; i++) b.u64(i < nReqs ? reqs[i].start : 0);
                for (int i = 0; i < 3; i++) b.u64(i < nReqs ? reqs[i].end : 0);
                sendPacket(c, 0xC5, 0xA3, b);       // OP_REQUESTPARTS_I64
            }
            return true;
        };
        auto setQueued = [&](bool q) {
            if (q == countedQueued) return;
            countedQueued = q;
            std::lock_guard<std::mutex> lk(mu);
            queued += q ? 1 : -1;
        };
        bool leave = false;
        while (!leave && !cancelled() && !expired() && !isFinished()) {
            Packet p;
            int r = recvPacketCancellable(c, p, 2000, dl.cancel);
            if (r == 0) {   // rien recu, connexion toujours synchronisee
                auto now = std::chrono::steady_clock::now();
                if (accepted && nReqs && myBlocksDone(reqs, nReqs, peerId)) {
                    if (!requestNext() && !peerHasUsefulPart(avail)) leave = true;
                } else if (accepted && !nReqs) {
                    if (!requestNext()) {
                        if (!peerHasUsefulPart(avail)) leave = true;
                        // sinon tout le reste est en cours chez d'autres pairs :
                        // on attend, un bloc orphelin nous reviendra.
                    }
                }
                if (accepted && now - lastData > std::chrono::seconds(60)) {
                    log("source sans donnees depuis 60 s, blocs reassignes : " + src.ip);
                    leave = true;
                }
                if (!accepted && now - lastMsg > std::chrono::seconds(180)) leave = true;
                continue;
            }
            if (r < 0) break;
            lastMsg = std::chrono::steady_clock::now();
            if (p.proto == 0xC5 && p.opcode == 0x01) {   // OP_EMULEINFO
                Buf b; b.u8(0x01); b.u8(0x01); b.u32(0);
                sendPacket(c, 0xC5, 0x02, b);
                continue;
            }
            switch (p.opcode) {
                case 0x4C: {   // OP_HELLOANSWER
                    Buf b; b.hash(dl.file.hash);
                    sendPacket(c, 0xE3, 0x4F, b);   // OP_SETREQFILEID
                    sendPacket(c, 0xE3, 0x58, b);   // OP_REQUESTFILENAME
                    if (needHashset()) sendPacket(c, 0xE3, 0x51, b);  // OP_HASHSETREQUEST
                    break; }
                case 0x50: {   // OP_FILESTATUS : parties disponibles chez le pair
                    p.body.rhash();
                    uint16_t n = p.body.ru16();
                    avail.clear();
                    if (n) {
                        avail.assign(n, 0);
                        for (int i = 0; i < n; i++) {
                            size_t byteIdx = p.body.pos + (size_t)i / 8;
                            if (byteIdx < p.body.d.size())
                                avail[i] = (p.body.d[byteIdx] >> (i % 8)) & 1;
                        }
                    }
                    if (!askedUpload) {
                        askedUpload = true;
                        Buf b; b.hash(dl.file.hash);
                        sendPacket(c, 0xE3, 0x54, b);   // OP_STARTUPLOADREQ
                        setQueued(true);
                        notifyProgress();
                    }
                    break; }
                case 0x59:     // OP_REQFILENAMEANSWER
                    if (!askedUpload) {
                        askedUpload = true;
                        Buf b; b.hash(dl.file.hash);
                        sendPacket(c, 0xE3, 0x54, b);
                        setQueued(true);
                        notifyProgress();
                    }
                    break;
                case 0x52: {   // OP_HASHSETANSWER : hash fichier, compteur, parties
                    Hash answeredFor = p.body.rhash();
                    uint16_t n = p.body.ru16();
                    if (answeredFor != dl.file.hash) break;
                    std::vector<Hash> hs;
                    for (int i = 0; i < n; i++) hs.push_back(p.body.rhash());
                    onHashset(hs);
                    break; }
                case 0x55: {   // OP_ACCEPTUPLOADREQ
                    if (!accepted) {
                        accepted = true;
                        setQueued(false);
                        {
                            std::lock_guard<std::mutex> lk(mu);
                            active++;
                            peakActive = std::max(peakActive, active);
                            dl.state = stateTextLocked();
                        }
                        log("slot accepte chez " + src.ip + " (" +
                            std::to_string(stats.sourcesActive + 1) + " source(s) active(s) au plus)");
                        notifyProgress();
                    }
                    lastData = std::chrono::steady_clock::now();
                    if (!nReqs || myBlocksDone(reqs, nReqs, peerId))
                        if (!requestNext() && !peerHasUsefulPart(avail)) leave = true;
                    break; }
                case 0x5C:     // OP_QUEUERANK (ancien)
                case 0x60: {   // OP_QUEUERANKING (eMule)
                    uint32_t rank = p.body.ru32();
                    setQueued(true);
                    log("file d'attente chez " + src.ip + ", rang " + std::to_string(rank));
                    notifyProgress();
                    break; }
                case 0x46:     // OP_SENDINGPART
                case 0xA2: {   // OP_SENDINGPART_I64
                    p.body.rhash();
                    uint64_t start, end;
                    if (p.opcode == 0x46) { start = p.body.ru32(); end = p.body.ru32(); }
                    else { start = p.body.ru64(); end = p.body.ru64(); }
                    size_t dataLen = p.body.d.size() - p.body.pos;
                    if (end > start && dataLen >= end - start) {
                        lastData = std::chrono::steady_clock::now();
                        addData(start, &p.body.d[p.body.pos], (size_t)(end - start));
                    }
                    if (accepted && nReqs && myBlocksDone(reqs, nReqs, peerId))
                        if (!requestNext() && !peerHasUsefulPart(avail)) leave = true;
                    break; }
                case 0x40: {   // OP_COMPRESSEDPART (proto 0xC5)
                    if (p.proto != 0xC5) break;
                    p.body.rhash();
                    uint64_t start = p.body.ru32();
                    uint32_t compSize = p.body.ru32();
                    size_t availBytes = p.body.d.size() - p.body.pos;
                    if (compSize > availBytes) compSize = (uint32_t)availBytes;
                    std::vector<uint8_t> raw(BLOCK_SIZE + 1024);
                    z_stream zs{};
                    if (inflateInit(&zs) == Z_OK) {
                        zs.next_in = &p.body.d[p.body.pos]; zs.avail_in = compSize;
                        zs.next_out = raw.data(); zs.avail_out = (uInt)raw.size();
                        int zr = inflate(&zs, Z_FINISH);
                        if (zr == Z_OK || zr == Z_STREAM_END) {
                            size_t got = raw.size() - zs.avail_out;
                            lastData = std::chrono::steady_clock::now();
                            addData(start, raw.data(), got);
                        }
                        inflateEnd(&zs);
                    }
                    if (accepted && nReqs && myBlocksDone(reqs, nReqs, peerId))
                        if (!requestNext() && !peerHasUsefulPart(avail)) leave = true;
                    break; }
                case 0x48:     // OP_FILEREQANSNOFIL
                    log("le pair " + src.ip + " n'a pas le fichier");
                    leave = true;
                    break;
                case 0x57:     // OP_OUTOFPARTREQS
                    outOfPartReqs++;
                    releasePeerBlocks(peerId);
                    nReqs = 0;
                    log("pair " + src.ip + " sans bloc a donner (" +
                        std::to_string(outOfPartReqs) + ")");
                    if (outOfPartReqs >= 3) leave = true;
                    break;
                default:
                    break;
            }
        }
        setQueued(false);
        if (accepted) {
            std::lock_guard<std::mutex> lk(mu);
            active--;
        }
        c.close();
        notifyProgress();
        peerDone(peerId, src);
    }
    void peerDone(int peerId, const Source &src) {
        releasePeerBlocks(peerId);
        std::lock_guard<std::mutex> lk(mu);
        aliveThreads--;
        std::string key = src.ip + ":" + std::to_string(src.port);
        knownKeys.erase(key);
        lastTry[key] = std::chrono::steady_clock::now();
    }

    void addSourcesLocked(const std::vector<Source> &srcs) {
        auto now = std::chrono::steady_clock::now();
        for (auto &s : srcs) {
            if (s.ip.empty() || !s.port) continue;   // Low ID : injoignable en direct
            std::string key = s.ip + ":" + std::to_string(s.port);
            bool seen = false;
            for (auto &k : knownSources) if (k.ip == s.ip && k.port == s.port) seen = true;
            if (!seen) knownSources.push_back(s);
            if (knownKeys.count(key)) continue;
            auto it = lastTry.find(key);
            if (it != lastTry.end() && now - it->second < std::chrono::seconds(20))
                continue;   // retentative trop tot apres une deconnexion
            knownKeys.insert(key);
            pending.push_back(s);
        }
    }
};

inline bool MultiDownloader::run(const std::vector<Source> &initial) {
    startedAt = std::chrono::steady_clock::now();
    lastSaveAt = startedAt - std::chrono::seconds(10);
    lastQueryAt = startedAt;
    dl.done = false;
    dl.failed = false;
    size_t nBlocks = (size_t)blockCount(size());
    blockState.assign(nBlocks, 0);
    blockOwner.assign(nBlocks, 0);
    intervals.assign(nBlocks, {});
    partVerified.assign((size_t)partCount(size()), 0);
    presentBytes = 0;
    stats = DlStats();

    MetData met;
    bool resumed = false;
    FILE *probe = fopen(partPathFor(dl.path).c_str(), "rb");
    bool partExists = probe != nullptr;
    if (probe) fclose(probe);
    if (partExists && loadMetFile(metPathFor(dl.path), met) &&
        met.file.hash == dl.file.hash && met.file.size == size()) {
        resumed = true;
        hashset = met.hashset;
        partVerified = met.partsVerified;
        for (size_t i = 0; i < nBlocks && i < met.blocks.size(); i++)
            if (met.blocks[i]) {
                blockState[i] = 2;
                presentBytes += blockLen(size(), i);
            }
        stats.resumedBytes = presentBytes;
        std::lock_guard<std::mutex> lk(mu);
        addSourcesLocked(met.sources);
        log("reprise : " + humanSize(presentBytes) + " deja presents (" +
            std::to_string(size() ? 100 * presentBytes / size() : 0) + " %), " +
            std::to_string(met.sources.size()) + " source(s) connues");
    }
    out = fopen(partPathFor(dl.path).c_str(), resumed ? "r+b" : "wb");
    if (!out) {
        dl.state = "impossible d'\u00e9crire " + partPathFor(dl.path);
        dl.failed = true;
        notifyProgress();
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(mu);
        addSourcesLocked(initial);
        verifyCompletePartsLocked();
        checkFinishedLocked();
        saveLocked(true);
        dl.state = finished ? "v\u00e9rification finale" : stateTextLocked();
    }
    notifyProgress();

    std::vector<std::thread> threads;
    int sourceRounds = 0;
    while (!isFinished() && !cancelled() && !expired()) {
        for (;;) {
            Source next;
            int peerId = 0;
            {
                std::lock_guard<std::mutex> lk(mu);
                if (pending.empty() || aliveThreads >= maxPeers) break;
                next = pending.front();
                pending.erase(pending.begin());
                peerId = nextPeerId++;
                aliveThreads++;
            }
            threads.emplace_back([this, next, peerId] { peerThread(next, peerId); });
        }
        int alive, pend;
        {
            std::lock_guard<std::mutex> lk(mu);
            alive = aliveThreads;
            pend = (int)pending.size();
        }
        auto now = std::chrono::steady_clock::now();
        bool wantMore = sourceProvider &&
            ((alive == 0 && pend == 0) ||
             (now - lastQueryAt > std::chrono::seconds(60) && alive < maxPeers));
        if (wantMore && (!queriedOnce || now - lastQueryAt > std::chrono::seconds(20))) {
            queriedOnce = true;
            lastQueryAt = now;
            sourceRounds++;
            log("demande de sources au serveur (tour " + std::to_string(sourceRounds) + ")");
            auto fresh = sourceProvider();
            size_t before;
            {
                std::lock_guard<std::mutex> lk(mu);
                before = knownSources.size();
                addSourcesLocked(fresh);
                saveLocked(true);
            }
            log(std::to_string(fresh.size()) + " source(s) renvoyee(s), " +
                std::to_string(knownSources.size() - before) + " nouvelle(s)");
            notifyProgress();
            continue;
        }
        if (alive == 0 && pend == 0) {
            if (!sourceProvider || sourceRounds >= 6) break;
            std::this_thread::sleep_for(std::chrono::seconds(5));
            continue;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    for (auto &t : threads) if (t.joinable()) t.join();

    bool ok = false;
    {
        std::lock_guard<std::mutex> lk(mu);
        checkFinishedLocked();
        if (out) { fflush(out); fclose(out); out = nullptr; }
        if (finished) {
            Hash h;
            std::vector<Hash> parts;
            if (hashFile(partPathFor(dl.path), h, &parts) && h == dl.file.hash) {
                remove(dl.path.c_str());
                if (rename(partPathFor(dl.path).c_str(), dl.path.c_str()) == 0) {
                    remove(metPathFor(dl.path).c_str());
                    dl.done = true;
                    dl.received = size();
                    dl.state = "termin\u00e9, hash v\u00e9rifi\u00e9";
                    ok = true;
                    log("telechargement termine et hash MD4 verifie : " + toHex(h) +
                        " (pic " + std::to_string(peakActive) + " source(s) active(s))");
                } else {
                    dl.state = "termin\u00e9 mais renommage du .part impossible";
                    dl.failed = true;
                }
            } else {
                dl.state = "termin\u00e9 mais hash diff\u00e9rent !";
                dl.failed = true;
                log(dl.state + " (attendu " + toHex(dl.file.hash) + ", obtenu " + toHex(h) + ")");
                saveLocked(true);
            }
        } else {
            saveLocked(true);
            uint64_t have = presentBytes;
            int pct = size() ? (int)(100 * have / size()) : 0;
            if (cancelled())
                dl.state = "pause \u00e0 " + std::to_string(pct) + " % (reprise possible)";
            else if (expired())
                dl.state = "d\u00e9lai d\u00e9pass\u00e9 \u00e0 " + std::to_string(pct) + " % (reprise possible)";
            else
                dl.state = "aucune source joignable \u00e0 " + std::to_string(pct) +
                           " % (reprise possible)";
            log(dl.state + " : " + humanSize(have) + " / " + humanSize(size()));
        }
        stats = statsLocked();
        dl.received = dl.done ? size() : receivedLocked();
    }
    notifyProgress();
    return ok;
}

inline bool downloadMulti(Server &srv, const std::vector<Source> &sources, Download &dl,
                          const std::function<void(const Download &, const DlStats &)> &progress,
                          const std::function<std::vector<Source>()> &sourceProvider = nullptr,
                          int timeoutSec = 1800, DlStats *outStats = nullptr) {
    MultiDownloader md(srv, dl);
    md.progress = progress;
    md.sourceProvider = sourceProvider;
    md.timeoutSec = timeoutSec;
    bool ok = md.run(sources);
    if (outStats) *outStats = md.stats;
    return ok;
}

} // namespace edk
