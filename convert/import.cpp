#include "import.h"
#include "inflate.h"
#include "translate.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/SHA256.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
namespace fs = std::filesystem; using std::string; using Sink = std::function<void(const char*, size_t)>;
struct Info { const char *id, *name, *program, *sha; };
static const Info INFO[] = {      // as in the launchers
    {"screamer1", "Screamer", "STARTH.EXE", "1246afc95463f96598d5fee764fc99c847b6d3e0bf8ca2268bd362c664bb28a3"},
    {"screamer2", "Screamer 2", "S2_3DFX.EXE", "e6c24c84650938f2baee5f4b571baa45bb09a93ba12dd24e3e1d2cefd9b6f3ec"},
    {"rally", "Screamer Rally", "STRT3FX.EXE", "9eac6e12ab309389bdda019cfa695bfbbc791fbda1a4634464a444fce35165d1"}};
static string up(string s) { for (char &c : s) if (c >= 'a' && c <= 'z') c -= 32; return s; }
static bool ends(const string &s, const char *e) { size_t n = strlen(e); return s.size() >= n && up(s.substr(s.size()-n)) == e; }
static string sha(const string &s) { return llvm::toHex(llvm::SHA256::hash(llvm::ArrayRef<uint8_t>((const uint8_t*)s.data(), s.size())), true); }
static uint32_t le(const char *p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= (uint32_t)(uint8_t)p[i] << 8*i; return v; }
// names in archives and on discs are not to be trusted: they stay inside the folder they are unpacked to
static bool safe(const string &p) { if (p.empty() || p[0] == '/' || p.find('\\') != p.npos || p.find(':') != p.npos || p.find('\0') != p.npos) return false; for (const auto &x : fs::path(p)) if (x == ".." || x == ".") return false; return true; }

// ---- where files come from
struct Source {
    struct File { string path; uint64_t size, a, b, c; }; std::vector<File> files;
    virtual ~Source() {}
    virtual void read(const File &f, const Sink &to) = 0;
    string all(const File &f) { if (f.size > 64u<<20) throw Bad("“"+f.path+"” is too large"); string s; read(f, [&](const char *p, size_t n) { s.append(p, n); }); return s; } };
struct Dir : Source {
    fs::path top;
    Dir(const fs::path &t) : top(t) { std::error_code e; int left = 200000;
        for (fs::recursive_directory_iterator i(t, fs::directory_options::skip_permission_denied, e), end; !e && i != end && left-- > 0; i.increment(e)) { if (i.depth() > 9) { i.disable_recursion_pending(); continue; } std::error_code x; if (i->is_regular_file(x)) files.push_back({i->path().lexically_relative(t).generic_string(), i->file_size(x), 0, 0, 0}); } }
    void read(const File &f, const Sink &to) override { std::ifstream s(top/f.path, std::ios::binary); std::vector<char> b(1<<20); while (s.read(b.data(), (std::streamsize)b.size()) || s.gcount()) to(b.data(), (size_t)s.gcount()); if (!s.eof()) throw Bad("can’t read “"+f.path+"”"); } };
struct Disc : Source {        // ISO 9660, in raw sectors of 2352 bytes or plain ones of 2048
    std::ifstream f; int raw = 2048, off = 0;
    bool sector(uint32_t n, char *to) { f.clear(); f.seekg((std::streamoff)n*raw+off); return (bool)f.read(to, 2048); }
    static bool pvd(const char *b) { return b[0] == 1 && !memcmp(b+1, "CD001", 5); }
    Disc(const string &path) : f(path, std::ios::binary) {
        char b[2048]; bool ok = false; for (auto &x : {std::pair{2048, 0}, {2352, 16}, {2352, 24}}) { raw = x.first; off = x.second; if (sector(16, b) && pvd(b)) { ok = true; break; } }
        if (!ok) throw Bad("“"+fs::path(path).filename().string()+"” is not a CD image with files on it");
        walk(le(b+158, 4), le(b+166, 4), "", 0); }
    void walk(uint32_t lba, uint32_t size, const string &at, int depth) { if (depth > 8 || size > 4u<<20) return; char b[2048];
        for (uint32_t s = 0; s < size; s += 2048) { if (!sector(lba+s/2048, b)) return;
            for (int q = 0; q+33 < 2048 && b[q]; q += (uint8_t)b[q]) { int l = (uint8_t)b[q+32]; if (q+33+l > 2048) break; if (l == 1 && (uint8_t)b[q+33] < 2) continue; string n(b+q+33, (size_t)l); n = n.substr(0, n.find(';')); if (!n.empty() && n.back() == '.') n.pop_back(); uint32_t L = le(b+q+2, 4), S = le(b+q+10, 4);
                if (b[q+25] & 2) walk(L, S, at+n+"/", depth+1); else if (files.size() < 20000) files.push_back({at+n, S, L, 0, 0}); } } }
    void read(const File &x, const Sink &to) override { char b[2048]; for (uint64_t s = 0; s < x.size; s += 2048) { if (!sector((uint32_t)(x.a+s/2048), b)) throw Bad("the CD image is cut short"); to(b, (size_t)std::min<uint64_t>(2048, x.size-s)); } } };
