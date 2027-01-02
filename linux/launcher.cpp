// The Linux launcher: the same choices, texts, look and settings file as win/launcher.cpp. It draws everything itself (stb_truetype,
// stb_image) into one picture that SDL shows, so it needs no toolkit on the computer.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include <dlfcn.h>
#include "x11_errors.h"
#include "../runtime/pad_id.h"
#include <strings.h>
#include <unistd.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"
#pragma GCC diagnostic pop
namespace fs = std::filesystem;
using std::string, std::vector, std::min, std::max;

// ---- the games
struct Title { const char*id, *name, *program, *sha; };
static const Title titles[3] = {
    {"screamer1", "Screamer", "STARTH.EXE", "1246afc95463f96598d5fee764fc99c847b6d3e0bf8ca2268bd362c664bb28a3"},
    {"screamer2", "Screamer 2", "S2_3DFX.EXE", "e6c24c84650938f2baee5f4b571baa45bb09a93ba12dd24e3e1d2cefd9b6f3ec"},
    {"rally", "Screamer Rally", "STRT3FX.EXE", "9eac6e12ab309389bdda019cfa695bfbbc791fbda1a4634464a444fce35165d1"}};
static const char*shapes[3] = {"4:3", "16:9", "16:10"};
struct Size { int w, h; bool operator==(const Size&) const = default; };
static const vector<Size> sizes[3] = {
    {{640, 480}, {960, 720}, {1280, 960}, {1600, 1200}},
    {{960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}},
    {{960, 600}, {1280, 800}, {1440, 900}, {1680, 1050}, {1920, 1200}}};

static string env(const char*n) { const char*v = getenv(n); return v ? v : ""; }
static string slurp(const fs::path&p) { std::ifstream f(p, std::ios::binary); return string((std::istreambuf_iterator<char>(f)), {}); }
static fs::path own_dir() { std::error_code e; return fs::read_symlink("/proc/self/exe", e).parent_path(); }
/// Where the user has put the AppImage (or, without one, the launcher itself).
static fs::path home_dir() { string a = env("APPIMAGE"); return a.empty() ? own_dir() : fs::path(a).parent_path(); }
static fs::path support() {
    static fs::path p = [] { string e = env("SCREAMER_SUPPORT"); if (e.empty()) e = env("RECOMPLAUNCHER_DATA"); /* (the folder another launcher wants everything kept in) */ string x = env("XDG_DATA_HOME"); fs::path d = !e.empty() ? fs::path(e) : (!x.empty() && x[0] == '/' ? fs::path(x) : fs::path(env("HOME")) / ".local/share") / "Screamer"; std::error_code ec; fs::create_directories(d, ec); return d; }();
    return p;
}

// ---- Screamer.ini. Lines it doesn't know about are kept as they are.
struct Ini {
    fs::path file; vector<string> lines;
    static string trim(const string&s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == string::npos ? "" : s.substr(a, b - a + 1); }
    static bool same(const string&a, const string&b) { return !strcasecmp(a.c_str(), b.c_str()); }
    explicit Ini(fs::path f) : file(std::move(f)) { std::ifstream in(file); string l; while (std::getline(in, l)) lines.push_back(trim(l)); while (!lines.empty() && lines.back().empty()) lines.pop_back(); }
    int find(const string&sec, const string&key, int&end) const {
        bool in = false; end = -1;
        for (int i = 0; i < (int)lines.size(); i++) {
            const string&l = lines[(size_t)i]; size_t eq = l.find('=');
            if (!l.empty() && l[0] == '[') { in = same(l, "[" + sec + "]"); if (in) end = i + 1; }
            else if (in && eq != string::npos) { end = i + 1; if (same(trim(l.substr(0, eq)), key)) return i; }
        }
        return -1;
    }
    string get(const string&sec, const string&key) const { int e, i = find(sec, key, e); return i < 0 ? "" : trim(lines[(size_t)i].substr(lines[(size_t)i].find('=') + 1)); }
    bool flag(const string&sec, const string&key, bool other) const { string v = get(sec, key); return v.empty() ? other : atoi(v.c_str()) != 0; }
    void set(const string&sec, const string&key, const string&v) {
        int e, i = find(sec, key, e); string l = key + "=" + v;
        if (i >= 0) lines[(size_t)i] = l; else if (e >= 0) lines.insert(lines.begin() + e, l); else { lines.push_back("[" + sec + "]"); lines.push_back(l); }
    }
    bool save() const { fs::path t = file; t += ".new"; { std::ofstream o(t, std::ios::trunc); for (auto&l : lines) o << l << "\n"; if (!o.flush()) return false; } std::error_code e; fs::rename(t, file, e); return !e; }
};

// What a controller's buttons can do in a race; steering is always the left stick. The games' own third key: Screamer's car has a CD player, the other two a mirror.
constexpr int NACT = 6, NBTN = 11;
static const char*act_ids[NACT] = {"accelerate", "brake", "gearup", "geardown", "view", "extra"}, *btn_ids[NBTN] = {"rt", "lt", "rb", "lb", "y", "x", "a", "b", "ls", "rs", "back"};      // the first six are the original ones
static const char*btn_names[NBTN] = {"Right trigger", "Left trigger", "Right shoulder", "Left shoulder", "Y / Triangle", "X / Square", "A / Cross", "B / Circle", "Left stick press", "Right stick press", "Back / Share"};
static const char*act_name(int a, int title) { static const char*n[NACT] = {"Accelerate", "Brake", "Gear up", "Gear down", "Change view", "Rear-view mirror"}; return a == 5 && title == 0 ? "CD player" : n[a]; }

struct Pad { string id, name; };

struct Settings {
    int title = 0, shape = 1; string folder[3]; bool fullscreen = false, widescreen = true, smooth = true, upscale = false; Size window = {1280, 720}; int button[NACT] = {0, 1, 2, 3, 4, 5}; Pad pad;      // pad: the only controller the games use (no id: any), with its name for when it isn't connected
    int shown() const { return widescreen ? shape : 0; }     // shape: the last wide one, which switching widescreen back on returns to
    const vector<Size>&choices() const { return sizes[shown()]; }
    void load(const Ini&ini) {
        for (int i = 0; i < 3; i++) { if (ini.get("launcher", "game") == titles[i].id) title = i; folder[i] = ini.get(titles[i].id, "folder"); if (i && ini.get("video", "shape") == shapes[i]) shape = i; }
        fullscreen = ini.flag("video", "fullscreen", fullscreen); widescreen = ini.flag("video", "widescreen", widescreen); smooth = ini.flag("video", "smooth", smooth); upscale = ini.flag("video", "upscale", upscale);
        for (int a = 0; a < NACT; a++) for (int b = 0; b < NBTN; b++) if (ini.get("controller", act_ids[a]) == btn_ids[b]) button[a] = b;
        pad = {ini.get("controller", "use"), ini.get("controller", "name")};
        Size s; if (sscanf(ini.get("video", "window").c_str(), "%dx%d", &s.w, &s.h) == 2) window = s;
        auto&c = choices(); if (std::find(c.begin(), c.end(), window) == c.end()) window = c[1];
    }
    void store(Ini&ini) const {
        ini.set("launcher", "game", titles[title].id); for (int i = 0; i < 3; i++) if (!folder[i].empty()) ini.set(titles[i].id, "folder", folder[i]);
        ini.set("video", "fullscreen", fullscreen ? "1" : "0"); ini.set("video", "widescreen", widescreen ? "1" : "0"); ini.set("video", "shape", shapes[shape]);
        ini.set("video", "window", std::to_string(window.w) + "x" + std::to_string(window.h)); ini.set("video", "smooth", smooth ? "1" : "0"); ini.set("video", "upscale", upscale ? "1" : "0");
        for (int a = 0; a < NACT; a++) ini.set("controller", act_ids[a], btn_ids[button[a]]);
        ini.set("controller", "use", pad.id); ini.set("controller", "name", pad.name);
    }
    /// The action that had the button until now gets the other one, so that no button does two things.
    void assign(int a, int b) { for (int o = 0; o < NACT; o++) if (o != a && button[o] == b) button[o] = button[a]; button[a] = b; }
    bool original() const { for (int a = 0; a < NACT; a++) if (button[a] != a) return false; return true; }
    string buttons() const { string o; for (int a = 0; a < NACT; a++) o += string(a ? "," : "") + act_ids[a] + "=" + btn_ids[button[a]]; return o; }
    void reshape(int s) { auto&a = choices(); size_t i = (size_t)(std::find(a.begin(), a.end(), window) - a.begin()); if (i >= a.size()) i = 1; widescreen = s != 0; if (s) shape = s; auto&b = choices(); window = b[min(i, b.size() - 1)]; } // another shape keeps the closest size
};

