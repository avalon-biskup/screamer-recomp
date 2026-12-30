// DOS program -> C: tools/recomp.py once more, for computers without Python. Its output is the same byte for byte
// (tests/convert_test.sh), so a change belongs in both. What it does and why is told in tools/recomp.py.
#include "translate.h"
#include <algorithm>
#include <capstone/capstone.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>
using namespace std;
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
static const u32 BIAS = 0x400000;

static string hx(u64 v) { char t[24]; snprintf(t, sizeof t, "0x%llx", (unsigned long long)v); return t; }
static string h(u64 v) { return hx(v).substr(2); }
static string n(long long v) { return to_string(v); }
static bool starts(const string &s, const char *p) { return !s.compare(0, strlen(p), p); }
static bool in(const string &s, initializer_list<const char *> l) { for (auto x : l) if (s == x) return true; return false; }

// ---- LE loader (tools/le.py)
struct Obj { u32 base, size, flags, pi, pc; bool code; string mem; };
struct LE {
    vector<Obj> objs; u32 entry, esp; const string &d;
    unordered_map<u32, u32> fix; vector<u32> order;      // source address -> target address, and the order in which they came
    u32 at(size_t o, int k) const { if (o + k > d.size()) throw Bad("the program is cut short"); u32 v = 0; memcpy(&v, d.data() + o, k); return v; }
    u32 w(size_t o) const { return at(o, 2); }
    u32 l(size_t o) const { return at(o, 4); }
    static void put(Obj &o, int q, u32 v, int k) { for (int j = 0; j < k; j++) if (q + j >= 0 && q + j < (int)o.mem.size()) o.mem[q + j] = (char)(v >> 8 * j); }
    LE(const string &data) : d(data) {
        size_t s = l(0x3c); if (s + 2 > d.size() || d.compare(s, 2, "LE")) s = d.find(string("LE\0\0", 4));
        if (s == string::npos || !s) throw Bad("no LE header");
        u32 np = l(s+20), ps = l(s+40), lp = l(s+44), no = l(s+68); size_t oo = s+l(s+64), pm = s+l(s+72), fpt = s+l(s+0x68), frt = s+l(s+0x6c), dp = l(s+0x80);
        if (ps != 4096 || no > 64 || np > 65536) throw Bad("odd LE header");
        for (u32 i = 0; i < no; i++) {
            u32 vs = l(oo+24*i), ba = l(oo+24*i+4), fl = l(oo+24*i+8), pi = l(oo+24*i+12), pc = l(oo+24*i+16);
            if (vs > 0x2000000 || pc > 0x2000) throw Bad("odd LE object");
            objs.push_back({ba+BIAS, vs, fl, pi, pc, (fl & 4) != 0, string(max((vs+ps-1)/ps*ps, pc*ps), '\0')});
        }
        auto obj = [&](u32 k) -> Obj & { if (!k || k > objs.size()) throw Bad("odd LE object number"); return objs[k-1]; };
        entry = obj(l(s+24)).base+l(s+28); esp = obj(l(s+32)).base+l(s+36);
        for (auto &o : objs) for (u32 k = 0; k < o.pc; k++) {
            size_t q = pm+4*(size_t)(o.pi-1+k); u32 num = at(q, 1) << 16 | at(q+1, 1) << 8 | at(q+2, 1);
            if (num) { u32 len = num == np ? lp : ps; size_t from = dp+(size_t)(num-1)*ps; if (from+len > d.size()) throw Bad("the program is cut short"); memcpy(&o.mem[k*ps], &d[from], len); }
        }
        for (auto &o : objs) for (u32 k = 0; k < o.pc; k++) {
            u32 pg = o.pi-1+k; size_t p = frt+l(fpt+4*pg), e = frt+l(fpt+4*pg+4);
            while (p < e) {
                u32 t = at(p, 1), f = at(p+1, 1), cnt = 0, ob, off = 0, ty = t & 15; p += 2; vector<int> srcs;
                if (t & 0x20) cnt = at(p++, 1); else { srcs.push_back((int16_t)w(p)); p += 2; }
                if (f & 3) throw Bad("import fixup");
                if (f & 0x40) { ob = w(p); p += 2; } else ob = at(p++, 1);
                if (ty != 2) { if (f & 0x10) { off = l(p); p += 4; } else { off = w(p); p += 2; } }
                for (u32 i = 0; i < cnt; i++) { srcs.push_back((int16_t)w(p)); p += 2; }
                for (int so : srcs) {
                    u32 a = o.base+k*ps+so, ta = obj(ob).base+off; int q = (int)(k*ps)+so;
                    if (ty == 7 || ty == 6) { if (!fix.count(a)) order.push_back(a); fix[a] = ta; put(o, q, ta, 4); }
                    else if (ty == 8) put(o, q, ta-a-4, 4);
                    else if (ty == 5 || ty == 3) put(o, q, off & 0xffff, 2);
                    else if (ty != 2) throw Bad("fixup type");
                }
            }
        }
    }
    const Obj *obj_of(u32 a) const { for (auto &o : objs) if (o.base <= a && a < o.base+o.size) return &o; return nullptr; }
    bool is_code(u32 a) const { auto o = obj_of(a); return o && o->code; }
    string read(u32 a, size_t k) const { auto o = obj_of(a); return o && a-o->base < o->mem.size() ? o->mem.substr(a-o->base, k) : ""; }
};

// ---- instructions
struct Ins { u32 address, size; string m, ops; string bytes; bool jump; cs_x86 x; };
struct Unimpl {};
typedef unsigned Fl;                    // sets of flags
enum : Fl { fC = 1, fZ = 2, fS = 4, fO = 8, fP = 16, ALL = 31, NONE = 0 };

static const char *const U_[] = {"", "u8", "u16", "", "u32", "", "", "", "u64"}, *const S_[] = {"", "s8", "s16", "", "s32", "", "", "", "s64"};
static string U(int s) { if (s < 0 || s > 8 || !*U_[s]) throw Unimpl(); return U_[s]; }
static string S(int s) { if (s < 0 || s > 8 || !*S_[s]) throw Unimpl(); return S_[s]; }
struct RegN { int k, sz, h; };
static const map<string, RegN> &RN() {
    static const map<string, RegN> r = [] { map<string, RegN> r; const char *a[] = {"eax","ecx","edx","ebx","esp","ebp","esi","edi"}, *b[] = {"al","cl","dl","bl","ah","ch","dh","bh"};
        for (int k = 0; k < 8; k++) { r[a[k]] = {k, 4, 0}; r[a[k]+1] = {k, 2, 0}; r[b[k]] = {k&3, 1, k>>2}; } return r; }();
    return r; }
