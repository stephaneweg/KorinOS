// tools/korinedk/test_multi.cpp -- banc de Korin EDK (src/apps/korinedk, docs/KORINEDK.md), construit et lance par check.sh.
// Test synthetique reproductible du moteur multi-sources + reprise.
// Trois faux pairs eD2k locaux servent un fichier de ~22 Mo :
//  phase A : telechargement interrompu a ~50 % (pause), etat .part.met verifie ;
//  phase B : reprise avec un pair en file d'attente qui corrompt une partie,
//            un pair qui se deconnecte en plein bloc, et un pair propre.
// Le fichier final doit passer le hash eD2k complet.
#include "multi.h"
#include <thread>
#include <atomic>

using namespace edk;

static std::vector<uint8_t> g_data;
static Hash g_hash;
static std::vector<Hash> g_parts;
static std::atomic<bool> g_corrupted{false};
static const char *g_name = "korinedk-multi-test.bin";

struct FakePeer {
    int port;
    int mode;   // 0 propre, 1 file d'attente + corruption, 2 deconnexion
    std::thread th;
};

static void servePeer(int port, int mode) {
    int ls = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(0x7f000001);
    if (::bind(ls, (sockaddr *)&a, sizeof a) != 0 || ::listen(ls, 4) != 0) {
        printf("faux pair %d : bind/listen impossible\n", port);
        return;
    }
    int fd = ::accept(ls, nullptr, nullptr);
    ::close(ls);
    if (fd < 0) return;
    Conn c;
    c.fd = fd;
    long chunksSent = 0;
    bool accepted = false;
    for (;;) {
        Packet p;
        if (!recvPacket(c, p, 30000)) break;
        if (p.proto == 0xC5) continue;   // reponses eMule du client
        switch (p.opcode) {
            case 0x01: {   // HELLO -> HELLOANSWER
                Buf b; b.u8(0x10); b.hash(g_hash); b.u32(0x0100007f); b.u16((uint16_t)port); b.u32(0);
                sendPacket(c, 0xE3, 0x4C, b);
                break; }
            case 0x4F: {   // SETREQFILEID -> FILESTATUS (complet)
                Buf b; b.hash(g_hash); b.u16(0);
                sendPacket(c, 0xE3, 0x50, b);
                break; }
            case 0x58: {   // REQUESTFILENAME
                Buf b; b.hash(g_hash); b.str16(g_name);
                sendPacket(c, 0xE3, 0x59, b);
                break; }
            case 0x51: {   // HASHSETREQUEST
                Buf b; b.hash(g_hash); b.u16((uint16_t)g_parts.size());
                for (auto &h : g_parts) b.hash(h);
                sendPacket(c, 0xE3, 0x52, b);
                break; }
            case 0x54: {   // STARTUPLOADREQ
                if (mode == 1 && !accepted) {
                    Buf q; q.u32(3);
                    sendPacket(c, 0xC5, 0x60, q);   // QUEUERANKING rang 3
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                }
                accepted = true;
                Buf b;
                sendPacket(c, 0xE3, 0x55, b);       // ACCEPTUPLOADREQ
                break; }
            case 0x47: {   // REQUESTPARTS : 3 intervalles
                p.body.rhash();
                uint32_t starts[3], ends[3];
                for (int i = 0; i < 3; i++) starts[i] = p.body.ru32();
                for (int i = 0; i < 3; i++) ends[i] = p.body.ru32();
                bool drop = false;
                for (int i = 0; i < 3 && !drop; i++) {
                    uint64_t pos = starts[i];
                    while (pos < ends[i]) {
                        uint64_t chunkEnd = std::min<uint64_t>(pos + 10240, ends[i]);
                        std::vector<uint8_t> chunk(g_data.begin() + (size_t)pos,
                                                   g_data.begin() + (size_t)chunkEnd);
                        if (mode == 1 && pos >= PART_SIZE && pos < 2 * PART_SIZE &&
                            !g_corrupted.exchange(true)) {
                            for (auto &byte : chunk) byte ^= 0xFF;
                            printf("faux pair %d : partie 2 corrompue volontairement a %llu\n",
                                   port, (unsigned long long)pos);
                        }
                        Buf b; b.hash(g_hash); b.u32((uint32_t)pos); b.u32((uint32_t)chunkEnd);
                        b.bytes(chunk.data(), chunk.size());
                        if (!sendPacket(c, 0xE3, 0x46, b)) { drop = true; break; }
                        chunksSent++;
                        pos = chunkEnd;
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                        if (mode == 2 && chunksSent >= 70) {
                            printf("faux pair %d : deconnexion brutale apres %ld blocs de 10 Ko\n",
                                   port, chunksSent);
                            c.close();
                            return;
                        }
                    }
                }
                if (drop) { c.close(); return; }
                break; }
            default:
                break;
        }
    }
    c.close();
}