// ---- the game folders. Copied from Windows or DOS, their files can have names in any letter case.
static bool is_dir(const fs::path&p) { std::error_code e; return fs::is_directory(p, e); }
static bool there(const fs::path&p) { std::error_code e; return !p.empty() && fs::exists(p, e); }
static vector<fs::path> entries(const fs::path&d) { vector<fs::path> v; std::error_code e; for (auto i = fs::directory_iterator(d, fs::directory_options::skip_permission_denied, e); !e && i != fs::directory_iterator(); i.increment(e)) v.push_back(i->path()); std::sort(v.begin(), v.end()); return v; }
static fs::path inside(const fs::path&d, const char*name) { if (there(d / name)) return d / name; for (auto&p : entries(d)) if (!strcasecmp(p.filename().c_str(), name)) return p; return {}; }
static string sha256(const string&d) {
    static const uint32_t K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; auto rr = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
    string m = d + '\x80'; while (m.size() % 64 != 56) m += '\0'; for (int i = 7; i >= 0; i--) m += (char)((uint64_t)d.size() * 8 >> (i * 8));
    for (size_t p = 0; p < m.size(); p += 64) { uint32_t w[64], v[8]; for (int i = 0; i < 16; i++) { const uint8_t*q = (const uint8_t*)m.data() + p + i * 4; w[i] = (uint32_t)q[0] << 24 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 8 | q[3]; } for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, 32); for (int i = 0; i < 64; i++) { uint32_t a = v[7] + (rr(v[4], 6) ^ rr(v[4], 11) ^ rr(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (rr(v[0], 2) ^ rr(v[0], 13) ^ rr(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2])); for (int j = 7; j; j--) v[j] = v[j - 1]; v[4] += a; v[0] = a + b; } for (int i = 0; i < 8; i++) h[i] += v[i]; }
    string s; for (uint32_t x : h) { char t[9]; snprintf(t, 9, "%08x", x); s += t; } return s;
}
static string quoted(const fs::path&p) { string n = p.filename(); return "\u201c" + (n.empty() ? p.string() : n) + "\u201d"; }
/// Screamer and Screamer 2 ask for their CD, as Rally does (which the converter sees to): is there an image the game's program will find (runtime/cd.c)?
static bool has_cd(const fs::path&f) {
    for (auto&p : entries(f)) { std::error_code e; string x = p.extension(); if ((strcasecmp(x.c_str(), ".cue") && strcasecmp(x.c_str(), ".dat") && strcasecmp(x.c_str(), ".inst")) || !fs::is_regular_file(p, e) || fs::file_size(p, e) >= 8192) continue;
        string s = slurp(p); size_t a = s.find("FILE"), q = a == string::npos ? a : s.find('"', a), z = q == string::npos ? q : s.find('"', q + 1); if (z == string::npos || s.find("TRACK", z) == string::npos) continue;
        string n = s.substr(q + 1, z - q - 1); n = n.substr(n.find_last_of('\\') + 1); if (!n.empty() && !inside(f, n.c_str()).empty()) return true; }
    return false; }
static string no_cd(const fs::path&f, int t) { return t > 1 || has_cd(f) ? "" : quoted(f) + " is incomplete: its CD image is missing, and the game asks for its CD. Choose the whole installed GOG game, with " + (t ? "GAME.GOG and GAME.DAT." : "SCREAM.GOG and SCREAM.DAT."); }
/// Empty: this is the game. Otherwise why not.
static string check(const fs::path&f, int t) {
    const Title&g = titles[t]; fs::path p = inside(f, g.program); if (p.empty()) return quoted(f) + " is incomplete: " + g.program + " is missing.";
    if (sha256(slurp(p)) != g.sha) return quoted(f) + " is another version of " + g.name + " (" + g.program + " differs). This launcher only runs the version it was built from.";
    if (!is_dir(inside(f, "GFX")) || !is_dir(inside(f, "DATA"))) return quoted(f) + " is incomplete: its GFX or DATA folder is missing.";
    return no_cd(f, t);
}
static fs::path program(int t) { return own_dir() / titles[t].id; }

// ---- the shared version holds no game code: `convert` (convert/) makes it from the player's copy, once
static fs::path converter() { return own_dir() / "convert"; }
static bool shared() { static const bool y = there(converter()); return y; }
static fs::path converted_dir() { return support() / "Converted"; }
/// What the converter unpacks: Rally from its CD, or a game from a zip.
static fs::path unpacked(int t) { return converted_dir() / titles[t].id; }
static bool is_converted(int t) {      // by this version of the converter
    auto word = [](const fs::path&p) { std::ifstream f(p); string w; f >> w; return w; }; static const string stamp = word(converter().replace_extension(".stamp")); string id = titles[t].id;
    return !stamp.empty() && word(converted_dir() / (id + ".made")) == stamp && there(converted_dir() / (id + ".code")) && there(converted_dir() / (id + ".bin")); }
/// Where the converter found the game when that is deeper inside the copy, as in GOG's Mac app: two lines, the copy and the folder.
static fs::path from_file(int t) { return converted_dir() / (string(titles[t].id) + ".from"); }
static fs::path deeper(const fs::path&copy, int t) { std::ifstream f(from_file(t), std::ios::binary); string a, b; return std::getline(f, a) && std::getline(f, b) && !copy.empty() && a == copy.string() ? fs::path(b) : fs::path(); }
/// The folder to play from when the player's copy is COPY (a folder, or something that has been unpacked). Empty: none.
static fs::path play_folder(const fs::path&copy, int t) { for (const fs::path&p : {copy, deeper(copy, t), unpacked(t)}) if (!p.empty() && is_dir(p) && check(p, t).empty()) return p; return {}; }