static int SEG(const string &s) { static const char *t[] = {"es","cs","ss","ds","fs","gs"}; for (int i = 0; i < 6; i++) if (s == t[i]) return i; return -1; }
struct Cond { string c; Fl f; };
static const map<string, Cond> &CC() {
    static const map<string, Cond> r = [] { map<string, Cond> r = {{"o",{"c.of",fO}},{"b",{"c.cf",fC}},{"e",{"c.zf",fZ}},{"be",{"(c.cf|c.zf)",fC|fZ}},{"s",{"c.sf",fS}},{"p",{"PAR(c.pr)",fP}},{"l",{"(c.sf!=c.of)",fS|fO}},{"le",{"(c.zf|(c.sf!=c.of))",fZ|fS|fO}}};
        const char *no[][2] = {{"no","o"},{"ae","b"},{"ne","e"},{"a","be"},{"ns","s"},{"np","p"},{"ge","l"},{"g","le"}}; for (auto &x : no) r[x[0]] = {"!"+r[x[1]].c, r[x[1]].f}; return r; }();
    return r; }

struct Translator {
    LE L; const Game &G; csh cs; cs_insn *buf;
    unordered_map<u32, Ins*> cache; vector<unique_ptr<Ins>> store;
    map<u32, string> HOOKS; map<u32, Patch> PATCHES; unordered_set<u32> HOT;
    unordered_map<u32, vector<u32>> tables; unordered_set<u32> slots, seen; set<u32> entries;
    map<u32, u32> patched;      // instruction -> its overwritten bytes, one bit each

    Translator(const string &exe, const Game &g) : L(exe), G(g) {
        if (cs_open(CS_ARCH_X86, CS_MODE_32, &cs)) throw Bad("no disassembler"); cs_option(cs, CS_OPT_DETAIL, CS_OPT_ON); buf = cs_malloc(cs);
        for (auto &x : g.hooks) HOOKS[x.first+BIAS] = x.second;
        for (auto &x : g.patches) PATCHES[x.first+BIAS] = x.second;
        for (u32 a : g.hot) HOT.insert(a+BIAS); }
    ~Translator() { cs_free(buf, 1); cs_close(&cs); }

    Ins *dec(u32 a) {
        auto f = cache.find(a); if (f != cache.end()) return f->second;
        Ins *r = nullptr;
        if (L.is_code(a)) {
            string b = L.read(a, 16); const u8 *p = (const u8*)b.data(); size_t k = b.size(); u64 at = a;
            if (cs_disasm_iter(cs, &p, &k, &at, buf)) {
                store.emplace_back(r = new Ins{a, buf->size, buf->mnemonic, buf->op_str, string((const char*)buf->bytes, buf->size), false, buf->detail->x86});
                for (int i = 0; i < buf->detail->groups_count; i++) if (buf->detail->groups[i] == CS_GRP_JUMP) r->jump = true;
            }
        }
        return cache[a] = r; }
    static u32 imm(const cs_x86_op &o) { return (u32)o.imm; }
    const vector<u32> &table_of(const Ins &i) {
        static const vector<u32> none; const auto &o = i.x.operands[0]; bool j = i.m.size() >= 3 && !i.m.compare(i.m.size()-3, 3, "jmp"); u32 t0 = (u32)o.mem.disp;
        if (!i.x.op_count || o.type != X86_OP_MEM || !((o.mem.index && o.mem.scale == 4) || (j && o.mem.base && L.is_code(t0)))) return none;
        if (!tables.count(t0)) {
            vector<u32> r; tables[t0];
            for (u32 t = t0;; t += 4) { auto f = L.fix.find(t); if (f == L.fix.end() || !L.is_code(f->second) || (t != t0 && tables.count(t))) break; r.push_back(f->second); if (L.is_code(t) || j) slots.insert(t); }
            tables[t0] = r;
        }
        return tables[t0]; }
    static bool ISC(const Ins &i) { return i.m == "call" || i.m == "notrack call"; }
    static bool enders(const Ins &i) { return in(i.m, {"jmp","notrack jmp","ljmp","ret","retf","iretd","iret"}); }
    static bool is_loop(const Ins &i) { return in(i.m, {"loop","loope","loopne"}); }
    static const cs_x86_op &op0(const Ins &i) { return i.x.operands[0]; }