int main() {
    const uint64_t size = 2 * PART_SIZE + 3000000;
    g_data.resize((size_t)size);
    uint32_t x = 0x12345678;
    for (size_t i = 0; i < g_data.size(); i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        g_data[i] = (uint8_t)(x >> 24);
    }
    const std::string srcPath = "/tmp/korinedk-multi-src.bin";
    const std::string dlPath = "/tmp/korinedk-multi-dl.bin";
    {
        FILE *f = fopen(srcPath.c_str(), "wb");
        fwrite(g_data.data(), 1, g_data.size(), f);
        fclose(f);
    }
    if (!hashFile(srcPath, g_hash, &g_parts)) { printf("KO hash source\n"); return 1; }
    printf("fichier de test : %s, %zu parties, hash %s\n",
           humanSize(size).c_str(), g_parts.size(), toHex(g_hash).c_str());
    remove(dlPath.c_str());
    remove(partPathFor(dlPath).c_str());
    remove(metPathFor(dlPath).c_str());

    Server srv;
    srv.log = [](const std::string &m){ printf("[%s]\n", m.c_str()); fflush(stdout); };
    srv.nick = "KorinEDK-test";
    srv.myId = 12345;
    srv.info = {"serveur fictif", "127.0.0.1", 4661};
    for (size_t i = 0; i < srv.userHash.size(); i++) srv.userHash[i] = (uint8_t)(i * 7 + 1);
    srv.userHash[5] = 14; srv.userHash[14] = 111;

    Download dl;
    dl.file.name = g_name;
    dl.file.size = size;
    dl.file.hash = g_hash;
    dl.path = dlPath;
    std::atomic<bool> cancel{false};
    dl.cancel = &cancel;

    auto makeSources = [] {
        std::vector<Source> srcs;
        for (int port : {14662, 14663, 14664}) {
            Source s; s.ip = "127.0.0.1"; s.port = (uint16_t)port; s.highId = true;
            srcs.push_back(s);
        }
        return srcs;
    };

    // ---- phase A : interruption a ~50 % ----
    printf("\n== phase A : 3 pairs propres, pause a 50 %% ==\n");
    FakePeer peersA[3] = {{14662, 0, {}}, {14663, 0, {}}, {14664, 0, {}}};
    for (auto &fp : peersA) fp.th = std::thread(servePeer, fp.port, fp.mode);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    DlStats stA;
    bool okA = downloadMulti(srv, makeSources(), dl,
        [&cancel, size](const Download &d, const DlStats &) {
            if (d.received > size / 2) cancel.store(true);
        }, nullptr, 120, &stA);
    for (auto &fp : peersA) if (fp.th.joinable()) fp.th.join();
    MetData metA;
    bool metOk = loadMetFile(metPathFor(dlPath), metA);
    printf("phase A : ok=%d, pic sources actives=%d, etat=%s\n", okA, stA.peakActive, dl.state.c_str());
    if (metOk)
        printf("  .part.met : %s presents (%d %%), parties verifiees %d/%zu\n",
               humanSize(metA.presentBytes()).c_str(),
               (int)(100 * metA.presentBytes() / size),
               (int)std::count(metA.partsVerified.begin(), metA.partsVerified.end(), 1),
               metA.partsVerified.size());
    bool passA = !okA && metOk && stA.peakActive >= 2 &&
                 metA.presentBytes() > size / 3 && metA.presentBytes() < size &&
                 !metA.partsVerified.empty() && metA.partsVerified[0] == 1;
    printf("%s phase A (multi-sources + pause + etat persiste)\n", passA ? "OK " : "KO ");
    if (!passA) return 1;
    uint64_t resumedExpected = metA.presentBytes();

    // ---- phase B : reprise, file d'attente, corruption, deconnexion ----
    printf("\n== phase B : reprise, corruption partie 2, deconnexion d'un pair ==\n");
    cancel.store(false);
    dl.done = false;
    FakePeer peersB[3] = {{14662, 1, {}}, {14663, 2, {}}, {14664, 0, {}}};
    for (auto &fp : peersB) fp.th = std::thread(servePeer, fp.port, fp.mode);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    DlStats stB;
    bool okB = downloadMulti(srv, makeSources(), dl,
        [](const Download &, const DlStats &) {}, nullptr, 180, &stB);
    for (auto &fp : peersB) if (fp.th.joinable()) fp.th.join();
    Hash finalHash;
    bool hashOk = hashFile(dlPath, finalHash) && finalHash == g_hash;
    FILE *probe = fopen(metPathFor(dlPath).c_str(), "rb");
    bool metGone = probe == nullptr;
    if (probe) fclose(probe);
    printf("phase B : ok=%d, pic sources actives=%d, repris %s (attendu %s), "
           "parties verifiees %d/%d, parties corrompues refaites %d, hash final %s, .met supprime %d\n",
           okB, stB.peakActive, humanSize(stB.resumedBytes).c_str(),
           humanSize(resumedExpected).c_str(), stB.partsVerified, stB.partsTotal,
           stB.partsCorrupt, hashOk ? "OK" : "KO", metGone);
    bool passB = okB && hashOk && metGone && stB.peakActive >= 2 &&
                 stB.resumedBytes == resumedExpected &&
                 stB.partsVerified == stB.partsTotal && stB.partsCorrupt >= 1;
    printf("%s phase B (reprise + verification par partie + reassignment)\n", passB ? "OK " : "KO ");
    return passA && passB ? 0 : 1;
}