struct Launcher {
    enum State { NotBuilt, None, Gone, Unsupported, Found, Ready };      // Found: right, but not converted for this computer yet (the shared version)
    Settings s; State state = None; string why, error; fs::path folder; SDL_Process*game = nullptr;
    fs::path ini = support() / "Screamer.ini", log = support() / "game.log";
    Launcher() { s.load(Ini(ini)); look(); }
    fs::path saves() const { return support() / titles[s.title].name; }
    /// A folder with the game's name beside the launcher or beside another game's folder.
    string guess(int t) const { vector<fs::path> p = {home_dir(), home_dir().parent_path()}; for (auto&f : s.folder) if (!f.empty()) p.push_back(fs::path(f).parent_path()); for (auto&d : p) { fs::path f = inside(d, titles[t].name); if (!f.empty() && check(f, t).empty()) return f; } return shared() ? play_folder({}, t).string() : ""; }
    void look() {
        int t = s.title; why.clear(); if (!there(program(t))) { state = NotBuilt; return; }
        string p = s.folder[t].empty() ? guess(t) : s.folder[t]; if (p.empty()) { state = None; return; }
        folder = p; if (inside(folder, titles[t].program).empty()) { string g = guess(t); if (g.empty()) { state = Gone; return; } folder = p = g; }
        why = check(folder, t); state = why.empty() ? Ready : Unsupported; if (state == Ready) s.folder[t] = p; if (state == Ready && shared() && !is_converted(t)) state = Found;
    }
    // ---- converting: step() is called again and again until busy() is over
    bool keep = true;      // false: started by another launcher, which owns the settings file
    double at = 0; fs::path source; string what, heard, came, wrong; int made = 0; bool stopped = false;
    bool busy() const { return conv != nullptr; }
    void hear(const char*b, size_t n) {
        heard.append(b, n); for (size_t e; (e = heard.find('\n')) != string::npos; heard.erase(0, e + 1)) { string l = Ini::trim(heard.substr(0, e)); size_t s = l.find(' ', 9);
            if (l.starts_with("progress ") && s != string::npos) { at = atof(l.c_str() + 9); what = l.substr(s + 1); } else if (l.starts_with("folder ")) came = l.substr(7); else if (l.starts_with("error: ")) wrong = l.substr(7) + "."; } }
    void finish(bool ok) {
        if (ok && !came.empty() && !(error = no_cd(came, made)).empty()) {} else if (ok && !came.empty()) { std::ofstream(from_file(made), std::ios::binary) << source.string() << "\n" << came << "\n"; s.folder[made] = string(came); if (keep) save(); } else if (!stopped) error = string(wrong.empty() ? "The conversion stopped unexpectedly." : wrong); look(); }
    /// Makes the shown game's program from the player's copy. A copy that doesn't fit never replaces a working one.
    void convert(const fs::path&copy) {
        if (busy() || game) return; error.clear(); heard.clear(); came.clear(); wrong.clear(); stopped = false; at = 0; what = "Checking your copy"; made = s.title; source = copy; if (!inside(copy, titles[made].program).empty() && !(error = no_cd(copy, made)).empty()) return;
        if (!start(copy)) error = string("Couldn\u2019t start the conversion."); }
    SDL_Process*conv = nullptr;
    bool start(const fs::path&copy) {
        string a[4] = {converter(), titles[made].id, copy, converted_dir()}; const char*v[5] = {a[0].c_str(), a[1].c_str(), a[2].c_str(), a[3].c_str(), nullptr}; SDL_PropertiesID p = SDL_CreateProperties(); SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, v);
        SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP); SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true); conv = SDL_CreateProcessWithProperties(p); SDL_DestroyProperties(p); return conv != nullptr; }
    /// True when there is something new to show.
    bool step() {
        if (!busy()) return false; int code = 1; bool over = SDL_WaitProcess(conv, false, &code); double was = at; string text = what; char b[4096]; SDL_IOStream*o = SDL_GetProcessOutput(conv); while (size_t n = o ? SDL_ReadIO(o, b, sizeof b) : 0) hear(b, n);
        if (!over) return at != was || what != text; SDL_DestroyProcess(conv); conv = nullptr; finish(!code); return true; }
    void cancel() { if (busy()) { stopped = true; SDL_KillProcess(conv, false); } }
    void save() { Ini f(ini); s.store(f); if (!f.save()) error = "Couldn\u2019t save the settings in " + ini.string() + "."; }
    /// Takes the folder, or the one inside it that holds a game. A wrong one never replaces a working one.
    void use(fs::path top) {
        if (game || busy()) return; error.clear(); while (top.has_relative_path() && top.filename().empty()) top = top.parent_path(); 
        if (shared()) { for (int t = 0; t < 3; t++) if (check(top, t).empty()) s.title = t; convert(top); return; }      // a game's folder selects its game; anything else is looked through for the game shown
        if (!is_dir(top)) top = top.parent_path(); vector<fs::path> all = {top}; for (auto&p : entries(top)) if (is_dir(p)) all.push_back(p);
        string no; int order[3] = {s.title, 0, 0}, n = 1; for (int i = 0; i < 3; i++) if (i != s.title) order[n++] = i;      // the game shown first
        for (int t : order) if (there(program(t))) for (auto&f : all) if (!inside(f, titles[t].program).empty()) { string w = check(f, t); if (w.empty()) { s.folder[t] = f; s.title = t; save(); look(); return; } if (no.empty()) no = w; }
        error = no.empty() ? quoted(top) + " is not a " + titles[s.title].name + " folder: it has no " + titles[s.title].program + "." : no;
    }
    vector<string> command() const {
        vector<string> c = {program(s.title), "--game", folder, "--save", saves(), "--log", log, "--fps", s.smooth ? "60" : "original"}; if (shared()) c.insert(c.end(), {"--image", converted_dir() / (string(titles[s.title].id) + ".bin")}); if (s.upscale) c.push_back("--upscale"); if (!s.original()) c.insert(c.end(), {"--pad", s.buttons()}); if (!s.pad.id.empty()) c.insert(c.end(), {"--controller", s.pad.id});
        if (s.fullscreen) c.insert(c.end(), {"--fullscreen", "--aspect", s.widescreen ? "screen" : "4:3"}); else c.insert(c.end(), {"--window", std::to_string(s.window.w) + "x" + std::to_string(s.window.h), "--aspect", shapes[s.shown()]});
        string x = env("SCREAMER_ARGS"); for (size_t i = 0; i < x.size();) { size_t e = min(x.find('|', i), x.size()); c.push_back(x.substr(i, e - i)); i = e + 1; } return c;      // (tests)
    }
    bool play(bool keep = true) {
        if (game || busy()) return false; look(); if (state != Ready) return false; if (keep) save(); error.clear(); std::error_code ec; fs::create_directories(saves(), ec);
        vector<string> c = command(); vector<const char*> a; for (auto&x : c) a.push_back(x.c_str()); a.push_back(nullptr); game = SDL_CreateProcess(a.data(), false); if (!game) error = string("Couldn\u2019t start the game (") + SDL_GetError() + ")."; return game != nullptr;
    }
    /// True when the game has just ended.
    bool ended() { int code = 0; if (!game || !SDL_WaitProcess(game, false, &code)) return false; SDL_DestroyProcess(game); game = nullptr; look(); if (code) error = "The game stopped unexpectedly. Its log is " + log.string() + "."; return true; }
    string status() const {
        const Title&g = titles[s.title]; if (busy()) return what + "\u2026 This is only needed once.";
        switch (state) {
        case Ready: return "Ready to play";
        case Found: return string("Your copy of ") + g.name + " is here. It has to be set up once for this computer, which takes less than a minute.";
        case NotBuilt: return string(g.name) + " isn\u2019t part of this program.";
        case None: if (shared()) return string("Choose your own ") + g.name + (s.title == 2 ? ": its CD image (.cue or .iso), or a zip of it." : ": the installed GOG game, for Windows or Mac, or a zip of it.");
            return string("Choose your own ") + g.name + " folder, the one with " + g.program + ", to play.";
        case Gone: return "The game folder isn\u2019t there any more: " + folder.string() + ". Is its drive connected?";
        default: return why; }
    }
    string note() const { return string(s.widescreen ? "Races show more of the track at the sides. Menus stay 4:3. " : "Everything is shown in 4:3, as on DOS. ") + (s.smooth ? "Races run at 60 frames a second." : "Races run at the original rate: 50 steps a second, 33 in Rally.") + (!s.upscale ? "" : s.title == 0 ? " The whole picture is redrawn at twice its size." : " Textures are redrawn at twice their size."); }
};

