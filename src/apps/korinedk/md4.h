// MD4 (RFC 1320), implementation originale pour Korin EDK.
// Necessaire : les hash eD2k sont des MD4, OpenSSL 3 ne l'expose plus simplement.
#pragma once
#include <cstdint>
#include <cstring>
#include <array>
#include <string>

namespace edk {

class Md4 {
public:
    Md4() { reset(); }
    void reset() {
        a_ = 0x67452301; b_ = 0xefcdab89; c_ = 0x98badcfe; d_ = 0x10325476;
        len_ = 0; bufLen_ = 0;
    }
    void update(const void *data, size_t n) {
        const uint8_t *p = (const uint8_t *)data;
        len_ += n;
        while (n) {
            size_t take = 64 - bufLen_;
            if (take > n) take = n;
            memcpy(buf_ + bufLen_, p, take);
            bufLen_ += take; p += take; n -= take;
            if (bufLen_ == 64) { block(buf_); bufLen_ = 0; }
        }
    }
    std::array<uint8_t,16> finish() {
        uint64_t bits = len_ * 8;
        uint8_t pad = 0x80;
        update(&pad, 1);
        uint8_t zero = 0;
        while (bufLen_ != 56) update(&zero, 1);
        // update() a gonfle len_ : on ecrit la longueur d'origine a la main
        for (int i = 0; i < 8; i++) buf_[56+i] = (uint8_t)(bits >> (8*i));
        block(buf_);
        std::array<uint8_t,16> out;
        uint32_t v[4] = {a_, b_, c_, d_};
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) out[i*4+j] = (uint8_t)(v[i] >> (8*j));
        return out;
    }
private:
    static uint32_t rol(uint32_t x, int s) { return (x << s) | (x >> (32 - s)); }
    static uint32_t F(uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (~x & z); }
    static uint32_t G(uint32_t x, uint32_t y, uint32_t z) { return (x & y) | (x & z) | (y & z); }
    static uint32_t H(uint32_t x, uint32_t y, uint32_t z) { return x ^ y ^ z; }
    void block(const uint8_t *p) {
        uint32_t x[16];
        for (int i = 0; i < 16; i++)
            x[i] = (uint32_t)p[i*4] | ((uint32_t)p[i*4+1] << 8) |
                   ((uint32_t)p[i*4+2] << 16) | ((uint32_t)p[i*4+3] << 24);
        uint32_t a=a_, b=b_, c=c_, d=d_;
        auto r1 = [&](uint32_t &w, uint32_t x_, uint32_t y, uint32_t z, int k, int s){
            w = rol(w + F(x_,y,z) + x[k], s); };
        auto r2 = [&](uint32_t &w, uint32_t x_, uint32_t y, uint32_t z, int k, int s){
            w = rol(w + G(x_,y,z) + x[k] + 0x5a827999u, s); };
        auto r3 = [&](uint32_t &w, uint32_t x_, uint32_t y, uint32_t z, int k, int s){
            w = rol(w + H(x_,y,z) + x[k] + 0x6ed9eba1u, s); };
        r1(a,b,c,d,0,3);  r1(d,a,b,c,1,7);  r1(c,d,a,b,2,11); r1(b,c,d,a,3,19);
        r1(a,b,c,d,4,3);  r1(d,a,b,c,5,7);  r1(c,d,a,b,6,11); r1(b,c,d,a,7,19);
        r1(a,b,c,d,8,3);  r1(d,a,b,c,9,7);  r1(c,d,a,b,10,11);r1(b,c,d,a,11,19);
        r1(a,b,c,d,12,3); r1(d,a,b,c,13,7); r1(c,d,a,b,14,11);r1(b,c,d,a,15,19);
        r2(a,b,c,d,0,3);  r2(d,a,b,c,4,5);  r2(c,d,a,b,8,9);  r2(b,c,d,a,12,13);
        r2(a,b,c,d,1,3);  r2(d,a,b,c,5,5);  r2(c,d,a,b,9,9);  r2(b,c,d,a,13,13);
        r2(a,b,c,d,2,3);  r2(d,a,b,c,6,5);  r2(c,d,a,b,10,9); r2(b,c,d,a,14,13);
        r2(a,b,c,d,3,3);  r2(d,a,b,c,7,5);  r2(c,d,a,b,11,9); r2(b,c,d,a,15,13);
        r3(a,b,c,d,0,3);  r3(d,a,b,c,8,9);  r3(c,d,a,b,4,11); r3(b,c,d,a,12,15);
        r3(a,b,c,d,2,3);  r3(d,a,b,c,10,9); r3(c,d,a,b,6,11); r3(b,c,d,a,14,15);
        r3(a,b,c,d,1,3);  r3(d,a,b,c,9,9);  r3(c,d,a,b,5,11); r3(b,c,d,a,13,15);
        r3(a,b,c,d,3,3);  r3(d,a,b,c,11,9); r3(c,d,a,b,7,11); r3(b,c,d,a,15,15);
        a_ += a; b_ += b; c_ += c; d_ += d;
    }
    uint32_t a_, b_, c_, d_;
    uint64_t len_ = 0;
    uint8_t buf_[64];
    size_t bufLen_ = 0;
};

using Hash = std::array<uint8_t,16>;
inline std::string toHex(const Hash &h) {
    static const char *d = "0123456789abcdef";
    std::string s;
    for (uint8_t b : h) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}
inline bool fromHex(const std::string &s, Hash &h) {
    if (s.size() != 32) return false;
    auto v = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (int i = 0; i < 16; i++) {
        int hi = v(s[2*i]), lo = v(s[2*i+1]);
        if (hi < 0 || lo < 0) return false;
        h[i] = (uint8_t)(hi * 16 + lo);
    }
    return true;
}
inline Hash md4Of(const void *data, size_t n) { Md4 m; m.update(data, n); return m.finish(); }

} // namespace edk