    // ---- pass 1: discover everything
    void discover(u32 start) {
        vector<u32> st = {start};
        while (!st.empty()) {
            u32 a = st.back(); st.pop_back();
            while (!seen.count(a)) {
                Ins *p = dec(a); if (!p) break; Ins &i = *p; seen.insert(a);
                if (ISC(i)) {
                    if (op0(i).type == X86_OP_IMM) { entries.insert(imm(op0(i))); st.push_back(imm(op0(i))); }
                    else for (u32 t : table_of(i)) { entries.insert(t); st.push_back(t); }
                } else if (i.jump || is_loop(i)) {
                    if (op0(i).type == X86_OP_IMM) st.push_back(imm(op0(i)));
                    else for (u32 t : table_of(i)) st.push_back(t);
                } else for (int k = 0; k < i.x.op_count; k++) {
                    auto &o = i.x.operands[k]; if (o.type != X86_OP_IMM) continue; u32 v = imm(o); bool any = false;
                    for (u32 q = a; q < a+i.size; q++) { auto f = L.fix.find(q); if (f != L.fix.end() && f->second == v) any = true; }
                    if (any && L.is_code(v) && !L.fix.count(v) && plausible(v)) { entries.insert(v); st.push_back(v); }
                }
                if (enders(i)) break;
                a += i.size;
            }
        } }
    bool plausible(u32 a) {
        for (int k = 0; k < 400; k++) {
            string b = L.read(a, 2); if (b == string(2, '\0') || b == "\xff\xff") return false;
            Ins *i = dec(a); if (!i) return false;
            size_t sp = i->m.rfind(' '); string m = sp == string::npos ? i->m : i->m.substr(sp+1);
            if (in(m, {"arpl","bound","into","aaa","aas","daa","das","aam","aad","salc","insb","insd","outsb","outsd","les","lds","lcall","ljmp","in","out","hlt","iretd","retf"})) return false;
            if (i->m == "ret" || i->m == "jmp") return true;
            a += i->size;
        }
        return true; }
    void add(u32 e) { entries.insert(e); discover(e); }
    void find_all() {
        add(L.entry); for (u32 e : G.entries) add(e+BIAS);
        vector<pair<u32, u32>> fx(L.fix.begin(), L.fix.end()); sort(fx.begin(), fx.end());
        for (int r = 0; r < 3; r++) for (auto &x : fx) if (!L.is_code(x.first) && L.is_code(x.second) && !slots.count(x.first) && plausible(x.second)) add(x.second);
        for (;;) {
            unordered_set<u32> inside; for (u32 a : seen) for (u32 k = 0; k < cache[a]->size; k++) inside.insert(a+k);
            vector<u32> fresh;
            for (u32 a : L.order) { u32 t = L.fix[a]; if (L.is_code(a) && !inside.count(a) && !slots.count(a) && L.is_code(t) && !inside.count(t) && (L.fix.count(a+4) || L.fix.count(a-4)) && plausible(t)) fresh.push_back(t); }
            if (fresh.empty()) break;
            for (u32 t : fresh) add(t);
            bool all = true; for (u32 t : fresh) if (seen.count(t)) all = false;
            if (all) break;
        }
        for (auto e = entries.begin(); e != entries.end();) if (L.is_code(*e) && dec(*e)) ++e; else e = entries.erase(e); }
    // ---- self-modifying code
    vector<u32> code;       // all instructions, sorted
    void find_patched() {
        unordered_map<u32, u32> owner; code.assign(seen.begin(), seen.end()); sort(code.begin(), code.end());
        // (an instruction can begin inside another one; which of them owns a byte matters only when it is overwritten)
        for (u32 a : code) for (u32 k = 0; k < cache[a]->size; k++) owner.emplace(a+k, a);
        for (u32 a : code) {
            const Ins &i = *cache[a]; const string &m = i.m;
            if (!i.x.op_count || in(m, {"cmp","test","push","call","jmp"}) || (m[0] == 'f' && !starts(m, "fst") && !starts(m, "fist") && !starts(m, "fnst"))) continue;
            auto &o = op0(i); if (o.type != X86_OP_MEM) continue;
            for (u32 q = (u32)o.mem.disp, e = q+o.size; q != e; q++) { auto f = owner.find(q); if (f != owner.end()) patched[f->second] |= 1u << (q-f->second); }
        } }
    bool dyn(const Ins &i, int off, int k) const { if (!off) return false; auto f = patched.find(i.address); return f != patched.end() && f->second >> off & ((1u << k)-1); }
    bool is_patched(const Ins &i) const { return patched.count(i.address) != 0; }
    bool covered(const Ins &i) { auto &e = i.x.encoding; u32 ok = 0; if (e.disp_offset) ok |= ((1u << e.disp_size)-1) << e.disp_offset; if (e.imm_offset) ok |= ((1u << e.imm_size)-1) << e.imm_offset; return !(patched[i.address] & ~ok); }

    // ---- operand helpers
    string rname(unsigned r) const { const char *s = cs_reg_name(cs, r); return s ? s : ""; }
    string rn(const cs_x86_op &o) const { return rname(o.reg); }
    static bool FAR_(const Ins &i) { size_t k = 0; while (k < i.bytes.size() && strchr("\x26\x2e\x36\x3e\x64\x65\x66\x67", i.bytes[k])) k++; if (k+1 >= i.bytes.size()) return false; int r = (u8)i.bytes[k+1] >> 3 & 7; return (u8)i.bytes[k] == 0xff && (r == 3 || r == 5); }
    string ea(const Ins &i, const cs_x86_op &o) {
        auto &m = o.mem; vector<string> p; string sg = m.segment ? rname(m.segment) : ""; bool dyn_ds = false;
        for (auto &x : G.ds_dyn) if (x.first+BIAS <= i.address && i.address < x.second+BIAS) dyn_ds = true;
        if (sg == "es" || sg == "fs" || sg == "gs") p.push_back("c.sb["+n(SEG(sg))+"]");
        else if (dyn_ds && sg != "cs" && !(m.base && in(rname(m.base), {"esp","ebp"}))) p.push_back("c.sb[3]");
        for (int q = 0; q < 2; q++) if (unsigned r = q ? m.index : m.base) {
            int s = q ? m.scale : 1; auto f = RN().find(rname(r)); if (f == RN().end() || f->second.sz != 4) throw Unimpl();
            p.push_back("c.r["+n(f->second.k)+"]"+(s > 1 ? "*"+n(s)+"u" : "")); }
        auto &e = i.x.encoding;
        if (dyn(i, e.disp_offset, e.disp_size)) p.push_back(e.disp_size == 4 ? "r32("+hx(i.address+e.disp_offset)+"u)" : "(u32)(s8)r8("+hx(i.address+e.disp_offset)+"u)");
        else if (m.disp || p.empty()) p.push_back(hx((u32)m.disp)+"u");
        string s = "(u32)("; for (size_t k = 0; k < p.size(); k++) s += (k ? "+" : "")+p[k]; return s+")"; }
    static string rreg(const string &r) {
        if (SEG(r) >= 0) return "c.seg["+n(SEG(r))+"]";
        auto f = RN().find(r); if (f == RN().end()) throw Unimpl(); auto [k, sz, hi] = f->second; string x = "c.r["+n(k)+"]";
        return sz == 4 ? x : sz == 2 ? "(u16)"+x : hi ? "(u8)("+x+">>8)" : "(u8)"+x; }
    static string wreg(const string &r, const string &v) {
        if (SEG(r) >= 0) return "setseg("+n(SEG(r))+","+v+");";
        auto f = RN().find(r); if (f == RN().end()) throw Unimpl(); auto [k, sz, hi] = f->second;
        return sz == 4 ? "c.r["+n(k)+"]="+v+";" : (sz == 2 ? "W16(" : hi ? "WH(" : "WL(")+n(k)+","+v+");"; }
    string rd(const Ins &i, const cs_x86_op &o, int sz = 0) {
        if (!sz) sz = o.size; auto &e = i.x.encoding;
        if (o.type == X86_OP_REG) return rreg(rn(o));
        if (o.type == X86_OP_IMM && dyn(i, e.imm_offset, e.imm_size)) { string at = hx(i.address+e.imm_offset)+"u"; return e.imm_size == 1 ? "("+U(sz)+")(s8)r8("+at+")" : "("+U(sz)+")r"+n(e.imm_size*8)+"("+at+")"; }
        if (o.type == X86_OP_IMM) return hx((u64)o.imm & (sz >= 8 ? ~0ull : (1ull << 8*sz)-1))+"u";
        return "r"+n(sz*8)+"("+ea(i, o)+")"; }
    string wr(const Ins &i, const cs_x86_op &o, const string &v) { if (o.type == X86_OP_REG) return wreg(rn(o), v); return "w"+n(o.size*8)+"("+ea(i, o)+","+v+");"; }