// ---- drawing: one picture, coordinates in units of the 740 x 740 window
struct Color { float r, g, b, a = 255; }; struct Rect { double x, y, w, h; bool has(double px, double py) const { return px >= x && py >= y && px < x + w && py < y + h; } Rect in(double d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; } };
static const Color back{8, 13, 31}, accent{219, 51, 23}, soft{40, 46, 66}, line{74, 82, 106}, white{240, 242, 247}, grey{164, 171, 190}, warm{255, 140, 115};
struct Font { string data; stbtt_fontinfo f; bool load(const fs::path&p) { data = slurp(p); return !data.empty() && stbtt_InitFont(&f, (const unsigned char*)data.data(), 0); } };
struct Glyph { vector<uint8_t> a; int w = 0, h = 0, x = 0, y = 0; };
static Font fonts[2]; static std::map<std::tuple<int, int, int, int>, Glyph> glyphs;       // font, size, letter, quarter of a pixel
struct Canvas {
    int w = 0, h = 0; double k = 1, ox = 0, oy = 0; vector<uint32_t> px;
    void size(int W_, int H_, double k_, double x, double y) { w = W_; h = H_; if (k != k_) glyphs.clear(); k = k_; ox = x; oy = y; px.assign((size_t)w * (size_t)h, 0xff000000u); }
    void put(int x, int y, Color c, float cover) { if (x < 0 || y < 0 || x >= w || y >= h) return; float a = c.a / 255 * cover; if (a <= 0) return; uint32_t&p = px[(size_t)y * (size_t)w + (size_t)x]; auto m = [&](int s, float v) { float o = (float)(p >> s & 255); return (uint32_t)lroundf(o + (v - o) * min(a, 1.f)) << s; }; p = 0xff000000u | m(16, c.r) | m(8, c.g) | m(0, c.b); }
    /// A box with round corners; `edge` > 0: only its outline, that wide.
    void box(Rect r, double rad, Color c, double edge = 0) {
        double x0 = ox + r.x * k, y0 = oy + r.y * k, W_ = r.w * k, H_ = r.h * k, R = min(rad * k, min(W_, H_) / 2), cx = x0 + W_ / 2, cy = y0 + H_ / 2, e = edge * k;
        for (int y = max(0, (int)floor(y0) - 1); y < min(h, (int)ceil(y0 + H_) + 1); y++) for (int x = max(0, (int)floor(x0) - 1); x < min(w, (int)ceil(x0 + W_) + 1); x++) {
            double dx = fabs(x + .5 - cx) - W_ / 2 + R, dy = fabs(y + .5 - cy) - H_ / 2 + R, d = hypot(max(dx, 0.), max(dy, 0.)) + min(max(dx, dy), 0.) - R; if (e > 0) d = fabs(d + e / 2) - e / 2; put(x, y, c, (float)std::clamp(.5 - d, 0., 1.)); } }
    void stroke(double ax, double ay, double bx, double by, double wide, Color c) {
        ax = ox + ax * k; ay = oy + ay * k; bx = ox + bx * k; by = oy + by * k; double t = max(1., wide * k) / 2, l = max(1e-9, (bx - ax) * (bx - ax) + (by - ay) * (by - ay));
        for (int y = (int)(min(ay, by) - t) - 1; y <= max(ay, by) + t + 1; y++) for (int x = (int)(min(ax, bx) - t) - 1; x <= max(ax, bx) + t + 1; x++) { double q = std::clamp(((x + .5 - ax) * (bx - ax) + (y + .5 - ay) * (by - ay)) / l, 0., 1.); put(x, y, c, (float)std::clamp(t + .5 - hypot(x + .5 - ax - q * (bx - ax), y + .5 - ay - q * (by - ay)), 0., 1.)); } }
};
static vector<int> letters(const string&s) { vector<int> v; const char*p = s.c_str(); size_t n = s.size(); while (n) { Uint32 c = SDL_StepUTF8(&p, &n); if (!c) break; v.push_back((int)c); } return v; }
static double advance(int f, double size, int a, int b) { int w, l; stbtt_GetCodepointHMetrics(&fonts[f].f, a, &w, &l); if (b) w += stbtt_GetCodepointKernAdvance(&fonts[f].f, a, b); return w * stbtt_ScaleForMappingEmToPixels(&fonts[f].f, (float)size); }
static double width(const vector<int>&v, double size, int f) { double x = 0; for (size_t i = 0; i < v.size(); i++) x += advance(f, size, v[i], i + 1 < v.size() ? v[i + 1] : 0); return x; }
enum Align { Left, Center }; enum Trim { End, Middle };
static void row(Canvas&g, vector<int> v, Rect r, double size, Color c, int f, Align al, Trim trim) {
    if (width(v, size, f) > r.w + .5) { size_t keep = v.size(); vector<int> o; do { keep--; o = v; size_t a = trim == Middle ? keep / 3 : keep, b = trim == Middle ? v.size() - (keep - a) : v.size(); o.assign(v.begin(), v.begin() + (long)a); o.push_back(0x2026); o.insert(o.end(), v.begin() + (long)b, v.end()); } while (keep && width(o, size, f) > r.w); v = o; }
    float sc = stbtt_ScaleForMappingEmToPixels(&fonts[f].f, (float)(size * g.k)); double x = g.ox + (r.x + (al == Center ? (r.w - width(v, size, f)) / 2 : 0)) * g.k; int base = (int)lround(g.oy + (r.y + r.h / 2 + size * .355) * g.k);
    for (size_t i = 0; i < v.size(); i++) { int q = (int)floor((x - floor(x)) * 4); auto key = std::make_tuple(f, (int)lround(size * 64), v[i], q); auto it = glyphs.find(key);
        if (it == glyphs.end()) { Glyph n; int x1, y1; stbtt_GetCodepointBitmapBoxSubpixel(&fonts[f].f, v[i], sc, sc, (float)q / 4, 0, &n.x, &n.y, &x1, &y1); n.w = x1 - n.x; n.h = y1 - n.y; if (n.w > 0 && n.h > 0) { n.a.resize((size_t)n.w * (size_t)n.h); stbtt_MakeCodepointBitmapSubpixel(&fonts[f].f, n.a.data(), n.w, n.h, n.w, sc, sc, (float)q / 4, 0, v[i]); } it = glyphs.emplace(key, std::move(n)).first; }
        const Glyph&n = it->second; for (int yy = 0; yy < n.h; yy++) for (int xx = 0; xx < n.w; xx++) if (uint8_t a = n.a[(size_t)yy * (size_t)n.w + (size_t)xx]) g.put((int)floor(x) + n.x + xx, base + n.y + yy, c, (float)a / 255); x += advance(f, size, v[i], i + 1 < v.size() ? v[i + 1] : 0) * g.k; } }
static void text(Canvas&g, const string&s, Rect r, double size, Color c, bool bold = false, Align al = Left, bool wrap = false, Trim trim = End) {
    vector<int> v = letters(s); int f = bold; if (!wrap) { row(g, v, r, size, c, f, al, trim); return; }
    double lh = size * 1.32; int most = max(1, (int)((r.h + 1) / lh)); size_t a = 0; for (int n = 0; a < v.size(); n++) { // words; the last line that fits ends with an ellipsis
        size_t e = a, cut = v.size(); double x = 0; if (n + 1 < most) for (size_t i = a; i < v.size(); i++) { if (v[i] == ' ') e = i; x += advance(f, size, v[i], 0); if (x > r.w) { cut = e > a ? e : max(i, a + 1); break; } }
        row(g, vector<int>(v.begin() + (long)a, v.begin() + (long)cut), {r.x, r.y + n * lh, r.w, lh}, size, c, f, al, End); if (n + 1 >= most) break; a = cut; while (a < v.size() && v[a] == ' ') a++; } }
struct Picture { int w = 0, h = 0; vector<uint8_t> d; }; static Picture art[3];
static const Picture&picture(int t) { Picture&p = art[t]; if (!p.w) { string f = slurp(own_dir() / (string("header-") + titles[t].id + ".jpg")); int n; if (stbi_uc*q = f.empty() ? nullptr : stbi_load_from_memory((const stbi_uc*)f.data(), (int)f.size(), &p.w, &p.h, &n, 3)) { p.d.assign(q, q + (size_t)p.w * (size_t)p.h * 3); stbi_image_free(q); } else p.w = p.h = 1, p.d = {8, 13, 31}; } return p; }
/// Fills R with the middle of the picture, faded into the background at its foot.
static void draw_art(Canvas&g, const Picture&p, Rect r, double fade) {
    double sw = min((double)p.w, p.h * r.w / r.h), sh = min((double)p.h, p.w * r.h / r.w), sx = (p.w - sw) / 2, sy = (p.h - sh) / 2; int x0 = (int)lround(g.ox + r.x * g.k), y0 = (int)lround(g.oy + r.y * g.k), W_ = (int)lround(r.w * g.k), H_ = (int)lround(r.h * g.k);
    for (int y = 0; y < H_; y++) for (int x = 0; x < W_; x++) { // the average of the picture's points under each point of the window
        double ax = sx + x * sw / W_, bx = max(ax + sw / W_, ax + 1), ay = sy + y * sh / H_, by = max(ay + sh / H_, ay + 1), c[3] = {0, 0, 0}, n = 0;
        for (int v = (int)ay; v < by && v < p.h; v++) for (int u = (int)ax; u < bx && u < p.w; u++) { double q = (min(bx, u + 1.) - max(ax, (double)u)) * (min(by, v + 1.) - max(ay, (double)v)); const uint8_t*s = &p.d[((size_t)v * (size_t)p.w + (size_t)u) * 3]; for (int i = 0; i < 3; i++) c[i] += s[i] * q; n += q; }
        if (n <= 0) continue; float t = (float)std::clamp((y - H_ + fade * g.k) / (fade * g.k), 0., 1.); auto m = [&](int i, float b) { float v = (float)(c[i] / n); return v + (b - v) * t; }; g.put(x0 + x, y0 + y, {m(0, back.r), m(1, back.g), m(2, back.b)}, 1); } }