struct Zip : Source {
    std::ifstream f;
    string part(uint64_t at, size_t n) { string s(n, '\0'); f.clear(); f.seekg((std::streamoff)at); if (!f.read(&s[0], (std::streamsize)n)) throw Bad("the zip file is damaged"); return s; }
    Zip(const string &path) : f(path, std::ios::binary) {
        uint64_t size = fs::file_size(path); size_t n = (size_t)std::min<uint64_t>(size, 66000); string t = part(size-n, n); size_t e = t.rfind(string("PK\5\6", 4)); if (e == t.npos || e+22 > t.size()) throw Bad("“"+fs::path(path).filename().string()+"” is not a zip file, or it is damaged");
        uint32_t cs = le(&t[e+12], 4), co = le(&t[e+16], 4); if (co == ~0u || cs > 64u<<20) throw Bad("this kind of zip (zip64) can’t be read: unpack it and choose the folder"); string d = part(co, cs);
        for (size_t q = 0; q+46 <= d.size() && !d.compare(q, 4, string("PK\1\2", 4));) { uint32_t fl = le(&d[q+8], 2), m = le(&d[q+10], 2), c = le(&d[q+20], 4), s = le(&d[q+24], 4), nl = le(&d[q+28], 2), xl = le(&d[q+30], 2), kl = le(&d[q+32], 2), at = le(&d[q+42], 4); if (q+46+nl > d.size()) break; string name = d.substr(q+46, nl); q += 46+nl+xl+kl; std::replace(name.begin(), name.end(), '\\', '/');
            if (name.empty() || name.back() == '/' || name.rfind("__MACOSX/", 0) == 0) continue; if (fl & 1) throw Bad("the zip file has a password: unpack it and choose the folder"); files.push_back({name, s, at, c, m}); } }
    void read(const File &x, const Sink &to) override {
        string h = part(x.a, 30); if (h.compare(0, 4, string("PK\3\4", 4))) throw Bad("the zip file is damaged"); uint64_t at = x.a+30+le(&h[26], 2)+le(&h[28], 2), left = x.b, out = 0; f.clear(); f.seekg((std::streamoff)at); std::vector<char> in(1<<18);
        if (x.c != 0 && x.c != 8) throw Bad("“"+x.path+"” is packed in a way that can’t be read: unpack the zip and choose the folder");
        auto more = [&](char *b, size_t n) { n = (size_t)std::min<uint64_t>(left, n); if (n && !f.read(b, (std::streamsize)n)) throw Bad("the zip file is cut short"); left -= n; return n; };
        auto put = [&](const char *b, size_t n) { out += n; if (out > x.size) throw Bad("the zip file is damaged"); to(b, n); };
        if (x.c == 0) while (size_t n = more(in.data(), in.size())) put(in.data(), n);
        else { std::function<size_t(char*, size_t)> m = more; Sink p = put; bool ours = true; try { Inflate(m, p).run(); } catch (Bad &e) { ours = string(e.what()) != "damaged"; if (ours) throw; } if (!ours) throw Bad("“"+x.path+"” in the zip file is damaged"); }
        if (out != x.size) throw Bad("“"+x.path+"” in the zip file is damaged"); } };