    struct RW { Fl r, k; };
    RW flagrw(const Ins &i) {
        const string &m = i.m; bool sh = in(m, {"shl","sal","shr","sar"});
        if (is_patched(i) && (!covered(i) || sh)) return {ALL, NONE};
        if (in(m, {"add","sub","cmp","neg","and","or","xor","test"})) return {NONE, ALL};
        if (m == "adc" || m == "sbb") return {fC, ALL};
        if (m == "inc" || m == "dec") return {NONE, fZ|fS|fO|fP};
        if (sh) { int k = i.x.op_count > 1 && i.x.operands[1].type == X86_OP_IMM ? (int)(i.x.operands[1].imm & 31) : i.x.op_count == 1; return k ? RW{NONE, ALL} : RW{ALL, NONE}; }
        if (m == "imul" || m == "mul") return {NONE, fC|fO};
        if (m == "clc" || m == "stc") return {NONE, fC};
        if (m == "cmc") return {fC, NONE};
        if (m[0] == 'j' && !in(m, {"jmp","jecxz","jcxz"})) { auto f = CC().find(m.substr(1)); if (f != CC().end()) return {f->second.f, NONE}; }
        if (starts(m, "set")) { auto f = CC().find(m.substr(3)); if (f != CC().end()) return {f->second.f, NONE}; }
        if (in(m, {"mov","lea","push","pop","movzx","movsx","xchg","not","cwde","cdq","cbw","cwd","nop","jmp","leave","enter","cld","std","cli","movsd","movsb","movsw","stosd","stosb","stosw","lodsb","rep movsd","rep movsb","rep movsw","rep stosd","in","out","pushal","popal","pushaw","popaw","jecxz","div","idiv"}) || (m[0] == 'f' && m != "fcomi")) return {NONE, NONE};
        return {ALL, NONE}; }
    static string setf(Fl live, int sz, const string &C, const string &O) {
        string s, t = U(sz); int b = sz*8-1;
        if (live & fC && !C.empty()) s += "c.cf="+C+";";
        if (live & fO && !O.empty()) s += "c.of="+O+";";
        if (live & fZ) s += "c.zf=("+t+")r==0;";
        if (live & fS) s += "c.sf=("+t+")r>>"+n(b)+";";
        if (live & fP) s += "c.pr=(u8)r;";
        return s; }

    // ---- x87 by raw opcode
    static string fa(const string &op, const string &a, const string &b) { return op[0] == 'r' ? b+op[1]+a : a+op+b; }
    string x87(const Ins &i) {
        static const char *ARI[] = {"+","*","","","-","r-","/","r/"}; const string &B = i.bytes; size_t k = 0;
        while (k < B.size() && strchr("\x66\x67\x26\x2e\x36\x3e\x64\x65\x9b\xf2\xf3", B[k])) k++;
        if (k+1 >= B.size()) throw Unimpl();
        int o = (u8)B[k], mr = (u8)B[k+1], g = mr >> 3 & 7; string ST = "ST("+n(mr & 7)+")";
        if (mr < 0xc0) {
            string A = ea(i, i.x.operands[0]);
            if (o == 0xd8 || o == 0xda || o == 0xdc || o == 0xde) {
                string v = o == 0xd8 ? "rf32("+A+")" : o == 0xda ? "(double)(s32)r32("+A+")" : o == 0xdc ? "rf64("+A+")" : "(double)(s16)r16("+A+")";
                if (g == 2 || g == 3) return "fcom(ST(0),"+v+");"+(g == 3 ? "FPOP();" : "");
                return "{double v="+v+";ST(0)="+fa(ARI[g], "ST(0)", "v")+";}"; }
            switch (o << 4 | g) {
                case 0xd90: return "fpush(rf32("+A+"));";
                case 0xd92: return "wf32("+A+",ST(0));";
                case 0xd93: return "wf32("+A+",ST(0));FPOP();";
                case 0xd95: return "c.fcw=r16("+A+");";
                case 0xd97: return "w16("+A+",c.fcw);";
                case 0xd94: return "fldenv("+A+");";
                case 0xd96: return "fstenv("+A+");";
                case 0xdb0: return "fpush((double)(s32)r32("+A+"));";
                case 0xdb2: return "w32("+A+",(u32)f2i32(ST(0)));";
                case 0xdb3: return "w32("+A+",(u32)f2i32(ST(0)));FPOP();";
                case 0xdb5: return "fpush(rf80("+A+"));";
                case 0xdb7: return "wf80("+A+",ST(0));FPOP();";
                case 0xdd0: return "fpush(rf64("+A+"));";
                case 0xdd2: return "wf64("+A+",ST(0));";
                case 0xdd3: return "wf64("+A+",ST(0));FPOP();";
                case 0xdd4: return "frstor("+A+");";
                case 0xdd6: return "fsave("+A+");";
                case 0xdd7: return "w16("+A+",fsw());";
                case 0xdf0: return "fpush((double)(s16)r16("+A+"));";
                case 0xdf2: return "w16("+A+",(u16)f2i32(ST(0)));";
                case 0xdf3: return "w16("+A+",(u16)f2i32(ST(0)));FPOP();";
                case 0xdf5: return "fpush((double)(s64)r64("+A+"));";
                case 0xdf7: return "w64("+A+",(u64)f2i64(ST(0)));FPOP();";
            }
            throw Unimpl(); }
        if (o == 0xd8) { if (g == 2 || g == 3) return "fcom(ST(0),"+ST+");"+(g == 3 ? "FPOP();" : ""); return "ST(0)="+fa(ARI[g], "ST(0)", ST)+";"; }
        if ((o == 0xdc || o == 0xde) && g != 2 && g != 3) { static const char *op[] = {"+","*","","","r-","-","r/","/"}; return ST+"="+fa(op[g], ST, "ST(0)")+";"+(o == 0xde ? "FPOP();" : ""); }
        if ((o == 0xde && mr == 0xd9) || (o == 0xda && mr == 0xe9)) return "fcom(ST(0),ST(1));FPOP();FPOP();";
        if (o == 0xdd) { if (g == 0) return ""; if (g == 2 || g == 3) return ST+"=ST(0);"+(g == 3 ? "FPOP();" : ""); if (g == 4 || g == 5) return "fcom(ST(0),"+ST+");"+(g == 5 ? "FPOP();" : ""); }
        if (o == 0xdf && mr == 0xe0) return "W16(0,fsw());";
        if (o == 0xdb && mr == 0xe2) return "";
        if (o == 0xdb && mr == 0xe3) return "fninit();";
        if (o == 0xd9) {
            if (g == 0) return "{double v="+ST+";fpush(v);}";
            if (g == 1) return "{double v="+ST+";"+ST+"=ST(0);ST(0)=v;}";
            switch (mr) {
                case 0xd0: return "";
                case 0xe0: return "ST(0)=-ST(0);";
                case 0xe1: return "ST(0)=fabs(ST(0));";
                case 0xe4: return "fcom(ST(0),0.0);";
                case 0xe5: return "fxam();";
                case 0xe8: return "fpush(1.0);";
                case 0xe9: return "fpush(3.3219280948873623);";
                case 0xea: return "fpush(1.4426950408889634);";
                case 0xeb: return "fpush(3.141592653589793);";
                case 0xec: return "fpush(0.3010299956639812);";
                case 0xed: return "fpush(0.6931471805599453);";
                case 0xee: return "fpush(0.0);";
                case 0xf0: return "ST(0)=exp2(ST(0))-1.0;";
                case 0xf1: return "ST(1)=ST(1)*log2(ST(0));FPOP();";
                case 0xf2: return "ST(0)=tan(ST(0));fpush(1.0);";
                case 0xf3: return "ST(1)=atan2(ST(1),ST(0));FPOP();";
                case 0xf5: return "ST(0)=remainder(ST(0),ST(1));c.fc&=~4;";
                case 0xf6: return "c.top=(c.top-1)&7;";
                case 0xf7: return "c.top=(c.top+1)&7;";
                case 0xf8: return "fprem();";
                case 0xfa: return "ST(0)=sqrt(ST(0));";
                case 0xfb: return "{double v=ST(0);ST(0)=sin(v);fpush(cos(v));}";
                case 0xfc: return "ST(0)=fround(ST(0));";
                case 0xfd: return "ST(0)=ldexp(ST(0),(int)ST(1));";
                case 0xfe: return "ST(0)=sin(ST(0));";
                case 0xff: return "ST(0)=cos(ST(0));";
            } }
        throw Unimpl(); }