// ---- the window
constexpr int TITLE = 10, MODE = 20, SHAPE = 30, SIZE_ = 40, WIDE = 41, SMOOTH = 42, UPSCALE = 43, FOLDER = 50, SAVES = 51, PLAY = 52, ACT = 60, RESET = 66, DEVICE = 67, PAD = 70, W = 740, H = 740, HEAD = 416, ROWS = 14;
static const int all[] = {TITLE, TITLE + 1, TITLE + 2, PAD, MODE, MODE + 1, SHAPE, SHAPE + 1, SHAPE + 2, SIZE_, WIDE, SMOOTH, UPSCALE, DEVICE, ACT, ACT + 1, ACT + 4, ACT + 2, ACT + 3, ACT + 5, RESET, FOLDER, SAVES, PLAY};
static Launcher*L; static SDL_Window*win; static SDL_Renderer*ren; static SDL_Texture*tex; static Canvas can; static int focus = PLAY, pressed, hover, listed = -1; static bool keys, dirty = true; static Uint32 CHOSEN;
static int menu; static bool browsing, controller; static fs::path here; static vector<fs::path> dirs; static int sel, top; // the control whose list is open; whether the controller's page is shown; a folder list for desktops without a folder dialog
static bool ready() { return L->state == Launcher::Ready && !L->busy(); }
static bool playable() { return ready() || (L->state == Launcher::Found && !L->busy()); }      // the button at the right: Play or Set Up
// The connected controllers, while the controller's page is shown and no game runs. They are only listed, never opened.
static vector<Pad> pads; static bool watching;
static void list_pads() {
    vector<Pad> v; int n = 0; SDL_JoystickID*id = watching ? SDL_GetGamepads(&n) : nullptr; for (int i = 0; id && i < n; i++) { char w[48]; int nth = pad_id(id, i, w, sizeof w); const char*q = SDL_GetGamepadNameForID(id[i]); string t = q && *q ? q : "Controller"; for (char&c : t) if ((unsigned char)c < 32) c = ' '; if (nth > 1) t += " (" + std::to_string(nth) + ")"; v.push_back({w, t}); }
    SDL_free(id); pads = v; dirty = true; }
static void watch_pads(bool on) { if (on == watching) return; watching = on && SDL_InitSubSystem(SDL_INIT_GAMEPAD); if (!on) SDL_QuitSubSystem(SDL_INIT_GAMEPAD); if (on) list_pads(); }
/// What the list of controllers offers: any, the connected ones, and the chosen one even when it isn't connected.
static vector<Pad> pad_choices() { vector<Pad> v = {{"", "Any controller"}}; v.insert(v.end(), pads.begin(), pads.end()); const Pad&c = L->s.pad; for (auto&p : v) if (p.id == c.id) return v; v.push_back({c.id, c.name + (watching ? " (not connected)" : "")}); return v; }
static int pad_now() { auto v = pad_choices(); int i = 0; while (v[(size_t)i].id != L->s.pad.id) i++; return i; }
static void choose_pad(int i) { auto v = pad_choices(); if (v[(size_t)i].id != L->s.pad.id) L->s.pad = i ? v[(size_t)i] : Pad{}; }
static bool is_act(int id) { return id >= ACT && id < ACT + NACT; }
static bool visible(int id) { int g = id / 10 * 10; if (g == MODE || g == SHAPE || g == SIZE_) return !controller; if (g == ACT) return controller; return id == PAD || id == TITLE || id == TITLE + 1 || id == TITLE + 2 ? true : id == PLAY ? playable() : id == SAVES ? ready() : id != FOLDER || L->state != Launcher::NotBuilt; }
static bool enabled(int id) { int g = id / 10 * 10; return visible(id) && !((g == SHAPE || id == SIZE_) && L->s.fullscreen) && !(id == RESET && L->s.original()); }
static Rect place(int id) {
    if (is_act(id)) { static const int col[NACT] = {0, 0, 1, 1, 0, 1}, line_[NACT] = {0, 1, 0, 1, 2, 2}; int a = id - ACT; return {col[a] ? 546. : 182., 517. + line_[a] * 34, 170, 27}; }
    if (id == RESET) return {W - 24 - 130, 482, 130, 27}; if (id == DEVICE) return {182, 482, 280, 27}; if (id == PAD) return {W - 24 - 170, 432, 170, 34};
    int n = id % 10; switch (id / 10 * 10) { case TITLE: return n == 2 ? Rect{240, 432, 124, 34} : Rect{24 + n * 108., 432, 104, 34}; case MODE: return {182 + n * 86., 517, 84, 27}; case SHAPE: return n == 0 ? Rect{142, 551, 100, 27} : n == 1 ? Rect{244, 551, 52, 27} : Rect{298, 551, 54, 27}; }
    switch (id) { case SIZE_: return {182, 585, 170, 27}; case WIDE: return {656, 517, 60, 27}; case SMOOTH: return {656, 551, 60, 27}; case UPSCALE: return {656, 585, 60, 27}; case SAVES: return {W - 24 - 208, 678, 98, 34}; case PLAY: return {W - 24 - 104, 678, 104, 34}; }
    return playable() ? Rect{W - 24. - (ready() ? 336 : 234), 678, 122, 34} : Rect{W - 24 - 190, 678, 190, 34}; }
static string dims(Size s) { return std::to_string(s.w) + " \u00d7 " + std::to_string(s.h); }
static const char*kinds[2] = {"The installed game\u2019s folder\u2026", "A CD image or a zip\u2026"};       // the shared version: what the player has. There is no dialog for both
static int menu_size() { return menu == FOLDER ? 2 : menu == SIZE_ ? (int)L->s.choices().size() : menu == DEVICE ? (int)pad_choices().size() : NBTN; }
static string menu_text(int i) { return menu == FOLDER ? (i && L->s.title != 2 ? "A zip of the game\u2026" : kinds[i]) : menu == SIZE_ ? dims(L->s.choices()[(size_t)i]) : menu == DEVICE ? pad_choices()[(size_t)i].name : btn_names[i]; }
static int menu_now() { auto&c = L->s.choices(); return menu == FOLDER ? -1 : menu == SIZE_ ? (int)(std::find(c.begin(), c.end(), L->s.window) - c.begin()) : menu == DEVICE ? pad_now() : L->s.button[menu - ACT]; }
static Rect menu_row(int i) { Rect r = place(menu); double w = menu == FOLDER ? 210 : r.w - 8; return {min(r.x + 4, W - 28 - w), r.y - 4 - menu_size() * 26 + i * 26, w, 26}; }
static Rect browse_row(int i) { return {60, 146. + i * 28, W - 120, 28}; }
static const Rect b_cancel{W - 60 - 236, 582, 100, 34}, b_choose{W - 60 - 126, 582, 126, 34};
static Color dim(Color c, float f) { return {c.r * f, c.g * f, c.b * f}; }
static void button(Canvas&g, Rect r, const string&t, bool on, bool off, bool down, bool over, bool ring, double size, bool bold) {
    Color f = on ? accent : soft; if (off) f = on ? Color{78, 38, 38} : Color{24, 29, 46}; else if (down) f = dim(f, .8f); else if (over) f = dim(f, 1.15f);
    g.box(r, 6, f); if (!on && !off) g.box(r, 6, line, 1); text(g, t, {r.x + 4, r.y, r.w - 8, r.h}, size, off ? Color{112, 118, 136} : white, bold, Center); if (ring) g.box(r.in(1.5), 5, white, 1.5); }