struct Importer {
    const Info &I; fs::path to; const std::function<void(double)> &step; uint64_t total = 1, done = 0; double shown = -1;
    void tick(size_t n) { done += n; double p = std::min(1., (double)done/(double)total); if (p-shown > .01) step(shown = p); }
    void copy(Source &s, const Source::File &f, const fs::path &rel) { if (!safe(rel.generic_string())) throw Bad("odd file name: “"+f.path+"”"); fs::path p = to/rel; fs::create_directories(p.parent_path()); std::ofstream o(p, std::ios::binary); s.read(f, [&](const char *b, size_t n) { o.write(b, (std::streamsize)n); tick(n); }); o.close(); if (!o) throw Bad("can’t write to “"+to.string()+"”: is the disk full?"); }
    static void text(const fs::path &p, const string &s) { std::ofstream o(p, std::ios::binary); o << s; if (!o.flush()) throw Bad("can’t write “"+p.string()+"”"); }

    // ---- a cue sheet: every file in it becomes part of one CD.bin
    void music(const fs::path &cue) {
        std::ifstream f(cue); string l, out = "FILE \"CD.bin\" BINARY\n"; std::vector<fs::path> bins; uint64_t base = 0, size = 0;
        auto when = [](uint64_t n) { char t[32]; snprintf(t, sizeof t, "%02d:%02d:%02d", (int)(n/4500), (int)(n/75%60), (int)(n%75)); return string(t); };
        while (std::getline(f, l)) { size_t a = l.find_first_not_of(" \t"); if (a == l.npos) continue; l = l.substr(a); while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); int n, m, s, r;
            if (up(l.substr(0, 4)) == "FILE") { size_t q = l.find('"'), e = l.rfind('"'); if (q == l.npos || e <= q) continue; string name = l.substr(q+1, e-q-1); name = name.substr(name.find_last_of("/\\")+1); fs::path p; for (auto &x : fs::directory_iterator(cue.parent_path())) if (up(x.path().filename().string()) == up(name)) p = x.path(); if (p.empty()) throw Bad("the CD image “"+name+"” is missing beside its cue sheet"); if (!ends(l.substr(e), "BINARY")) throw Bad("only CD images made of .bin files can be used"); base += size; size = fs::file_size(p)/2352; bins.push_back(p); }
            else if (sscanf(l.c_str(), "INDEX %d %d:%d:%d", &n, &m, &s, &r) == 4) { if (n == 1) out += "    INDEX 01 "+when(base+(uint64_t)((m*60+s)*75+r))+"\n"; }
            else if (up(l.substr(0, 5)) == "TRACK") out += "  "+l+"\n"; else if (up(l.substr(0, 6)) == "PREGAP") out += "    "+l+"\n"; }
        if (bins.empty()) return;
        std::ofstream o(to/"CD.bin", std::ios::binary); std::vector<char> b(1<<20); for (auto &p : bins) { std::ifstream i(p, std::ios::binary); while (i.read(b.data(), (std::streamsize)b.size()) || i.gcount()) { o.write(b.data(), i.gcount()); tick((size_t)i.gcount()); } } o.close(); if (!o) throw Bad("can’t write to “"+to.string()+"”: is the disk full?");
        text(to/"CD.cue", out); }

    // what Rally's installer writes on a PC: folders and drive, the sound card's numbers, the default keys
    void settle() {
        if (string(I.id) != "rally") return;
        fs::path c = to/"CONFIG"; if (!fs::exists(to/"SCREAMER.CFG")) text(to/"SCREAMER.CFG", "C:\\SR\tD:\tC:\\SR\tc");
        if (!fs::exists(c/"CONTROLS.CFG") && fs::exists(c/"DEFCTRL.CFG")) { std::ifstream f(c/"DEFCTRL.CFG", std::ios::binary); text(c/"CONTROLS.CFG", string(std::istreambuf_iterator<char>(f), {})); }      // (copy_file sets permissions, which not every drive allows)
        if (!fs::exists(c/"SETUP.CFG")) { uint32_t v[40] = {9, 0xa401eb, 0xe016, 0x12, 0x220, 5, 1, 0x225}; v[15] = 9600; v[16] = 1; v[17] = 8; v[19] = 9; v[36] = v[38] = v[39] = 1; string s; for (uint32_t x : v) for (int i = 0; i < 4; i++) s += (char)(x >> 8*i); text(c/"SETUP.CFG", s); } }

    /// a disc without its music (.iso, or a .bin alone): the game asks for it all the same, so it is kept as raw sectors
    void plain(const fs::path &img, int raw, int off) {
        std::ifstream i(img, std::ios::binary); std::ofstream o(to/"CD.bin", std::ios::binary); std::vector<char> b((size_t)raw); char s[2352] = {}; for (int k = 1; k < 11; k++) s[k] = (char)255; s[15] = 1;
        for (uint32_t n = 150; i.read(b.data(), raw); n++) { auto bcd = [](uint32_t v) { return (char)(v/10 << 4 | v%10); }; s[12] = bcd(n/4500); s[13] = bcd(n/75%60); s[14] = bcd(n%75); memcpy(s+16, b.data()+off, 2048); o.write(s, 2352); tick((size_t)raw); }
        o.close(); if (!o) throw Bad("can’t write to “"+to.string()+"”: is the disk full?"); text(to/"CD.cue", "FILE \"CD.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"); }

    bool no_cd = false;       // Rally's files, but not its CD
    bool other = false;       // another version of the game was seen
    /// looks for the game in S; `place` is S itself when it is a folder. An empty result: not here.
    Found look(Source &s, const fs::path &place, const fs::path &cue, const fs::path &img = {}, int raw = 0, int off = 0) {
        for (auto &f : s.files) {
            string n = up(f.path), base = n.substr(n.rfind('/')+1); if (base != I.program || f.size > 8u<<20) continue;
            string prog = s.all(f); if (sha(prog) != I.sha) { other = true; continue; }
            string root = f.path.substr(0, f.path.size()-base.size()), top = root.empty() ? "" : root.substr(0, root.rfind('/', root.size()-2)+1);     // with its last /
            auto has = [&](const string &d) { string D = up(d); return std::any_of(s.files.begin(), s.files.end(), [&](auto &x) { return x.path.size() > d.size() && up(x.path.substr(0, d.size())) == D; }); };
            std::vector<std::pair<const Source::File*, string>> want;
            if (has(root+"GFX/") && has(root+"DATA/")) {
                bool cd = string(I.id) != "rally" || std::any_of(s.files.begin(), s.files.end(), [&](auto &x) { return !x.path.compare(0, root.size(), root) && x.path.find('/', root.size()) == x.path.npos && ends(x.path, ".CUE"); });
                if (!cd && img.empty()) { no_cd = true; continue; }
                if (!place.empty()) return {(place/root).lexically_normal().string(), prog};
                for (auto &x : s.files) if (!x.path.compare(0, root.size(), root)) want.push_back({&x, x.path.substr(root.size())});
            } else if (string(I.id) == "rally" && !root.empty() && has(top+"GFX/") && has(top+"DATA/")) {         // the CD itself
                for (auto &x : s.files) { if (x.path.compare(0, top.size(), top)) continue; string r = x.path.substr(top.size()), d = up(r.substr(0, r.find('/')+1)); if (d == "DRV/") want.push_back({&x, r.substr(4)}); }
                for (auto &x : s.files) { if (x.path.compare(0, top.size(), top)) continue; string r = x.path.substr(top.size()), d = up(r.substr(0, r.find('/')+1)); if (d == "GFX/" || d == "DATA/" || d == "TABS/" || d == "CONFIG/" || d == "HOTCGL/" || d == "REPLAYS/") want.push_back({&x, d+up(r.substr(d.size()))}); else if (!x.path.compare(0, root.size(), root)) want.push_back({&x, up(x.path.substr(root.size()))}); }
            } else continue;
            if (string(I.id) == "rally" && img.empty() && std::none_of(want.begin(), want.end(), [](auto &w) { return ends(w.second, ".CUE"); })) { no_cd = true; continue; }
            // unpacked beside its final place, so that a stop in the middle leaves nothing half done there
            fs::path final_ = to; to += ".new"; fs::remove_all(to); fs::create_directories(to); total = 1; done = 0; for (auto &w : want) total += w.first->size; if (!cue.empty()) for (auto &x : fs::directory_iterator(cue.parent_path())) if (ends(x.path().string(), ".BIN")) total += x.file_size();
            if (cue.empty() && !img.empty()) total += fs::file_size(img);
            try { for (auto &w : want) copy(s, *w.first, w.second); if (!cue.empty()) music(cue); else if (!img.empty()) plain(img, raw, off); settle(); } catch (...) { std::error_code e; fs::remove_all(to, e); to = final_; throw; }
            fs::remove_all(final_); fs::rename(to, final_); to = final_; return {to.string(), prog}; }
        return {}; }
    Found disc(const fs::path &p) {        // .cue, .bin or .iso
        fs::path cue, img = p;
        if (ends(p.string(), ".CUE")) { cue = p; std::ifstream f(p); string l; while (std::getline(f, l)) { size_t q = l.find('"'), e = l.rfind('"'); if (l.find("FILE") != l.npos && q != l.npos && e > q) { string n = l.substr(q+1, e-q-1); n = up(n.substr(n.find_last_of("/\\")+1)); img = p; for (auto &x : fs::directory_iterator(p.parent_path())) if (up(x.path().filename().string()) == n) img = x.path(); if (img == p) throw Bad("the CD image “"+n+"” is missing beside its cue sheet"); break; } } }
        else if (ends(p.string(), ".BIN")) { fs::path c = p; c.replace_extension(".cue"); if (fs::exists(c)) return disc(c); for (auto &x : fs::directory_iterator(p.parent_path())) if (ends(x.path().string(), ".CUE")) { std::ifstream f(x.path()); string t(std::istreambuf_iterator<char>(f), {}); if (up(t).find(up(p.filename().string())) != t.npos) return disc(x.path()); } }
        Disc d(img.string()); return look(d, "", cue, img, d.raw, d.off); }
    Found folder(const fs::path &p) { Dir d(p); Found r = look(d, p, ""); if (!r.folder.empty()) return r;
        for (const char *e : {".CUE", ".ISO", ".BIN"}) for (auto &f : d.files) if (ends(f.path, e) && f.size) try { r = disc(p/f.path); if (!r.folder.empty()) return r; } catch (Bad &) {}
        return {}; }
};