    static string PUSH(const string &v) { return "{u32 t="+v+";c.r[4]-=4;w32(c.r[4],t);}"; }
    static string PUSH16(const string &v) { return "{u16 t="+v+";c.r[4]-=2;w16(c.r[4],t);}"; }
    string emit(const Ins &i, Fl live) {
        const string &m = i.m; const cs_x86_op *o = i.x.operands; int k = i.x.op_count, sz = k ? o[0].size : 4;
        if (in(m, {"wait","nop","fnop","fwait"})) return "";
        if (m[0] == 'f') return x87(i);
        size_t sp = m.rfind(' '); string base = sp == string::npos ? m : m.substr(sp+1), bb = base.substr(0, base.size()-1); char e = base.back();
        if (in(bb, {"movs","stos","lods","scas","cmps"}) && (e == 'b' || e == 'w' || e == 'd')) {
            int rep = 0; for (size_t q = 0; q+1 < i.bytes.size() && !rep; q++) rep = (u8)i.bytes[q] == 0xf3 ? 1 : (u8)i.bytes[q] == 0xf2 ? 2 : 0;
            return "str_"+bb+"("+(e == 'b' ? "1" : e == 'w' ? "2" : "4")+","+n(rep)+");"; }
        auto isreg = [&](int q) { return q < k && o[q].type == X86_OP_REG; }; auto ismem = [&](int q) { return q < k && o[q].type == X86_OP_MEM; };
        auto seg = [&](int q) { return isreg(q) ? SEG(rn(o[q])) : -1; };
        if (m == "mov") {
            if (seg(0) >= 0) return wreg(rn(o[0]), "(u16)"+rd(i, o[1]));
            if (seg(1) >= 0 && ismem(0)) return "w16("+ea(i, o[0])+",c.seg["+n(seg(1))+"]);";
            if ((isreg(0) && RN().count(rn(o[0]))) || ismem(0)) return wr(i, o[0], rd(i, o[1]));
            throw Unimpl(); }
        if (m == "lea") return wr(i, o[0], (sz == 2 ? "(u16)" : "")+ea(i, o[1]));
        if (m == "movzx") return wr(i, o[0], rd(i, o[1]));
        if (m == "movsx") return wr(i, o[0], "("+U(sz)+")("+S(sz)+")("+S(o[1].size)+")"+rd(i, o[1]));
        int b = sz*8-1; string bs = n(b), b1 = n(b+1);
        if (in(m, {"add","sub","cmp","adc","sbb"})) {
            string t = U(sz), A = rd(i, o[0]), B = rd(i, o[1], sz), s = "{"+t+" a="+A+",b="+B+";", oa = "(("+t+")((a^r)&(b^r)))>>"+bs, os = "(("+t+")((a^b)&(a^r)))>>"+bs;
            if (m == "add") s += t+" r=a+b;"+setf(live, sz, "r<a", oa);
            else if (m == "sub" || m == "cmp") s += t+" r=a-b;"+setf(live, sz, "a<b", os);
            else if (m == "adc") s += "u64 q=(u64)a+b+c.cf;"+t+" r=("+t+")q;"+setf(live, sz, "(q>>"+b1+")&1", oa);
            else s += "u64 q=(u64)a-b-c.cf;"+t+" r=("+t+")q;"+setf(live, sz, "(q>>"+b1+")&1", os);
            if (m != "cmp") s += wr(i, o[0], "r");
            return s+"}"; }
        if (in(m, {"and","or","xor","test"})) {
            if (m == "xor" && isreg(0) && isreg(1) && o[0].reg == o[1].reg) return "{u32 r=0;"+setf(live, sz, "0", "0")+wr(i, o[0], "r")+"}";
            string s = "{"+U(sz)+" r="+rd(i, o[0])+(m == "or" ? "|" : m == "xor" ? "^" : "&")+rd(i, o[1], sz)+";"+setf(live, sz, "0", "0");
            if (m != "test") s += wr(i, o[0], "r");
            return s+"}"; }
        if (m == "inc" || m == "dec") { bool inc = m == "inc"; string t = U(sz); return "{"+t+" a="+rd(i, o[0])+",r=a"+(inc ? "+" : "-")+"1;"+setf(live, sz, "", string(inc ? "r" : "a")+"==("+t+")(1u<<"+bs+")")+wr(i, o[0], "r")+"}"; }
        if (m == "neg") { string t = U(sz); return "{"+t+" a="+rd(i, o[0])+",r=-a;"+setf(live, sz, "a!=0", "a==("+t+")(1u<<"+bs+")")+wr(i, o[0], "r")+"}"; }
        if (m == "not") return wr(i, o[0], "("+U(sz)+")~"+rd(i, o[0]));
        if (in(m, {"shl","sal","shr","sar"})) {
            string t = U(sz), cnt = k > 1 ? rd(i, o[1], 1) : "1u", s = "{"+t+" a="+rd(i, o[0])+";u32 n=("+cnt+")&31;if(n){";
            if (m == "shl" || m == "sal") s += "u64 q=(u64)a<<n;"+t+" r=("+t+")q;"+setf(live, sz, "(q>>"+b1+")&1", "((r>>"+bs+")^(q>>"+b1+"))&1");
            else if (m == "shr") s += t+" r=(u64)a>>n;"+setf(live, sz, "((u64)a>>(n-1))&1", "a>>"+bs);
            else s += t+" r=("+t+")((s64)("+S(sz)+")a>>n);"+setf(live, sz, "((s64)("+S(sz)+")a>>(n-1))&1", "0");
            return s+wr(i, o[0], "r")+"}}"; }
        if (in(m, {"rol","ror","rcl","rcr"})) return "{"+U(sz)+" r="+m+n(sz*8)+"("+rd(i, o[0])+",("+(k > 1 ? rd(i, o[1], 1) : "1u")+")&31);"+wr(i, o[0], "r")+"}";
        if ((m == "shld" || m == "shrd") && sz == 4) return "{u32 r="+m+"32("+rd(i, o[0])+","+rd(i, o[1])+",("+rd(i, o[2], 1)+")&31);"+wr(i, o[0], "r")+"}";
        if (m == "imul" && k > 1) {
            auto &x = o[k == 2 ? 0 : 1], &y = o[k == 2 ? 1 : 2]; string t = U(sz), s = "{s64 q=(s64)("+S(sz)+")"+rd(i, x)+"*(s64)("+S(sz)+")"+rd(i, y, sz)+";"+t+" r=("+t+")q;";
            if (live & (fC|fO)) s += "c.cf=c.of=q!=(s64)("+S(sz)+")r;";
            return s+wr(i, o[0], "r")+"}"; }
        if (in(m, {"mul","imul","div","idiv"})) return m+n(sz*8)+"("+rd(i, o[0])+(m == "div" || m == "idiv" ? ","+hx(i.address) : "")+");";
        if (m == "xchg") { string s = "{"+U(sz)+" x="+rd(i, o[0])+",y="+rd(i, o[1])+";"; return s+(ismem(0) || !ismem(1) ? wr(i, o[0], "y")+wr(i, o[1], "x") : wr(i, o[1], "x")+wr(i, o[0], "y"))+"}"; }
        if (m == "push") { if (seg(0) >= 0) return PUSH(rd(i, o[0])); return sz == 4 || o[0].type == X86_OP_IMM ? PUSH(rd(i, o[0], 4)) : PUSH16(rd(i, o[0])); }
        if (m == "pop") { if (seg(0) >= 0) return "{u16 t=r16(c.r[4]);c.r[4]+=4;"+wreg(rn(o[0]), "t")+"}"; return "{"+U(sz)+" t=r"+n(sz*8)+"(c.r[4]);c.r[4]+="+n(sz)+";"+wr(i, o[0], "t")+"}"; }
        if (m == "pushaw") return "{u32 s=c.r[4];for(int k=0;k<8;k++){c.r[4]-=2;w16(c.r[4],(u16)(k==4?s:c.r[k]));}}";
        if (m == "popaw") return "{for(int k=7;k>=0;k--){if(k!=4)c.r[k]=(c.r[k]&0xffff0000u)|r16(c.r[4]);c.r[4]+=2;}}";
        if (m == "pushal") return "{u32 s=c.r[4];for(int k=0;k<8;k++){c.r[4]-=4;w32(c.r[4],k==4?s:c.r[k]);}}";
        if (m == "popal") return "{for(int k=7;k>=0;k--){if(k!=4)c.r[k]=r32(c.r[4]);c.r[4]+=4;}}";
        if (m == "pushfd") return PUSH("getfl()");
        if (m == "pushf") return PUSH16("(u16)getfl()");
        if (m == "popfd") return "{u32 t=r32(c.r[4]);c.r[4]+=4;setfl(t);}POLL_IF();";
        if (m == "popf") return "{u32 t=r16(c.r[4]);c.r[4]+=2;setfl(t);}POLL_IF();";
        if (m == "cwde") return "c.r[0]=(u32)(s32)(s16)c.r[0];";
        if (m == "cbw") return "W16(0,(u16)(s16)(s8)c.r[0]);";
        if (m == "cdq") return "c.r[2]=(u32)((s32)c.r[0]>>31);";
        if (m == "cwd") return "W16(2,(s16)c.r[0]<0?0xffff:0);";
        if (m == "leave") return "c.r[4]=c.r[5];c.r[5]=r32(c.r[4]);c.r[4]+=4;";
        if (m == "enter") { if (o[1].imm) throw Unimpl(); return "c.r[4]-=4;w32(c.r[4],c.r[5]);c.r[5]=c.r[4];c.r[4]-="+n(o[0].imm & 0xffff)+";"; }
        if (starts(m, "set")) { auto f = CC().find(m.substr(3)); if (f == CC().end()) throw Unimpl(); return wr(i, o[0], f->second.c); }
        static const map<string, string> S1 = {{"cld","c.df=0;"},{"std","c.df=1;"},{"clc","c.cf=0;"},{"stc","c.cf=1;"},{"cmc","c.cf^=1;"},{"cli","c.iff=0;"},{"sti","c.iff=1;POLL_IF();"},{"sahf","sahf();"},{"lahf","WH(0,(u8)getfl());"},{"xlatb","WL(0,r8(c.r[3]+(u8)c.r[0]));"},{"hlt","hlt();"}};
        auto s1 = S1.find(m); if (s1 != S1.end()) return s1->second;
        if (m == "int") return "do_int("+n(o[0].imm & 0xff)+");";
        if (m == "in") return wr(i, o[0], "("+U(o[0].size)+")io_in("+(isreg(1) ? "(u16)c.r[2]" : rd(i, o[1]))+","+n(o[0].size)+")");
        if (m == "out") return "io_out("+(isreg(0) ? "(u16)c.r[2]" : rd(i, o[0]))+","+rd(i, o[1])+","+n(o[1].size)+");";
        if (in(m, {"les","lds","lfs","lgs","lss"})) return "{u32 e="+ea(i, o[1])+";u32 t=r32(e);u16 s=r16(e+4);"+wr(i, o[0], "t")+"setseg("+n(SEG(m.substr(1)))+",s);}";
        if (m == "lsl") return wr(i, o[0], "0xffffffffu")+"c.zf=1;";
        if (m == "bswap") return wr(i, o[0], "__builtin_bswap32("+rd(i, o[0])+")");
        if ((m == "bsr" || m == "bsf") && sz == 4) return "{u32 a="+rd(i, o[1])+";c.zf=!a;if(a)"+wr(i, o[0], m == "bsr" ? "31-(u32)__builtin_clz(a)" : "(u32)__builtin_ctz(a)")+"}";
        if (m == "btr" && isreg(0)) return "{u32 n="+rd(i, o[1])+"&"+bs+";"+U(sz)+" a="+rd(i, o[0])+";c.cf=(a>>n)&1;"+wr(i, o[0], "a&~(("+U(sz)+")1<<n)")+"}";
        if (m == "bt" && isreg(0)) return "c.cf=("+rd(i, o[0])+">>("+rd(i, o[1])+"&"+bs+"))&1;";
        throw Unimpl(); }