static void paint(Canvas&g) {
    const Settings&s = L->s; g.box({-g.ox / g.k, -g.oy / g.k, g.w / g.k, g.h / g.k}, 0, back); draw_art(g, picture(s.title), {0, 0, W, HEAD}, 40);
    if (controller) { text(g, "Controller", {24, 484, 300, 24}, 17, white, true); for (int a = 0; a < NACT; a++) { Rect r = place(ACT + a); text(g, act_name(a, s.title), {r.x - 158, r.y - 1, 150, 28}, 13.5, white); }
        text(g, string("The left stick steers, and Start opens the game\u2019s menu. In menus, A chooses and B goes back. A button that is taken already changes places.") + (s.pad.id.empty() ? "" : " The game uses only the chosen controller."), {24, 618, W - 48, 40}, 12.5, grey, false, Left, true); }
    else { text(g, "Display", {24, 484, 300, 24}, 17, white, true); text(g, "Graphics", {388, 484, 300, 24}, 17, white, true);
    text(g, "Mode", {24, 516, 150, 28}, 13.5, white); text(g, "Window shape", {24, 550, 150, 28}, 13.5, white); text(g, "Window size", {24, 584, 150, 28}, 13.5, white);
    text(g, "Widescreen races", {388, 516, 240, 28}, 13.5, white); text(g, "60 frames a second", {388, 550, 240, 28}, 13.5, white); text(g, "Upscale 2x", {388, 584, 240, 28}, 13.5, white); text(g, L->note(), {24, 618, W - 48, 40}, 12.5, grey, false, Left, true); }
    double right = ready() ? 336 : playable() ? 234 : 200, w = W - 48 - right - 12, y = 666; bool two = !L->error.empty() || !ready();
    if (ready()) { if (!two) y += 8; text(g, L->status(), {24, y, w, 18}, 13.5, white); text(g, L->folder, {24, y + 19, w, 16}, 11.5, grey, false, Left, false, Middle); if (two) text(g, L->error, {24, y + 37, w, 34}, 11.5, warm, false, Left, true); }
    else { text(g, L->status(), {24, y, w, L->error.empty() && !L->busy() ? 68. : 34.}, 12.5, white, false, Left, true); if (L->busy()) { g.box({24, 694, w, 6}, 3, soft); g.box({24, 694, max(6., w * L->at), 6}, 3, accent); } if (!L->error.empty()) text(g, L->error, {24, y + 36, w, 34}, 11.5, warm, false, Left, true); }
    for (int id : all) if (visible(id)) { Rect r = place(id); int group = id / 10 * 10, n = id - group; bool ring = keys && focus == id && !menu && !browsing, off = !enabled(id), over = hover == id && !browsing && !menu, down = pressed == id && over;
        if (id == WIDE || id == SMOOTH || id == UPSCALE) { bool on = id == WIDE ? s.widescreen : id == SMOOTH ? s.smooth : s.upscale; Rect q{r.x + r.w - 45, r.y + 2.5, 42, 22}; g.box(q, 11, over ? dim(on ? accent : soft, 1.15f) : on ? accent : soft); if (!on) g.box(q, 11, line, 1); g.box({on ? q.x + 23 : q.x + 3, q.y + 3, 16, 16}, 8, white); if (ring) g.box(q.in(-3), 14, white, 1.5); continue; }
        if (id == SIZE_ || id == DEVICE || is_act(id)) { button(g, r, "", false, off, down, over || menu == id, ring, 12.5, false); Color ink = off ? Color{112, 118, 136} : white; text(g, id == SIZE_ ? dims(s.window) : id == DEVICE ? pad_choices()[(size_t)pad_now()].name : string(btn_names[s.button[id - ACT]]), {r.x + 12, r.y, r.w - 30, r.h}, 12.5, ink); double cx = r.x + r.w - 15, cy = r.y + r.h / 2; g.stroke(cx - 4, cy - 2, cx, cy + 2, 1.5, ink); g.stroke(cx, cy + 2, cx + 4, cy - 2, 1.5, ink); continue; }
        bool on = group == TITLE ? s.title == n : group == MODE ? s.fullscreen == (n == 1) : group == SHAPE ? s.shown() == n : id == PLAY || (id == FOLDER && !playable() && !L->busy());
        string t = group == TITLE ? titles[n].name : group == MODE ? (n ? "Full screen" : "Window") : group == SHAPE ? (n ? shapes[n] : "4:3 (original)") : id == PAD ? (controller ? "Display and Graphics" : "Controller\u2026") : id == RESET ? "Original Buttons" : id == PLAY ? (L->state == Launcher::Found ? "Set Up" : "Play") : id == SAVES ? "Show Saves" : L->busy() ? "Cancel" : shared() ? (playable() ? "Change\u2026" : "Choose Your Copy\u2026") : ready() ? "Change Folder\u2026" : "Choose Game Folder\u2026";
        button(g, r, t, on, off, down, over, ring, group == TITLE || group == FOLDER || id == PAD ? 13.5 : 12.5, id == PLAY); }
    if (menu) { int c = menu_size(); Rect a = menu_row(0), m{a.x - 4, a.y - 4, a.w + 8, a.h * c + 8}; g.box(m, 7, soft); g.box(m, 7, line, 1); for (int i = 0; i < c; i++) { Rect r = menu_row(i); if (i == listed) g.box(r, 5, accent); text(g, menu_text(i), {r.x + 24, r.y, r.w - 24, r.h}, 12.5, white); if (i == menu_now()) g.box({r.x + 9, r.y + 10, 6, 6}, 3, white); } }
    if (browsing) { g.box({0, 0, W, H}, 0, {0, 0, 0, 150}); g.box({40, 60, W - 80, 576}, 10, back); g.box({40, 60, W - 80, 576}, 10, line, 1);
        text(g, string("Choose your ") + titles[s.title].name + (shared() ? ": its folder, a CD image or a zip" : string(" folder (the one with ") + titles[s.title].program + ")"), {60, 74, W - 120, 26}, 15, white, true); text(g, here, {60, 104, W - 120, 22}, 12.5, grey, false, Left, false, Middle);
        for (int i = 0; i < ROWS && top + i <= (int)dirs.size(); i++) { int n = top + i; Rect r = browse_row(i); if (n == sel) g.box({r.x - 6, r.y, r.w + 12, r.h}, 5, accent); text(g, n ? dirs[(size_t)n - 1].filename().string() : string("\u2039  Up one folder"), {r.x + 4, r.y, r.w - 8, r.h}, 13.5, white); }
        double all_ = (double)dirs.size() + 1; if (all_ > ROWS) g.box({W - 50, 146 + ROWS * 28. * top / all_, 4, ROWS * 28. * ROWS / all_}, 2, line);
        button(g, b_cancel, "Cancel", false, false, false, false, false, 13.5, false); button(g, b_choose, "Choose", true, false, false, false, false, 13.5, true); } }
static void show() {
    int w = 0, h = 0; SDL_GetWindowSizeInPixels(win, &w, &h); if (w < 16 || h < 16) return; double k = min(w / (double)W, h / (double)H); can.size(w, h, k, floor((w - W * k) / 2), floor((h - H * k) / 2)); paint(can);
    if (tex && (tex->w != w || tex->h != h)) { SDL_DestroyTexture(tex); tex = nullptr; } if (!tex) tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    SDL_UpdateTexture(tex, nullptr, can.px.data(), w * 4); SDL_RenderClear(ren); SDL_RenderTexture(ren, tex, nullptr, nullptr); SDL_RenderPresent(ren); dirty = false; }
