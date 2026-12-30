#pragma once
#include "translate.h"
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>
/// Unpacks "deflate" data (zip files). `in` fills the buffer and returns how much (0: the end), `out` gets the result in pieces. Throws Bad.
class Inflate {
    const std::function<size_t(char*, size_t)> &in; const std::function<void(const char*, size_t)> &out;
    std::vector<char> ib; size_t ip = 0, il = 0; uint64_t bits = 0; int nb = 0, past = 0;      // past: bytes made up after the end
    static constexpr size_t BACK = 32768, FULL = BACK+(1<<18); std::vector<char> o; size_t op = 0, sent = 0;
    [[noreturn]] static void bad() { throw Bad("damaged"); }
    void fill() { while (nb <= 56) { uint64_t b = 0; if (ip == il) { il = past ? 0 : in(ib.data(), ib.size()); ip = 0; } if (ip < il) b = (uint8_t)ib[ip++]; else if (++past > 16) bad(); bits |= b << nb; nb += 8; } }
    uint32_t take(int n) { if (nb < n) fill(); uint32_t v = (uint32_t)(bits & ((1ull << n)-1)); bits >>= n; nb -= n; return v; }
    struct Table { std::vector<uint16_t> t; int max = 0; };      // symbol << 4 | length, by the next `max` bits
    static void build(Table &T, const uint8_t *len, int n) {
        int count[16] = {}, max = 0; for (int i = 0; i < n; i++) { count[len[i]]++; if (len[i] > max) max = len[i]; } count[0] = 0; if (!max) max = 1;
        uint32_t next[17] = {}, code = 0; int left = 1; for (int b = 1; b < 16; b++) { left = left*2-count[b]; if (left < 0) bad(); code = (code+(uint32_t)count[b-1]) << 1; next[b] = code; }
        T.max = max; T.t.assign((size_t)1 << max, 0); for (int i = 0; i < n; i++) if (int l = len[i]) { uint32_t c = next[l]++, r = 0; for (int b = 0; b < l; b++) r |= (c >> b & 1) << (l-1-b); for (size_t k = r; k < T.t.size(); k += (size_t)1 << l) T.t[k] = (uint16_t)(i << 4 | l); } }
    int symbol(const Table &T) { if (nb < 15) fill(); uint16_t e = T.t[bits & ((1u << T.max)-1)]; int l = e & 15; if (!l) bad(); bits >>= l; nb -= l; return e >> 4; }
    void flush(bool end) { if (op > sent) out(o.data()+sent, op-sent); sent = op; if (!end) { memmove(o.data(), o.data()+op-BACK, BACK); op = sent = BACK; } }
    void room() { if (op+258 > FULL) flush(false); }
public:
    Inflate(const std::function<size_t(char*, size_t)> &i, const std::function<void(const char*, size_t)> &s) : in(i), out(s), ib(1<<18), o(FULL) {}
    void run() {
        static const uint16_t LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
        static const uint8_t LX[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, DX[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13}, OR[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
        Table L, D; bool last; uint64_t made = 0;
        do { last = take(1); uint32_t kind = take(2);
            if (kind == 0) { take(nb & 7); uint32_t n = take(16), m = take(16); if (n != (~m & 0xffff)) bad(); made += n; while (n--) { room(); o[op++] = (char)take(8); } if (past*8 > nb) bad(); continue; }
            if (kind == 3) bad();
            uint8_t len[320] = {}; int nl = 288, nd = 30;
            if (kind == 1) { for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; memset(len+288, 5, 30); }
            else { nl = (int)take(5)+257; nd = (int)take(5)+1; int nc = (int)take(4)+4; uint8_t cl[19] = {}; for (int i = 0; i < nc; i++) cl[OR[i]] = (uint8_t)take(3); Table C; build(C, cl, 19);
                for (int i = 0; i < nl+nd;) { int s = symbol(C); if (s < 16) { len[i++] = (uint8_t)s; continue; } if (s == 16 && !i) bad(); uint8_t v = s == 16 ? len[i-1] : 0; int n = s == 16 ? 3+(int)take(2) : s == 17 ? 3+(int)take(3) : 11+(int)take(7); if (i+n > nl+nd) bad(); while (n--) len[i++] = v; } }
            build(L, len, nl); build(D, len+nl, nd);
            for (;;) { room(); int s = symbol(L); if (s < 256) { o[op++] = (char)s; made++; continue; } if (s == 256) break; if ((s -= 257) > 28) bad(); int n = LB[s]+(int)take(LX[s]), d = symbol(D); if (d > 29) bad(); size_t far = DB[d]+take(DX[d]); if (far > made) bad(); made += (uint64_t)n; for (; n--; op++) o[op] = o[op-far]; }
            if (past*8 > nb) bad();
        } while (!last);
        flush(true); } };