    // HOT functions: the same C, but on registers of their own (runtime/hot.h)
    static string hot(const string &s) {
        size_t cut = s.find(';'); string r = s.substr(0, cut)+";HOT();";
        for (size_t p = cut+1; p < s.size();) {
            if (!isalpha((u8)s[p]) && s[p] != '_') { r += s[p++]; if (isdigit((u8)r.back())) while (p < s.size() && (isalnum((u8)s[p]) || s[p] == '_')) r += s[p++]; continue; }
            size_t q = p; while (q < s.size() && (isalnum((u8)s[q]) || s[q] == '_')) q++;
            string w = s.substr(p, q-p); p = q;
            if (p < s.size() && s[p] == '(') {
                if (w == "POLL" || w == "RET" || w == "TAIL") w = "H"+w;
                else if (in(w, {"imul16","imul32","rol32","str_movs","str_stos","str_lods"})) { w = "h"+w+"(&c,"; p++; }
                else if (w == "idiv16" || w == "idiv32") { w = "HDIV("+w.substr(4)+","; p++; }
                else if (!in(w, {"if","for","while","switch","r8","r16","r32","w8","w16","w32","W16","WL","WH","PAR","u8","u16","u32","u64","s8","s16","s32","s64"})) throw Bad("a hot function calls "+w); }
            r += w; }
        return r; }