static void refresh() { dirty = true; if (!enabled(focus)) focus = playable() ? PLAY : FOLDER; }
static bool is_copy(const fs::path&p) { for (const char*e : {".cue", ".iso", ".bin", ".zip"}) if (!strcasecmp(p.extension().c_str(), e)) return true; return false; }
static void enter(const fs::path&p) { here = p; dirs.clear(); sel = top = 0; for (auto&d : entries(p)) if (d.filename().string()[0] != '.' && (is_dir(d) || (shared() && is_copy(d)))) dirs.push_back(d); std::sort(dirs.begin(), dirs.end(), [](auto&a, auto&b) { return strcasecmp(a.filename().c_str(), b.filename().c_str()) < 0; }); dirty = true; }
static void browse() { fs::path p = ready() ? L->folder.parent_path() : home_dir(); if (!is_dir(p)) p = env("HOME"); browsing = true; enter(is_dir(p) ? p : fs::path("/")); }
static void SDLCALL chosen(void*, const char*const*list, int) { SDL_Event e = {}; e.type = CHOSEN; e.user.code = !list ? 2 : *list ? 1 : 0; if (!list) SDL_Log("folder dialog: %s", SDL_GetError()); if (list && *list) e.user.data1 = SDL_strdup(*list); SDL_PushEvent(&e); }    // (may come on another thread)
static void choose(bool file = false) {
    static const SDL_DialogFileFilter files[] = {{"CD images and zips", "cue;CUE;iso;ISO;bin;BIN;zip;ZIP"}};
    string t = string("Choose your ") + titles[L->s.title].name + (file ? "" : string(" folder (the one with ") + titles[L->s.title].program + ")"), at = ready() ? L->folder.parent_path() : home_dir(); SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, win); SDL_SetStringProperty(p, SDL_PROP_FILE_DIALOG_TITLE_STRING, t.c_str()); if (is_dir(at)) SDL_SetStringProperty(p, SDL_PROP_FILE_DIALOG_LOCATION_STRING, at.c_str()); if (file) { SDL_SetPointerProperty(p, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, (void*)files); SDL_SetNumberProperty(p, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 1); }
    SDL_ShowFileDialogWithProperties(file ? SDL_FILEDIALOG_OPENFILE : SDL_FILEDIALOG_OPENFOLDER, chosen, nullptr, p); SDL_DestroyProperties(p); }
static string url(const fs::path&p) { string o = "file://"; for (unsigned char c : p.string()) if (isalnum(c) || strchr("/-_.~", c)) o += (char)c; else { char t[4]; snprintf(t, 4, "%%%02X", c); o += t; } return o; }
static void command(int id) {
    Settings&s = L->s; if (L->game || !enabled(id)) return; int n = id % 10;
    if (id >= TITLE && id < TITLE + 3) { s.title = n; L->error.clear(); L->look(); } else if (id == MODE || id == MODE + 1) s.fullscreen = n == 1; else if (id >= SHAPE && id < SHAPE + 3) s.reshape(n); else if (id == WIDE) s.reshape(s.widescreen ? 0 : s.shape); else if (id == SMOOTH) s.smooth = !s.smooth; else if (id == UPSCALE) s.upscale = !s.upscale; else if (id == PAD) { controller = !controller; watch_pads(controller); refresh(); return; }
    else if (id == RESET) { for (int a = 0; a < NACT; a++) s.button[a] = a; focus = PAD; }
    else if (id == SIZE_ || id == DEVICE || is_act(id)) { menu = id; listed = menu_now(); refresh(); return; }
    else if (id == FOLDER) { if (L->busy()) L->cancel(); else if (shared()) { menu = FOLDER; listed = 0; refresh(); } else choose(); return; } else if (id == SAVES) { std::error_code e; fs::create_directories(L->saves(), e); if (!SDL_OpenURL(url(L->saves()).c_str())) L->error = "The saves are in " + L->saves().string() + "."; refresh(); return; }
    else if (id == PLAY) { if (L->state == Launcher::Found) { L->convert(L->folder); refresh(); return; } if (L->play()) { SDL_HideWindow(win); watch_pads(false); } refresh(); return; }
    L->save(); refresh(); }
static void pick(int i) { if (menu == FOLDER) { menu = 0; refresh(); if (i >= 0) choose(i == 1); return; }
    if (i >= 0 && i < menu_size()) { if (menu == SIZE_) L->s.window = L->s.choices()[(size_t)i]; else if (menu == DEVICE) choose_pad(i); else L->s.assign(menu - ACT, i); L->save(); } menu = 0; refresh(); }
static void accept_dir() { browsing = false; L->use(sel > 0 ? dirs[(size_t)sel - 1] : here); refresh(); }
static void open_row() { if (sel > 0 && !is_dir(dirs[(size_t)sel - 1])) accept_dir(); else if (sel > 0) enter(fs::path(dirs[(size_t)sel - 1])); else if (here.has_relative_path()) enter(here.parent_path()); }
static void key(const SDL_KeyboardEvent&e) {
    SDL_Keycode k = e.key; dirty = true; bool go = k == SDLK_RETURN || k == SDLK_KP_ENTER, act = go || k == SDLK_SPACE; int step = k == SDLK_DOWN || k == SDLK_RIGHT ? 1 : k == SDLK_UP || k == SDLK_LEFT ? -1 : 0;
    if (browsing) { int n = (int)dirs.size(); if (k == SDLK_ESCAPE) browsing = false; else if (k == SDLK_BACKSPACE) { sel = 0; open_row(); } else if (k == SDLK_RIGHT || k == SDLK_LEFT) { if (k == SDLK_LEFT) sel = 0; open_row(); } else if (step) sel = std::clamp(sel + step, 0, n); else if (k == SDLK_PAGEDOWN || k == SDLK_PAGEUP) sel = std::clamp(sel + (k == SDLK_PAGEDOWN ? ROWS : -ROWS), 0, n); else if (go) accept_dir(); top = std::clamp(top, max(0, sel - ROWS + 1), sel); return; }
    if (menu) { int n = menu_size(); if (k == SDLK_ESCAPE || k == SDLK_TAB) menu = 0; else if (step) listed = (listed + step + n) % n; else if (act) pick(listed); return; }
    keys = true; int n = (int)std::size(all), i = (int)(std::find(all, all + n, focus) - all), group = focus / 10 * 10;
    if (k == SDLK_TAB) { int d = e.mod & SDL_KMOD_SHIFT ? n - 1 : 1; do i = (i + d) % n; while (!enabled(all[i])); focus = all[i]; }
    else if (step) { for (int j = 0; j < n; j++) { i = (i + step + n) % n; if (all[i] / 10 * 10 == group && enabled(all[i])) break; } if (all[i] / 10 * 10 == group) focus = all[i]; if (group < SIZE_) command(focus); }
    else if (k == SDLK_SPACE) command(focus); else if (go) command(focus >= FOLDER || focus == SIZE_ ? focus : playable() ? PLAY : FOLDER); }
static void mouse(const SDL_Event&e) {
    double d = SDL_GetWindowPixelDensity(win), x, y; auto at = [&](float a, float b) { x = (a * d - can.ox) / can.k; y = (b * d - can.oy) / can.k; };
    if (e.type == SDL_EVENT_MOUSE_WHEEL) { if (browsing) { top = std::clamp(top - (int)lroundf(e.wheel.y * 3), 0, max(0, (int)dirs.size() + 1 - ROWS)); dirty = true; } return; }
    if (e.type == SDL_EVENT_MOUSE_MOTION) at(e.motion.x, e.motion.y); else at(e.button.x, e.button.y); bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == 1, up = e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == 1;
    if (browsing) { if (down) { if (b_cancel.has(x, y)) browsing = false; else if (b_choose.has(x, y)) { accept_dir(); return; } else for (int i = 0; i < ROWS && top + i <= (int)dirs.size(); i++) if (browse_row(i).has(x, y)) { sel = top + i; if (!sel || e.button.clicks > 1) open_row(); break; } dirty = true; } return; }
    if (menu) { int on = -1; for (int i = 0; i < menu_size(); i++) if (menu_row(i).has(x, y)) on = i; if (on >= 0 && on != listed) { listed = on; dirty = true; } if (down) { if (on >= 0) pick(on); else { menu = 0; dirty = true; } } return; }
    int on = 0; for (int id : all) if (enabled(id) && place(id).has(x, y)) on = id; if (on != hover) { hover = on; dirty = true; }
    if (down) { pressed = on; if (on) focus = on; keys = false; dirty = true; } if (up) { int p = pressed; pressed = 0; dirty = true; if (p && p == on) command(p); } }