Found import(const string &game, const string &source, const string &to, const std::function<void(double)> &step) {
    const Info *I = nullptr; for (auto &x : INFO) if (game == x.id) I = &x;
    if (!I) throw Bad("no such game: "+game);
    fs::path p = fs::path(source).lexically_normal(); if (!p.has_filename()) p = p.parent_path(); if (!fs::exists(p)) throw Bad("“"+source+"” isn’t there");
    Importer m{*I, to, step}; Found r; string name = p.filename().string(); fs::path tmp;
    if (fs::is_directory(p)) r = m.folder(p);
    else if (ends(name, ".ZIP")) {
        Zip z(p.string()); r = m.look(z, "", "");
        if (r.folder.empty() && std::any_of(z.files.begin(), z.files.end(), [](auto &f) { return ends(f.path, ".ISO") || ends(f.path, ".BIN"); })) {       // a CD image in a zip
            tmp = to+".cd"; fs::remove_all(tmp); fs::create_directories(tmp); Importer x{*I, tmp, step}; for (auto &f : z.files) if (ends(f.path, ".ISO") || ends(f.path, ".BIN") || ends(f.path, ".CUE")) x.total += f.size;
            try { for (auto &f : z.files) if (ends(f.path, ".ISO") || ends(f.path, ".BIN") || ends(f.path, ".CUE")) x.copy(z, f, fs::path(f.path).filename()); r = m.folder(tmp); } catch (...) { std::error_code e; fs::remove_all(tmp, e); throw; }
            fs::remove_all(tmp); } }
    else if (ends(name, ".ISO") || ends(name, ".CUE") || ends(name, ".BIN")) r = m.disc(p);
    else if (up(name) == I->program) r = m.folder(p.parent_path());
    else if (ends(name, ".EXE") || ends(name, ".PKG") || ends(name, ".DMG")) throw Bad("“"+name+"” is an installer: install the game with it first, then choose the installed game");
    else throw Bad("choose the installed game, a CD image (.cue, .bin, .iso) or a zip of them");
    if (r.folder.empty() && m.no_cd) throw Bad("“"+name+"” has the game’s files but not its CD, which the game asks for: choose the CD image itself (.cue with .bin, or .iso)");
    if (r.folder.empty()) throw Bad(m.other ? "“"+name+"” holds no "+string(I->name)+", or another version of it: "+(game == "rally" ? "the original CD’s 3dfx version is needed" : "the GOG version is needed") : "“"+name+"” holds no "+string(I->name)+": "+I->program+" is not in it");
    return r; }