    // ---- pass 2: emit functions
    string gen(u32 entry, long &count) {
        map<u32, Ins*> body; vector<u32> st = {entry}; set<u32> tgt;
        while (!st.empty()) {
            u32 a = st.back(); st.pop_back();
            while (!body.count(a)) {
                if (a != entry && entries.count(a)) break;
                Ins *p = dec(a); if (!p) break; body[a] = p; Ins &i = *p;
                if ((i.jump || is_loop(i)) && !ISC(i)) {
                    vector<u32> T = op0(i).type == X86_OP_IMM ? vector<u32>{imm(op0(i))} : table_of(i);
                    for (u32 x : T) { tgt.insert(x); if (x != entry && entries.count(x)) continue; st.push_back(x); } }
                if (enders(i)) break;
                a += i.size; } }
        vector<pair<u32, Ins*>> ord(body.begin(), body.end()); size_t N = ord.size(); unordered_map<u32, size_t> idx; for (size_t k = 0; k < N; k++) idx[ord[k].first] = k;
        auto goto_or_tail = [&](u32 t) -> string { if (idx.count(t)) return "goto L"+h(t)+";"; if (entries.count(t)) return "TAIL(f_"+h(t-BIAS)+");"; return "TAILD("+hx(t)+"u);"; };
        // flag liveness (backward dataflow); -1: leaves the function
        vector<vector<int>> succ(N); vector<RW> rw(N); vector<Fl> livein(N, NONE), liveout(N, NONE);
        auto where = [&](u32 a) { auto f = idx.find(a); return f == idx.end() ? -1 : (int)f->second; };
        for (size_t k = 0; k < N; k++) {
            u32 a = ord[k].first; Ins &i = *ord[k].second; rw[k] = flagrw(i); auto &s = succ[k]; bool j = i.jump || is_loop(i);
            if (enders(i) || j) {
                if (j) { if (op0(i).type == X86_OP_IMM) s.push_back(where(imm(op0(i)))); else { auto &T = table_of(i); for (u32 t : T) s.push_back(where(t)); if (T.empty()) s.push_back(-1); } }
                if (in(i.m, {"ret","retf","iretd","iret"})) s = {-1};
                if (!enders(i)) s.push_back(where(a+i.size));
            } else s = {where(a+i.size)}; }
        for (bool ch = true; ch;) { ch = false;
            for (size_t k = N; k-- > 0;) { Fl lo = NONE; for (int s : succ[k]) lo |= s < 0 ? (Fl)ALL : livein[s]; liveout[k] = lo; Fl li = rw[k].r | (lo & ~rw[k].k); if (li != livein[k]) { livein[k] = li; ch = true; } } }
        unordered_set<u32> labels; for (u32 t : tgt) if (idx.count(t)) labels.insert(t);
        for (size_t k = 0; k < N; k++) if (!enders(*ord[k].second)) { u32 nx = ord[k].first+ord[k].second->size; if (idx.count(nx) && (k+1 >= N || ord[k+1].first != nx)) labels.insert(nx); }
        auto hk = HOOKS.find(entry); string w = "void f_"+h(entry-BIAS)+"(void){ENTER("+hx(entry-BIAS)+");"+(hk == HOOKS.end() ? "" : hk->second);
        if (ord[0].first != entry) { labels.insert(entry); w += "\ngoto L"+h(entry)+";"; }
        for (size_t k = 0; k < N; k++) {
            u32 a = ord[k].first; Ins &i = *ord[k].second; string m = starts(i.m, "notrack ") ? i.m.substr(8) : i.m, s; u32 nx = a+i.size; auto &op = op0(i);
            if (labels.count(a)) w += "\nL"+h(a)+":;";
            auto jump = [&](u32 t) { return (t <= a && idx.count(t) ? "POLL();" : "")+goto_or_tail(t); };
            auto cc = m[0] == 'j' ? CC().find(m.substr(1)) : CC().end();
            try {
                if (is_patched(i) && !covered(i)) {
                    if (i.jump && m != "jmp" && i.size == 2 && patched[a] == 1) s = "if(jcc_rt(r8("+hx(a)+"u))){"+jump(imm(op))+"}";
                    else if (i.jump || ISC(i) || enders(i)) throw Unimpl();
                    else s = "step("+hx(a)+"u);";
                } else if (ISC(i)) {
                    if (op.type == X86_OP_IMM) { u32 t = imm(op); s = entries.count(t) ? "CALL(f_"+h(t-BIAS)+","+hx(nx)+"u);" : "CALLD("+hx(t)+"u,"+hx(nx)+"u);"; }
                    else if (FAR_(i)) s = "CALLF("+ea(i, op)+","+hx(nx)+"u);";
                    else if (op.size != 4) throw Unimpl();
                    else s = "CALLD("+rd(i, op)+","+hx(nx)+"u);";
                } else if (m == "jmp") {
                    if (op.type == X86_OP_IMM) s = jump(imm(op));
                    else if (FAR_(i)) s = "JMPF("+ea(i, op)+");";
                    else {
                        auto &tb = table_of(i); set<u32> T(tb.begin(), tb.end()); s = "{u32 t="+rd(i, op)+";";
                        if (!T.empty()) { s += "POLL();switch(t){"; for (u32 x : T) s += "case "+hx(x)+"u:"+goto_or_tail(x); s += "}"; }
                        s += "TAILD(t);}"; }
                } else if (m == "jecxz" || m == "jcxz") s = "if(c.r[1]==0){"+jump(imm(op))+"}";
                else if (is_loop(i)) s = string("if(--c.r[1]!=0")+(m == "loope" ? "&&c.zf" : m == "loopne" ? "&&!c.zf" : "")+"){"+jump(imm(op))+"}";
                else if (i.jump && cc != CC().end()) s = "if("+cc->second.c+"){"+jump(imm(op))+"}";
                else if (m == "ret") s = "RET("+n(4+(i.x.op_count ? op.imm : 0))+");";
                else if (m == "retf") s = "RETF("+n(8+(i.x.op_count ? op.imm : 0))+");";
                else if (m == "iretd") s = "IRET();";
                else if (i.jump || in(m, {"iret","ljmp","lcall"})) throw Unimpl();
                else s = emit(i, liveout[k]);
                auto p = PATCHES.find(a); if (p != PATCHES.end()) s = p->second(s);
            } catch (Unimpl) { s = enders(i) || i.jump || ISC(i) ? "c.eip="+hx(a)+"u;TAIL(interp_eip);" : "step("+hx(a)+"u);"; }
            w += "\n"+s;
            if (!enders(i) && (k+1 >= N || ord[k+1].first != nx)) w += "\n"+goto_or_tail(nx);
        }
        w += "\n}"; count = (long)N; return HOT.count(entry) ? hot(w) : w; }