static bool handle(const SDL_Event&e) {
    if (e.type == CHOSEN) { if (e.user.code == 1) L->use((const char*)e.user.data1); else if (e.user.code == 2) browse(); SDL_free(e.user.data1); refresh(); return true; }
    switch (e.type) {
    case SDL_EVENT_QUIT: return false;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return L->game != nullptr;
    case SDL_EVENT_KEY_DOWN: key(e.key); break;
    case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_WHEEL: mouse(e); break;
    case SDL_EVENT_GAMEPAD_ADDED: case SDL_EVENT_GAMEPAD_REMOVED: if (watching) { if (menu == DEVICE) menu = 0; list_pads(); } break;
    case SDL_EVENT_DROP_FILE: L->use(e.drop.data); menu = 0; browsing = false; refresh(); break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: if (!L->game) { L->look(); refresh(); } break;      // a drive connected or removed meanwhile
    case SDL_EVENT_WINDOW_EXPOSED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_SHOWN: case SDL_EVENT_RENDER_TARGETS_RESET: dirty = true; break; }
    return true; }
/// The game has ended: back to choose another one or to quit.
static bool after_game() { if (!L->ended()) return false; watch_pads(controller); SDL_ShowWindow(win); SDL_RaiseWindow(win); refresh(); return true; }
/// GNOME leaves title bars to the programs. Without the library that draws them (part of Ubuntu's desktop) the window goes through XWayland, where GNOME draws them.
static void title_bars() {
    if (!env("SDL_VIDEO_DRIVER").empty() || !env("SDL_VIDEODRIVER").empty() || env("WAYLAND_DISPLAY").empty() || env("DISPLAY").empty() || env("XDG_CURRENT_DESKTOP").find("GNOME") == string::npos) return;
    void*d = dlopen("libdecor-0.so.0", RTLD_LAZY); if (d) dlclose(d); bool plug = false; for (const char*p : {"/usr/lib/x86_64-linux-gnu/libdecor/plugins-1", "/usr/lib64/libdecor/plugins-1", "/usr/lib/libdecor/plugins-1"}) if (!entries(p).empty()) plug = true;
    if (!d || !plug) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "SDL_VIDEO_DRIVER", "x11", true); }
static void surroundings() { title_bars(); SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "SDL_APP_ID", "screamer", true); }      // (the games inherit the environment)
static bool open_window() {
    surroundings(); SDL_SetAppMetadata("Screamer", "1.1.2", "screamer"); SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "Screamer: no display (%s)\n", SDL_GetError()); return false; } CHOSEN = SDL_RegisterEvents(1); x11_errors();
    if (!fonts[0].load(own_dir() / "Roboto-Regular.ttf") || !fonts[1].load(own_dir() / "Roboto-Bold.ttf")) { fprintf(stderr, "Screamer: its fonts are missing\n"); return false; }
    SDL_DisplayID d = SDL_GetPrimaryDisplay(); double k = max(1.f, SDL_GetDisplayContentScale(d)); SDL_Rect u; if (SDL_GetDisplayUsableBounds(d, &u) && u.h > 300) k = min(k, min((u.h - 48) / (double)H, u.w / (double)W));     // less on a display too low for the whole window
    win = SDL_CreateWindow("Screamer", (int)lround(W * k), (int)lround(H * k), SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN); if (win) ren = SDL_CreateRenderer(win, nullptr); if (!ren && win) ren = SDL_CreateRenderer(win, "software"); if (!ren) { fprintf(stderr, "Screamer: no window (%s)\n", SDL_GetError()); return false; }
    if (SDL_Surface*i = SDL_LoadSurface((own_dir() / "icon.png").c_str())) { SDL_SetWindowIcon(win, i); SDL_DestroySurface(i); } focus = playable() ? PLAY : FOLDER; SDL_ShowWindow(win); return true; }
#ifdef SHARE_TEST
#include "../tests/share_test.cpp"
#elif defined(LAUNCHER_TEST)
#include "../tests/launcher_test_linux.cpp"
#else
/// Started by another launcher (recomplauncher.json): --play=screamer1|screamer2|rally --game=FOLDER starts that game at once, without the window, and
/// ends with it. The settings are those of Screamer.ini, which is only read. -1: no game was asked for; 20: it can't be started.
/// Converts the game if that hasn't been done, without a window; tells how far it is.
static bool set_up(Launcher&l, int t, const fs::path&copy) {
    l.s.title = t; fs::path f = play_folder(copy, t); if (is_converted(t) && !f.empty()) { l.s.folder[t] = f.string(); return true; }
    if (copy.empty()) { l.look(); return l.state == Launcher::Ready; }
    l.convert(copy); while (l.busy()) { if (l.step() && l.busy()) { printf("progress %.2f %s\n", l.at, l.what.c_str()); fflush(stdout); } SDL_Delay(50); } return l.error.empty(); }
/// --prepare --screamer1=COPY --screamer2=COPY --rally=COPY (each if wanted): only the set-up, for another launcher.
static int prepare(const string (&copy)[3]) {
    Launcher l; l.keep = false; for (int t = 0; t < 3; t++) if (shared() && !copy[t].empty() && !set_up(l, t, copy[t])) { printf("wrong-input %s %s\n", titles[t].id, l.error.c_str()); return 20; }
    printf("progress 1 Already built\n"); return 0; }
static int direct(int n, char**a) {
    { string copy[3]; bool only = false; for (int i = 1; i < n; i++) { string x = a[i]; if (x == "--prepare") only = true; for (int t = 0; t < 3; t++) if (x.starts_with(string("--") + titles[t].id + "=")) copy[t] = x.substr(strlen(titles[t].id) + 3); } if (only) return prepare(copy); }
    string id, dir; for (int i = 1; i < n; i++) { string x = a[i]; if (x.starts_with("--play=")) id = x.substr(7); else if (x.starts_with("--game=")) dir = x.substr(7); } if (id.empty()) return -1;
    Launcher l; l.keep = false; int t = 0; while (t < 3 && titles[t].id != id) t++;
    if (t < 3) { l.s.title = t; if (!dir.empty()) l.s.folder[t] = dir; if (env("RECOMPLAUNCHER_MODE") == "bigpicture") l.s.fullscreen = true; surroundings(); int code = 0; bool ok = !shared() || set_up(l, t, l.s.folder[t]); if (ok && l.play(false)) { SDL_WaitProcess(l.game, true, &code); return code < 0 ? 128 - code : code; } }
    string why = t == 3 ? "There is no game called \u201c" + id + "\u201d." : l.error.empty() ? l.status() : l.error; fprintf(stderr, "%s\n", why.c_str()); std::ofstream(l.log, std::ios::app) << why << "\n"; return 20; }
int main(int n, char**a) {
    if (int r = direct(n, a); r != -1) return r;
    Launcher la; L = &la; if (!open_window()) return 1; SDL_Event e;
    for (;;) { if (SDL_WaitEventTimeout(&e, L->game || L->busy() ? 100 : 1000)) do if (!handle(e)) { L->cancel(); SDL_Quit(); return 0; } while (SDL_PollEvent(&e)); after_game(); if (L->step()) refresh(); if (dirty && !L->game) show(); } }
#endif