    map<string, string> run() {
        find_all(); find_patched();
        map<string, string> out; const int NF = 24; vector<string> chunks(NF, "#include \"cpu.h\"\n#include \"game.h\"\n#include \"hot.h\"\n#include \"funcs.h\""); long tot = 0, div = max(1L, (long)((double)code.size()*1.02));
        string fh, t = "#include \"cpu.h\"\n#include \"funcs.h\"\nstatic const struct fent t[]={"; bool first = true;
        for (u32 e : entries) { long k; string s = gen(e, k); chunks[min<long>(NF-1, tot*NF/div)] += "\n"+s; tot += k; fh += "void f_"+h(e-BIAS)+"(void);\n"; t += (first ? "{" : ",{")+hx(e)+",f_"+h(e-BIAS)+"}"; first = false; }
        for (int k = 0; k < NF; k++) { char f[16]; snprintf(f, sizeof f, "code%02d.c", k); out[f] = chunks[k]; }
        out["funcs.h"] = fh; t += "};\nstatic const struct patch pt[]={";
        first = true; for (auto &p : patched) { t += (first ? "{" : ",{")+hx(p.first)+","+n(cache[p.first]->size)+","+hx(p.second)+"}"; first = false; }
        t += ",{0,0,0}};\nstatic const u32 ia[]={"; first = true; for (u32 a : code) { t += (first ? "" : ",")+hx(a); first = false; }
        t += "};\nstatic const u32 ob[][2]={"; first = true; u32 CB = ~0u, CE = 0; string im;
        for (auto &o : L.objs) {
            t += (first ? "{" : ",{")+hx(o.base)+","+hx(max<u32>(o.size, (u32)o.mem.size()))+"}"; first = false; if (o.code) { CB = min(CB, o.base); CE = max(CE, o.base+o.size); }
            u32 hd[2] = {o.base, (u32)o.mem.size()}; im.append((char*)hd, 8); im += o.mem; }
        t += "};\nconst struct module mod={t,"+n((long long)entries.size())+","+hx(CB)+","+hx(CE)+","+hx(L.entry)+","+hx(L.esp)+",pt,ia,"+n((long long)code.size())+",ob,"+n((long long)L.objs.size())+"};\n";
        out["table.c"] = t; out["image.bin"] = im; return out; }
};

map<string, string> translate(const string &exe, const Game &game) { return Translator(exe, game).run(); }
