// The Windows launcher: the same choices, texts and settings file as launcher/*.swift. The controls are ordinary buttons that
// draw themselves, so Tab, arrow keys and screen readers work.
#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <objidl.h>
#include <bcrypt.h>
#include <dwmapi.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
using std::min; using std::max;
#include <gdiplus.h>
namespace fs = std::filesystem;
using std::string, std::wstring, std::vector;

// ---- the games
struct Title { const char*id; const wchar_t*name, *program, *sha; };
static const Title titles[3] = {
    {"screamer1", L"Screamer", L"STARTH.EXE", L"1246afc95463f96598d5fee764fc99c847b6d3e0bf8ca2268bd362c664bb28a3"},
    {"screamer2", L"Screamer 2", L"S2_3DFX.EXE", L"e6c24c84650938f2baee5f4b571baa45bb09a93ba12dd24e3e1d2cefd9b6f3ec"},
    {"rally", L"Screamer Rally", L"STRT3FX.EXE", L"9eac6e12ab309389bdda019cfa695bfbbc791fbda1a4634464a444fce35165d1"}};
static const wchar_t*shapes[3] = {L"4:3", L"16:9", L"16:10"};
struct Size { int w, h; bool operator==(const Size&) const = default; };
static const vector<Size> sizes[3] = {
    {{640, 480}, {960, 720}, {1280, 960}, {1600, 1200}},
    {{960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}},
    {{960, 600}, {1280, 800}, {1440, 900}, {1680, 1050}, {1920, 1200}}};

static wstring wide(const string&s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); wstring w((size_t)n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
static string utf8(const wstring&w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); string s((size_t)n, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }
static wstring env(const wchar_t*n) { wchar_t b[2048]; DWORD k = GetEnvironmentVariableW(n, b, 2048); return k && k < 2048 ? wstring(b, k) : L""; }
static fs::path own_dir() { wchar_t b[2048]; DWORD n = GetModuleFileNameW(nullptr, b, 2048); return fs::path(wstring(b, n)).parent_path(); }
static fs::path support() {
    static fs::path p = [] {
        wstring e = env(L"SCREAMER_SUPPORT"); if (e.empty()) e = env(L"RECOMPLAUNCHER_DATA"); fs::path d = e;      // (the second: the folder another launcher wants everything kept in)
        if (e.empty()) { PWSTR s = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &s))) d = fs::path(s) / L"Screamer"; CoTaskMemFree(s); }
        std::error_code ec; fs::create_directories(d, ec); return d; }();
    return p;
}

// ---- Screamer.ini. Lines it doesn't know about are kept as they are.
struct Ini {
    fs::path file; vector<string> lines;
    static string trim(const string&s) { size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == string::npos ? "" : s.substr(a, b - a + 1); }
    static bool same(const string&a, const string&b) { return _stricmp(a.c_str(), b.c_str()) == 0; }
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
    bool save() const { fs::path t = file; t += L".new"; { std::ofstream o(t, std::ios::trunc); for (auto&l : lines) o << l << "\n"; if (!o.flush()) return false; } return MoveFileExW(t.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING) != 0; }
};

// What a controller's buttons can do in a race; steering is always the left stick. The games' own third key: Screamer's car has a CD player, the other two a mirror.
constexpr int NACT = 6, NBTN = 11;
static const char*act_ids[NACT] = {"accelerate", "brake", "gearup", "geardown", "view", "extra"}, *btn_ids[NBTN] = {"rt", "lt", "rb", "lb", "y", "x", "a", "b", "ls", "rs", "back"};      // the first six are the original ones
static const wchar_t*btn_names[NBTN] = {L"Right trigger", L"Left trigger", L"Right shoulder", L"Left shoulder", L"Y / Triangle", L"X / Square", L"A / Cross", L"B / Circle", L"Left stick press", L"Right stick press", L"Back / Share"};
static const wchar_t*act_name(int a, int title) { static const wchar_t*n[NACT] = {L"Accelerate", L"Brake", L"Gear up", L"Gear down", L"Change view", L"Rear-view mirror"}; return a == 5 && title == 0 ? L"CD player" : n[a]; }

/// A connected controller, as the games' --pads tells it.
struct Pad { string id; wstring name; };

struct Settings {
    int title = 0, shape = 1; wstring folder[3]; bool fullscreen = false, widescreen = true, smooth = true, upscale = false; Size window = {1280, 720}; int button[NACT] = {0, 1, 2, 3, 4, 5}; Pad pad;      // pad: the only controller the games use (no id: any), with its name for when it isn't connected
    int shown() const { return widescreen ? shape : 0; }     // shape: the last wide one, which switching widescreen back on returns to
    const vector<Size>&choices() const { return sizes[shown()]; }
    void load(const Ini&ini) {
        for (int i = 0; i < 3; i++) { if (ini.get("launcher", "game") == titles[i].id) title = i; folder[i] = wide(ini.get(titles[i].id, "folder")); if (i && ini.get("video", "shape") == utf8(shapes[i])) shape = i; }
        fullscreen = ini.flag("video", "fullscreen", fullscreen); widescreen = ini.flag("video", "widescreen", widescreen); smooth = ini.flag("video", "smooth", smooth); upscale = ini.flag("video", "upscale", upscale);
        for (int a = 0; a < NACT; a++) for (int b = 0; b < NBTN; b++) if (ini.get("controller", act_ids[a]) == btn_ids[b]) button[a] = b;
        pad = {ini.get("controller", "use"), wide(ini.get("controller", "name"))};
        Size s; if (sscanf(ini.get("video", "window").c_str(), "%dx%d", &s.w, &s.h) == 2) window = s;
        auto&c = choices(); if (std::find(c.begin(), c.end(), window) == c.end()) window = c[1];
    }
    void store(Ini&ini) const {
        ini.set("launcher", "game", titles[title].id); for (int i = 0; i < 3; i++) if (!folder[i].empty()) ini.set(titles[i].id, "folder", utf8(folder[i]));
        ini.set("video", "fullscreen", fullscreen ? "1" : "0"); ini.set("video", "widescreen", widescreen ? "1" : "0"); ini.set("video", "shape", utf8(shapes[shape]));
        ini.set("video", "window", std::to_string(window.w) + "x" + std::to_string(window.h)); ini.set("video", "smooth", smooth ? "1" : "0"); ini.set("video", "upscale", upscale ? "1" : "0");
        for (int a = 0; a < NACT; a++) ini.set("controller", act_ids[a], btn_ids[button[a]]);
        ini.set("controller", "use", pad.id); ini.set("controller", "name", utf8(pad.name));
    }
    /// The action that had the button until now gets the other one, so that no button does two things.
    void assign(int a, int b) { for (int o = 0; o < NACT; o++) if (o != a && button[o] == b) button[o] = button[a]; button[a] = b; }
    bool original() const { for (int a = 0; a < NACT; a++) if (button[a] != a) return false; return true; }
    string buttons() const { string o; for (int a = 0; a < NACT; a++) o += string(a ? "," : "") + act_ids[a] + "=" + btn_ids[button[a]]; return o; }
    void reshape(int s) { auto&a = choices(); size_t i = (size_t)(std::find(a.begin(), a.end(), window) - a.begin()); if (i >= a.size()) i = 1; widescreen = s != 0; if (s) shape = s; auto&b = choices(); window = b[min(i, b.size() - 1)]; } // another shape keeps the closest size
};

// ---- the game folders
static bool there(const fs::path&p) { std::error_code e; return fs::exists(p, e); }
static bool is_dir(const fs::path&p) { std::error_code e; return fs::is_directory(p, e); }
static wstring sha256(const fs::path&p) {
    std::ifstream f(p, std::ios::binary); if (!f) return L""; string d((std::istreambuf_iterator<char>(f)), {}); BYTE h[32]; BCRYPT_ALG_HANDLE a; if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return L"";
    BCRYPT_HASH_HANDLE k = nullptr; bool ok = BCryptCreateHash(a, &k, nullptr, 0, nullptr, 0, 0) >= 0 && BCryptHashData(k, (PUCHAR)d.data(), (ULONG)d.size(), 0) >= 0 && BCryptFinishHash(k, h, 32, 0) >= 0; if (k) BCryptDestroyHash(k); BCryptCloseAlgorithmProvider(a, 0); if (!ok) return L"";
    wstring s; for (BYTE b : h) { wchar_t t[3]; swprintf(t, 3, L"%02x", b); s += t; } return s;
}
static wstring last(const fs::path&p) { wstring n = p.filename().wstring(); return n.empty() ? p.wstring() : n; }
static wstring quoted(const fs::path&p) { return L"\u201c" + last(p) + L"\u201d"; }
/// Screamer and Screamer 2 ask for their CD, as Rally does (which the converter sees to): is there an image the game's program will find (runtime/cd.c)?
static bool has_cd(const fs::path&f) {
    std::error_code e; for (auto i = fs::directory_iterator(f, fs::directory_options::skip_permission_denied, e); !e && i != fs::directory_iterator(); i.increment(e)) { std::error_code b; const fs::path&p = i->path(); wstring x = p.extension().wstring(); if ((_wcsicmp(x.c_str(), L".cue") && _wcsicmp(x.c_str(), L".dat") && _wcsicmp(x.c_str(), L".inst")) || !fs::is_regular_file(p, b) || fs::file_size(p, b) >= 8192) continue;
        std::ifstream o(p, std::ios::binary); string s((std::istreambuf_iterator<char>(o)), {}); size_t a = s.find("FILE"), q = a == string::npos ? a : s.find('"', a), z = q == string::npos ? q : s.find('"', q + 1); if (z == string::npos || s.find("TRACK", z) == string::npos) continue;
        string n = s.substr(q + 1, z - q - 1); n = n.substr(n.find_last_of('\\') + 1); if (!n.empty() && there(f / wide(n))) return true; }
    return false; }
static wstring no_cd(const fs::path&f, int t) { return t > 1 || has_cd(f) ? L"" : quoted(f) + L" is incomplete: its CD image is missing, and the game asks for its CD. Choose the whole installed GOG game, with " + (t ? L"GAME.GOG and GAME.DAT." : L"SCREAM.GOG and SCREAM.DAT."); }
/// Empty: this is the game. Otherwise why not.
static wstring check(const fs::path&f, int t) {
    const Title&g = titles[t]; if (!there(f / g.program)) return quoted(f) + L" is incomplete: " + g.program + L" is missing.";
    if (sha256(f / g.program) != g.sha) return quoted(f) + L" is another version of " + g.name + L" (" + g.program + L" differs). This launcher only runs the version it was built from.";
    if (!is_dir(f / L"GFX") || !is_dir(f / L"DATA")) return quoted(f) + L" is incomplete: its GFX or DATA folder is missing.";
    return no_cd(f, t);
}
static fs::path program(int t) { return own_dir() / L"program" / (wide(titles[t].id) + L".exe"); }

// ---- the shared version holds no game code: `convert` (convert/) makes it from the player's copy, once
static fs::path converter() { return own_dir() / L"program" / L"convert.exe"; }
static bool shared() { static const bool y = there(converter()); return y; }
static fs::path converted_dir() { return support() / "Converted"; }
/// What the converter unpacks: Rally from its CD, or a game from a zip.
static fs::path unpacked(int t) { return converted_dir() / titles[t].id; }
static bool is_converted(int t) {      // by this version of the converter
    auto word = [](const fs::path&p) { std::ifstream f(p); string w; f >> w; return w; }; static const string stamp = word(converter().replace_extension(".stamp")); string id = titles[t].id;
    return !stamp.empty() && word(converted_dir() / (id + ".made")) == stamp && there(converted_dir() / (id + ".code")) && there(converted_dir() / (id + ".bin")); }
/// Where the converter found the game when that is deeper inside the copy, as in GOG's Mac app: two lines, the copy and the folder.
static fs::path from_file(int t) { return converted_dir() / (string(titles[t].id) + ".from"); }
static fs::path deeper(const fs::path&copy, int t) { std::ifstream f(from_file(t), std::ios::binary); string a, b; return std::getline(f, a) && std::getline(f, b) && !copy.empty() && a == utf8(copy.wstring()) ? fs::path(wide(b)) : fs::path(); }
/// The folder to play from when the player's copy is COPY (a folder, or something that has been unpacked). Empty: none.
static fs::path play_folder(const fs::path&copy, int t) { for (const fs::path&p : {copy, deeper(copy, t), unpacked(t)}) if (!p.empty() && is_dir(p) && check(p, t).empty()) return p; return {}; }

struct Launcher {
    enum State { NotBuilt, None, Gone, Unsupported, Found, Ready };      // Found: right, but not converted for this computer yet (the shared version)
    Settings s; State state = None; wstring why, error; fs::path folder; HANDLE game = nullptr; DWORD pid = 0;
    fs::path ini = support() / L"Screamer.ini", log = support() / L"game.log";
    Launcher() { s.load(Ini(ini)); look(); }
    fs::path saves() const { return support() / titles[s.title].name; }
    /// A folder with the game's name beside the launcher or beside another game's folder.
    wstring guess(int t) const { vector<fs::path> p = {own_dir(), own_dir().parent_path()}; for (auto&f : s.folder) if (!f.empty()) p.push_back(fs::path(f).parent_path()); for (auto&d : p) { fs::path f = d / titles[t].name; if (there(f / titles[t].program) && check(f, t).empty()) return f.wstring(); } return shared() ? play_folder({}, t).wstring() : L""; }
    void look() {
        int t = s.title; why.clear(); if (!there(program(t))) { state = NotBuilt; return; }
        wstring p = s.folder[t].empty() ? guess(t) : s.folder[t]; if (p.empty()) { state = None; return; }
        folder = p; if (!there(folder / titles[t].program)) { wstring g = guess(t); if (g.empty()) { state = Gone; return; } folder = p = g; }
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
        if (ok && !came.empty() && !(error = no_cd(wide(came), made)).empty()) {} else if (ok && !came.empty()) { std::ofstream(from_file(made), std::ios::binary) << utf8(source.wstring()) << "\n" << came << "\n"; s.folder[made] = wide(came); if (keep) save(); } else if (!stopped) error = wide(wrong.empty() ? "The conversion stopped unexpectedly." : wrong); look(); }
    /// Makes the shown game's program from the player's copy. A copy that doesn't fit never replaces a working one.
    void convert(const fs::path&copy) {
        if (busy() || game) return; error.clear(); heard.clear(); came.clear(); wrong.clear(); stopped = false; at = 0; what = "Checking your copy"; made = s.title; source = copy; if (there(copy / titles[made].program) && !(error = no_cd(copy, made)).empty()) return;
        if (!start(copy)) error = wide("Couldn\u2019t start the conversion."); }
    HANDLE conv = nullptr, conv_out = nullptr;
    bool start(const fs::path&copy) {
        SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE}; HANDLE r, w; if (!CreatePipe(&r, &w, &sa, 0)) return false; SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOW si = {}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = w; PROCESS_INFORMATION pi = {}; wstring c = quote(converter().wstring()) + L" " + wide(titles[made].id) + L" " + quote(copy.wstring()) + L" " + quote(converted_dir().wstring());
        BOOL ok = CreateProcessW(converter().c_str(), c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi); CloseHandle(w); if (!ok) { CloseHandle(r); return false; }
        CloseHandle(pi.hThread); conv = pi.hProcess; conv_out = r; return true; }
    /// True when there is something new to show.
    bool step() {
        if (!busy()) return false; bool over = WaitForSingleObject(conv, 0) == WAIT_OBJECT_0; double was = at; string text = what; char b[4096]; DWORD n = 0; while (PeekNamedPipe(conv_out, nullptr, 0, nullptr, &n, nullptr) && n && ReadFile(conv_out, b, sizeof b, &n, nullptr) && n) hear(b, n);
        if (!over) return at != was || what != text; DWORD code = 1; GetExitCodeProcess(conv, &code); CloseHandle(conv); CloseHandle(conv_out); conv = conv_out = nullptr; finish(!code); return true; }
    void cancel() { if (busy()) { stopped = true; TerminateProcess(conv, 1); } }
    void save() { Ini f(ini); s.store(f); if (!f.save()) error = L"Couldn\u2019t save the settings in " + ini.wstring() + L"."; }
    /// Takes the folder, or the one inside it that holds a game. A wrong one never replaces a working one.
    void use(fs::path top) {
        if (game || busy()) return; error.clear(); top.make_preferred();
        if (shared()) { for (int t = 0; t < 3; t++) if (check(top, t).empty()) s.title = t; convert(top); return; }      // a game's folder selects its game; anything else is looked through for the game shown
        if (!is_dir(top)) top = top.parent_path(); vector<fs::path> all = {top}; std::error_code ec;
        for (auto i = fs::directory_iterator(top, fs::directory_options::skip_permission_denied, ec); !ec && i != fs::directory_iterator(); i.increment(ec)) if (is_dir(i->path())) all.push_back(i->path());
        wstring no; int order[3] = {s.title, 0, 0}, n = 1; for (int i = 0; i < 3; i++) if (i != s.title) order[n++] = i;      // the game shown first
        for (int t : order) if (there(program(t))) for (auto&f : all) if (there(f / titles[t].program)) { wstring w = check(f, t); if (w.empty()) { s.folder[t] = f.wstring(); s.title = t; save(); look(); return; } if (no.empty()) no = w; }
        error = no.empty() ? quoted(top) + L" is not a " + titles[s.title].name + L" folder: it has no " + titles[s.title].program + L"." : no;
    }
    static wstring quote(const wstring&a) { wstring o = L"\""; size_t b = 0; for (wchar_t c : a) { if (c == L'\\') { b++; continue; } o.append(c == L'"' ? b * 2 + 1 : b, L'\\'); b = 0; o += c; } o.append(b * 2, L'\\'); return o + L"\""; }
    wstring command() const {
        wstring w = std::to_wstring(s.window.w) + L"x" + std::to_wstring(s.window.h), shape = shapes[s.shown()];
        wstring c = quote(program(s.title).wstring()) + L" --game " + quote(folder.wstring()) + L" --save " + quote(saves().wstring()) + L" --log " + quote(log.wstring()) + L" --fps " + (s.smooth ? L"60" : L"original") + (shared() ? L" --image " + quote((converted_dir() / (string(titles[s.title].id) + ".bin")).wstring()) : L"") + (s.upscale ? L" --upscale" : L"") + (s.original() ? L"" : L" --pad " + wide(s.buttons())) + (s.pad.id.empty() ? L"" : L" --controller " + quote(wide(s.pad.id)));
        c += s.fullscreen ? wstring(L" --fullscreen --aspect ") + (s.widescreen ? L"screen" : L"4:3") : L" --window " + w + L" --aspect " + shape;
        wstring x = env(L"SCREAMER_ARGS"); return x.empty() ? c : c + L" " + x;      // (tests)
    }
    bool play(bool keep = true) {
        if (game || busy()) return false; look(); if (state != Ready) return false; if (keep) save(); error.clear(); std::error_code ec; fs::create_directories(saves(), ec);
        wstring c = command(); STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(program(s.title).c_str(), c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { error = L"Couldn\u2019t start the game (error " + std::to_wstring(GetLastError()) + L")."; return false; }
        CloseHandle(pi.hThread); game = pi.hProcess; pid = pi.dwProcessId; return true;
    }
    void ended() { DWORD code = 0; GetExitCodeProcess(game, &code); CloseHandle(game); game = nullptr; look(); if (code) error = L"The game stopped unexpectedly. Its log is " + log.wstring() + L"."; }
    wstring status() const {
        const Title&g = titles[s.title]; if (busy()) return wide(what) + L"\u2026 This is only needed once.";
        switch (state) {
        case Ready: return L"Ready to play";
        case Found: return wstring(L"Your copy of ") + g.name + L" is here. It has to be set up once for this computer, which takes less than a minute.";
        case NotBuilt: return wstring(g.name) + L" isn\u2019t part of this folder: " + program(s.title).filename().wstring() + L" is missing from \u201cprogram\u201d.";
        case None: if (shared()) return wstring(L"Choose your own ") + g.name + (s.title == 2 ? L": its CD image (.cue or .iso), or a zip of it." : L": the installed GOG game, for Windows or Mac, or a zip of it.");
            return wstring(L"Choose your own ") + g.name + L" folder, the one with " + g.program + L", to play.";
        case Gone: return L"The game folder isn\u2019t there any more: " + folder.wstring() + L". Is its drive connected?";
        default: return why; }
    }
    wstring note() const { return wstring(s.widescreen ? L"Races show more of the track at the sides. Menus stay 4:3. " : L"Everything is shown in 4:3, as on DOS. ") + (s.smooth ? L"Races run at 60 frames a second." : L"Races run at the original rate: 50 steps a second, 33 in Rally.") + (!s.upscale ? L"" : s.title == 0 ? L" The whole picture is redrawn at twice its size." : L" Textures are redrawn at twice their size."); }
};

// ---- the connected controllers: a game's program tells which ones it sees, so that both mean the same. It ends when its input is closed
static vector<Pad> pads; static HANDLE pads_in; static HWND pads_to; constexpr UINT PADS = WM_APP + 1; constexpr UINT_PTR STEP = 1;
static void stop_pads() { if (pads_in) CloseHandle(pads_in); pads_in = nullptr; }
static void start_pads(HWND to) {
    if (pads_in) return; int t = 0; while (t < 3 && !there(program(t))) t++; if (t == 3) return; pads_to = to;
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE}; HANDLE ir, iw, or_, ow; if (!CreatePipe(&ir, &iw, &sa, 0)) return; if (!CreatePipe(&or_, &ow, &sa, 0)) { CloseHandle(ir); CloseHandle(iw); return; }
    SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0); SetHandleInformation(or_, HANDLE_FLAG_INHERIT, 0); STARTUPINFOW si = {}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES | STARTF_FORCEOFFFEEDBACK; si.hStdInput = ir; si.hStdOutput = si.hStdError = ow; PROCESS_INFORMATION pi = {};
    wstring c = L"\"" + program(t).wstring() + L"\" --pads"; BOOL ok = CreateProcessW(program(t).c_str(), c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi); CloseHandle(ir); CloseHandle(ow); if (!ok) { CloseHandle(iw); CloseHandle(or_); return; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); pads_in = iw;
    HANDLE th = CreateThread(nullptr, 0, [](void*from) -> DWORD { string b; auto*v = new vector<Pad>; char x[512]; DWORD n;
        while (ReadFile(from, x, sizeof x, &n, nullptr) && n) { b.append(x, n); for (size_t e; (e = b.find('\n')) != string::npos; b.erase(0, e + 1)) { string l = Ini::trim(b.substr(0, e)); size_t tab = l.find('\t'); if (l == ".") { if (!PostMessageW(pads_to, PADS, 0, (LPARAM)v)) delete v; v = new vector<Pad>; } else if (tab != string::npos) v->push_back({l.substr(0, tab), wide(l.substr(tab + 1))}); } }
        delete v; CloseHandle(from); return 0; }, or_, 0, nullptr); if (th) CloseHandle(th); else { CloseHandle(or_); stop_pads(); } }

// ---- the window
using namespace Gdiplus;
constexpr int TITLE = 10, MODE = 20, SHAPE = 30, SIZE_ = 40, WIDE = 41, SMOOTH = 42, UPSCALE = 43, FOLDER = 50, SAVES = 51, PLAY = 52, ACT = 60, RESET = 66, DEVICE = 67, PAD = 70, W = 740, H = 740, HEAD = 416, ENDED = WM_APP;
static const Color back(255, 8, 13, 31), accent(255, 219, 51, 23), soft(255, 40, 46, 66), line(255, 74, 82, 106), white(255, 240, 242, 247), grey(255, 164, 171, 190), warm(255, 255, 140, 115);
static Launcher*L; static HWND win; static double k = 1; static std::map<int, HWND> ctl; static Image*art[3];
static int px(double v) { return (int)lround(v * k); }
static Image*picture(int t) { if (!art[t]) { HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(101 + t), (LPCWSTR)RT_RCDATA); HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr; if (g) { IStream*s = SHCreateMemStream((BYTE*)LockResource(g), SizeofResource(nullptr, r)); if (s) { art[t] = Image::FromStream(s); s->Release(); } } } return art[t]; }
static void round_rect(GraphicsPath&p, RectF r, float d) { d = min(d, min(r.Width, r.Height)); p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90); p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure(); }
static void text(Graphics&g, const wstring&s, RectF r, double size, Color c, bool bold = false, StringAlignment h = StringAlignmentNear, bool wrap = false, StringTrimming trim = StringTrimmingEllipsisCharacter) {
    static const wchar_t*face = [] { for (auto n : {L"Segoe UI", L"Arial"}) { FontFamily y(n); if (y.IsAvailable()) return n; } return L"Tahoma"; }();
    Font f(face, (REAL)(size * k), bold ? FontStyleBold : FontStyleRegular, UnitPixel); SolidBrush b(c); StringFormat q(StringFormat::GenericTypographic()); q.SetAlignment(h); q.SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter); q.SetTrimming(trim); q.SetFormatFlags(wrap ? 0 : StringFormatFlagsNoWrap); g.DrawString(s.c_str(), -1, &f, r, &q, &b); }
static RectF rf(double x, double y, double w, double h) { return RectF((REAL)(x * k), (REAL)(y * k), (REAL)(w * k), (REAL)(h * k)); }
static bool ready() { return L->state == Launcher::Ready && !L->busy(); }
static bool playable() { return ready() || (L->state == Launcher::Found && !L->busy()); }      // the button at the right: Play or Set Up
static bool controller;      // the controller's page is shown instead of Display and Graphics
static const int all[] = {TITLE, TITLE + 1, TITLE + 2, PAD, MODE, MODE + 1, SHAPE, SHAPE + 1, SHAPE + 2, SIZE_, WIDE, SMOOTH, UPSCALE, DEVICE, ACT, ACT + 1, ACT + 4, ACT + 2, ACT + 3, ACT + 5, RESET, FOLDER, SAVES, PLAY};      // (in the order of the tab key)
/// What the list of controllers offers: any, the connected ones, and the chosen one even when it isn't connected.
static vector<Pad> pad_choices() { vector<Pad> v = {{"", L"Any controller"}}; v.insert(v.end(), pads.begin(), pads.end()); const Pad&c = L->s.pad; for (auto&p : v) if (p.id == c.id) return v; v.push_back({c.id, c.name + (pads_in ? L" (not connected)" : L"")}); return v; }
static wstring pad_now() { for (auto&p : pad_choices()) if (p.id == L->s.pad.id) return p.name; return L""; }
static void choose_pad(const vector<Pad>&v, size_t i) { if (i < v.size() && v[i].id != L->s.pad.id) L->s.pad = i ? v[i] : Pad{}; }
static bool is_act(int id) { return id >= ACT && id < ACT + NACT; }
static RectF act_place(int a) { static const int col[NACT] = {0, 0, 1, 1, 0, 1}, row[NACT] = {0, 1, 0, 1, 2, 2}; return RectF(col[a] ? 546.f : 182.f, 517.f + (float)row[a] * 34, 170, 27); }

static void paint(Graphics&g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); g.SetInterpolationMode(InterpolationModeHighQualityBicubic); g.SetPixelOffsetMode(PixelOffsetModeHighQuality); g.Clear(back);
    if (Image*a = picture(L->s.title)) { double iw = a->GetWidth(), ih = a->GetHeight(), sw = min(iw, ih * W / HEAD), sh = min(ih, iw * HEAD / W); g.DrawImage(a, rf(0, 0, W, HEAD), (REAL)((iw - sw) / 2), (REAL)((ih - sh) / 2), (REAL)sw, (REAL)sh, UnitPixel); }
    { RectF r = rf(0, HEAD - 40, W, 41); LinearGradientBrush b(RectF(r.X, r.Y - 1, r.Width, r.Height + 2), Color(0, back.GetR(), back.GetG(), back.GetB()), back, LinearGradientModeVertical); g.FillRectangle(&b, r); }
    if (controller) { text(g, L"Controller", rf(24, 484, 300, 24), 17, white, true); for (int a = 0; a < NACT; a++) { RectF r = act_place(a); text(g, act_name(a, L->s.title), rf(r.X - 158, r.Y - 1, 150, 28), 13.5, white); }
        text(g, wstring(L"The left stick steers, and Start opens the game\u2019s menu. In menus, A chooses and B goes back. A button that is taken already changes places.") + (L->s.pad.id.empty() ? L"" : L" The game uses only the chosen controller."), rf(24, 618, W - 48, 40), 12.5, grey, false, StringAlignmentNear, true); }
    else { text(g, L"Display", rf(24, 484, 300, 24), 17, white, true); text(g, L"Graphics", rf(388, 484, 300, 24), 17, white, true);
    text(g, L"Mode", rf(24, 516, 150, 28), 13.5, white); text(g, L"Window shape", rf(24, 550, 150, 28), 13.5, white); text(g, L"Window size", rf(24, 584, 150, 28), 13.5, white);
    text(g, L"Widescreen races", rf(388, 516, 240, 28), 13.5, white); text(g, L"60 frames a second", rf(388, 550, 240, 28), 13.5, white); text(g, L"Upscale 2x", rf(388, 584, 240, 28), 13.5, white); text(g, L->note(), rf(24, 618, W - 48, 40), 12.5, grey, false, StringAlignmentNear, true); }
    double right = ready() ? 336 : playable() ? 234 : 200, w = W - 48 - right - 12, y = 666; bool two = !L->error.empty() || !ready();
    if (ready()) { if (!two) y += 8; text(g, L->status(), rf(24, y, w, 18), 13.5, white); text(g, L->folder.wstring(), rf(24, y + 19, w, 16), 11.5, grey, false, StringAlignmentNear, false, StringTrimmingEllipsisPath); if (two) text(g, L->error, rf(24, y + 37, w, 34), 11.5, warm, false, StringAlignmentNear, true); }
    else { text(g, L->status(), rf(24, y, w, L->error.empty() && !L->busy() ? 68 : 34), 12.5, white, false, StringAlignmentNear, true); if (L->busy()) { for (int i = 0; i < 2; i++) { GraphicsPath p; round_rect(p, rf(24, 694, i ? max(6., w * L->at) : w, 6), (float)px(6)); SolidBrush b(i ? accent : soft); g.FillPath(&b, &p); } } if (!L->error.empty()) text(g, L->error, rf(24, y + 36, w, 34), 11.5, warm, false, StringAlignmentNear, true); }
}
/// The button at the left of the last two.
static wstring folder_text() { return L->busy() ? L"Cancel" : shared() ? (playable() ? L"Change\u2026" : L"Choose Your Copy\u2026") : ready() ? L"Change Folder\u2026" : L"Choose Game Folder\u2026"; }
static void draw_button(const DRAWITEMSTRUCT*d) {
    int id = (int)d->CtlID, w = d->rcItem.right, h = d->rcItem.bottom; Bitmap bm(w, h, PixelFormat32bppRGB); { Graphics g(&bm); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHighQuality); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); g.Clear(back);
        const Settings&s = L->s; bool off = d->itemState & ODS_DISABLED, down = d->itemState & ODS_SELECTED, focus = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT), on = false; wstring t; int group = id / 10 * 10, n = id - group;
        RectF r(0.5f, 0.5f, (REAL)w - 1, (REAL)h - 1);
        if (id == WIDE || id == SMOOTH || id == UPSCALE) { // a switch at the right end of its row
            on = id == WIDE ? s.widescreen : id == SMOOTH ? s.smooth : s.upscale; float sw = (float)px(42), sh = (float)px(22); RectF q((REAL)w - sw - (REAL)px(3), ((REAL)h - sh) / 2, sw, sh); GraphicsPath p; round_rect(p, q, sh); SolidBrush b(on ? accent : soft); g.FillPath(&b, &p); if (!on) { Pen e(line); g.DrawPath(&e, &p); }
            float m = (float)px(3), c = sh - 2 * m; SolidBrush kn(white); g.FillEllipse(&kn, on ? q.GetRight() - m - c : q.X + m, q.Y + m, c, c); if (focus) { Pen e(white, (REAL)max(1, px(1.5))); GraphicsPath f; q.Inflate((REAL)px(2), (REAL)px(2)); round_rect(f, q, q.Height); g.DrawPath(&e, &f); } }
        else { bool seg = group == TITLE || group == MODE || group == SHAPE, list = id == SIZE_ || id == DEVICE || is_act(id);
            if (seg) { on = group == TITLE ? s.title == n : group == MODE ? s.fullscreen == (n == 1) : s.shown() == n; t = group == TITLE ? titles[n].name : group == MODE ? (n ? L"Full screen" : L"Window") : n ? shapes[n] : L"4:3 (original)"; }
            else if (id == SIZE_) t = std::to_wstring(s.window.w) + L" \u00d7 " + std::to_wstring(s.window.h);
            else if (is_act(id)) t = btn_names[s.button[n]]; else if (id == DEVICE) t = pad_now(); else if (id == RESET) t = L"Original Buttons"; else if (id == PAD) t = controller ? L"Display and Graphics" : L"Controller\u2026";
            else if (id == PLAY) { t = L->state == Launcher::Found ? L"Set Up" : L"Play"; on = true; } else if (id == SAVES) t = L"Show Saves"; else { t = folder_text(); on = !playable() && !L->busy(); }
            Color f = on ? accent : soft; if (down) f = Color(255, (BYTE)(f.GetR() * 4 / 5), (BYTE)(f.GetG() * 4 / 5), (BYTE)(f.GetB() * 4 / 5)); if (off) f = on ? Color(255, 78, 38, 38) : Color(255, 24, 29, 46);
            GraphicsPath p; round_rect(p, r, (float)px(12)); SolidBrush b(f); g.FillPath(&b, &p); if (!on && !off) { Pen e(line); g.DrawPath(&e, &p); } Color ink = off ? Color(255, 112, 118, 136) : white;
            text(g, t, RectF((REAL)px(list ? 12 : 4), 0, (REAL)(w - px(list ? 30 : 8)), (REAL)h), group == TITLE || group == FOLDER || id == PAD ? 13.5 : 12.5, ink, id == PLAY, list ? StringAlignmentNear : StringAlignmentCenter);
            if (list) { Pen e(ink, (REAL)max(1.0, 1.5 * k)); float cx = (float)(w - px(15)), cy = (float)h / 2, a = (float)(4 * k); PointF v[3] = {{cx - a, cy - a / 2}, {cx, cy + a / 2}, {cx + a, cy - a / 2}}; g.DrawLines(&e, v, 3); }
            if (focus) { Pen e(white, (REAL)max(1.0, 1.5 * k)); RectF q = r; q.Inflate(-(REAL)(1.5 * k), -(REAL)(1.5 * k)); GraphicsPath c; round_rect(c, q, (float)px(10)); g.DrawPath(&e, &c); } } }
    Graphics o(d->hDC); o.DrawImage(&bm, 0, 0, w, h);
}
/// The texts screen readers get, what can be used, and everything drawn again.
static void refresh() {
    const Settings&s = L->s; auto name = [](int id, const wstring&t) { SetWindowTextW(ctl[id], t.c_str()); }; auto sel = [](bool b) { return b ? L", selected" : L""; };
    for (int i = 0; i < 3; i++) { name(TITLE + i, wstring(titles[i].name) + sel(s.title == i)); name(SHAPE + i, wstring(L"Window shape ") + shapes[i] + sel(s.shown() == i)); EnableWindow(ctl[SHAPE + i], !s.fullscreen); }
    name(MODE, wstring(L"Window") + sel(!s.fullscreen)); name(MODE + 1, wstring(L"Full screen") + sel(s.fullscreen)); name(SIZE_, L"Window size " + std::to_wstring(s.window.w) + L" by " + std::to_wstring(s.window.h)); EnableWindow(ctl[SIZE_], !s.fullscreen);
    name(WIDE, wstring(L"Widescreen races, ") + (s.widescreen ? L"on" : L"off")); name(SMOOTH, wstring(L"60 frames a second, ") + (s.smooth ? L"on" : L"off")); name(PLAY, L->state == Launcher::Found ? L"Set Up" : L"Play"); name(SAVES, L"Show Saves"); name(FOLDER, folder_text());
    name(UPSCALE, wstring(L"Upscale 2x, ") + (s.upscale ? L"on" : L"off")); name(PAD, controller ? L"Display and Graphics" : L"Controller\u2026"); name(RESET, L"Original Buttons"); name(DEVICE, L"Controller to use, " + pad_now()); EnableWindow(ctl[RESET], !s.original()); for (int a = 0; a < NACT; a++) name(ACT + a, wstring(act_name(a, s.title)) + L", " + btn_names[s.button[a]]);
    for (int id : all) { int g = id / 10 * 10; if (g == MODE || g == SHAPE || g == SIZE_ || g == ACT) ShowWindow(ctl[id], (g == ACT) == controller ? SW_SHOW : SW_HIDE); }
    ShowWindow(ctl[PLAY], playable() ? SW_SHOW : SW_HIDE); ShowWindow(ctl[SAVES], ready() ? SW_SHOW : SW_HIDE); ShowWindow(ctl[FOLDER], L->state == Launcher::NotBuilt ? SW_HIDE : SW_SHOW);
    if (playable()) MoveWindow(ctl[FOLDER], px(W - 24 - (ready() ? 336 : 234)), px(678), px(122), px(34), TRUE); else MoveWindow(ctl[FOLDER], px(W - 24 - 190), px(678), px(190), px(34), TRUE);
    if (!IsWindowVisible(GetFocus()) || !IsWindowEnabled(GetFocus())) if (IsWindowVisible(win)) SetFocus(ctl[playable() ? PLAY : FOLDER]);
    if (L->busy()) SetTimer(win, STEP, 100, nullptr); else KillTimer(win, STEP);
    RedrawWindow(win, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN); }
static void place() {
    auto at = [](int id, double x, double y, double w, double h) { MoveWindow(ctl[id], px(x), px(y), px(w), px(h), FALSE); };
    at(TITLE, 24, 432, 104, 34); at(TITLE + 1, 132, 432, 104, 34); at(TITLE + 2, 240, 432, 124, 34); for (int i = 0; i < 2; i++) at(MODE + i, 182 + i * 86, 517, 84, 27); at(SHAPE, 142, 551, 100, 27); at(SHAPE + 1, 244, 551, 52, 27); at(SHAPE + 2, 298, 551, 54, 27); at(SIZE_, 182, 585, 170, 27);
    at(WIDE, 656, 517, 60, 27); at(SMOOTH, 656, 551, 60, 27); at(UPSCALE, 656, 585, 60, 27); at(SAVES, W - 24 - 208, 678, 98, 34); at(PLAY, W - 24 - 104, 678, 104, 34);
    at(PAD, W - 24 - 170, 432, 170, 34); at(RESET, W - 24 - 130, 482, 130, 27); at(DEVICE, 182, 482, 280, 27); for (int a = 0; a < NACT; a++) { RectF r = act_place(a); at(ACT + a, r.X, r.Y, r.Width, r.Height); } }
/// The scale of the display, less on one that is too low for the whole window.
static void resize(UINT dpi, const POINT*where) {
    MONITORINFO m = {}; m.cbSize = sizeof m; GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTOPRIMARY), &m); RECT r = {0, 0, 0, 0}; DWORD st = (DWORD)GetWindowLongPtrW(win, GWL_STYLE); AdjustWindowRectExForDpi(&r, st, FALSE, 0, dpi); int bw = r.right - r.left, bh = r.bottom - r.top, sw = m.rcWork.right - m.rcWork.left, sh = m.rcWork.bottom - m.rcWork.top;
    k = min(dpi / 96.0, min((sh - bh) / (double)H, (sw - bw) / (double)W)); int w = px(W) + bw, h = px(H) + bh, x = where ? where->x : m.rcWork.left + (sw - w) / 2, y = where ? where->y : m.rcWork.top + (sh - h) / 2; SetWindowPos(win, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); place(); }
/// What the player has: a folder, or (the shared version) a file as well. Windows has no dialog for both, so it asks which.
static int choose_kind() { HMENU m = CreatePopupMenu(); AppendMenuW(m, MF_STRING, 1, L->s.title == 2 ? L"A CD image or a zip\u2026" : L"A zip of the game\u2026"); AppendMenuW(m, MF_STRING, 2, L"The installed game\u2019s folder\u2026"); RECT r; GetWindowRect(ctl[FOLDER], &r); int i = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, win, nullptr); DestroyMenu(m); return i; }
static void choose() {
    int kind = shared() ? choose_kind() : 2; if (!kind) return;
    IFileOpenDialog*d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return; DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | (kind == 2 ? FOS_PICKFOLDERS : 0) | FOS_FORCEFILESYSTEM); COMDLG_FILTERSPEC files = {L"CD images and zips", L"*.cue;*.iso;*.bin;*.zip"}; if (kind == 1) d->SetFileTypes(1, &files);
    wstring t = wstring(L"Choose your ") + titles[L->s.title].name + (kind == 1 ? wstring() : L" folder (the one with " + wstring(titles[L->s.title].program) + L")"); d->SetTitle(t.c_str());
    if (SUCCEEDED(d->Show(win))) { IShellItem*i = nullptr; if (SUCCEEDED(d->GetResult(&i))) { PWSTR p = nullptr; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) L->use(p); CoTaskMemFree(p); i->Release(); } } d->Release(); refresh(); }
static void command(int id) {
    Settings&s = L->s; if (L->game) return; int n = id % 10;
    if (id >= TITLE && id < TITLE + 3) { s.title = n; L->error.clear(); L->look(); } else if (id == MODE || id == MODE + 1) s.fullscreen = n == 1; else if (id >= SHAPE && id < SHAPE + 3) s.reshape(n); else if (id == WIDE) s.reshape(s.widescreen ? 0 : s.shape); else if (id == SMOOTH) s.smooth = !s.smooth; else if (id == UPSCALE) s.upscale = !s.upscale; else if (id == PAD) { controller = !controller; if (controller) start_pads(win); else stop_pads(); refresh(); return; }
    else if (id == RESET) { for (int a = 0; a < NACT; a++) s.button[a] = a; SetFocus(ctl[PAD]); }
    else if (is_act(id)) { HMENU m = CreatePopupMenu(); for (int b = 0; b < NBTN; b++) AppendMenuW(m, MF_STRING | (b == s.button[n] ? MF_CHECKED : 0), (UINT_PTR)b + 1, btn_names[b]); RECT r; GetWindowRect(ctl[id], &r); int b = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, win, nullptr); DestroyMenu(m); if (b > 0) s.assign(n, b - 1); }
    else if (id == DEVICE) { HMENU m = CreatePopupMenu(); auto v = pad_choices(); for (size_t i = 0; i < v.size(); i++) { wstring t; for (wchar_t c : v[i].name) t += c == L'&' ? L"&&" : wstring(1, c); AppendMenuW(m, MF_STRING | (v[i].id == s.pad.id ? MF_CHECKED : 0), i + 1, t.c_str()); } RECT r; GetWindowRect(ctl[id], &r); int i = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, win, nullptr); DestroyMenu(m); if (i > 0) choose_pad(v, (size_t)i - 1); }
    else if (id == SIZE_) { HMENU m = CreatePopupMenu(); auto&c = s.choices(); for (size_t i = 0; i < c.size(); i++) AppendMenuW(m, MF_STRING | (c[i] == s.window ? MF_CHECKED : 0), i + 1, (std::to_wstring(c[i].w) + L" \u00d7 " + std::to_wstring(c[i].h)).c_str()); RECT r; GetWindowRect(ctl[SIZE_], &r); int i = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, win, nullptr); DestroyMenu(m); if (i > 0) s.window = c[(size_t)i - 1]; }
    else if (id == FOLDER) { if (L->busy()) L->cancel(); else choose(); return; } else if (id == SAVES) { std::error_code e; fs::create_directories(L->saves(), e); ShellExecuteW(win, L"open", L->saves().c_str(), nullptr, nullptr, SW_SHOWNORMAL); return; }
    else if (id == PLAY) { if (L->state == Launcher::Found) { L->convert(L->folder); refresh(); return; } if (L->play()) { stop_pads(); AllowSetForegroundWindow(L->pid); ShowWindow(win, SW_HIDE); HANDLE w; RegisterWaitForSingleObject(&w, L->game, [](void*, BOOLEAN) { PostMessageW(win, ENDED, 0, 0); }, nullptr, INFINITE, WT_EXECUTEONLYONCE); return; } refresh(); return; }
    L->save(); refresh(); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: win = h; for (int id : all) ctl[id] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | (id == TITLE || id == MODE || id == SHAPE || id >= SIZE_ ? WS_GROUP : 0), 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, nullptr, nullptr); DragAcceptFiles(h, TRUE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: case WM_PAINT: { PAINTSTRUCT p; HDC d = m == WM_PAINT ? BeginPaint(h, &p) : (HDC)w; RECT r; GetClientRect(h, &r); if (r.right > 0 && r.bottom > 0) { Bitmap b(r.right, r.bottom, PixelFormat32bppRGB); { Graphics g(&b); paint(g); } Graphics g(d); g.DrawImage(&b, 0, 0, r.right, r.bottom); } if (m == WM_PAINT) EndPaint(h, &p); return 0; }
    case WM_DRAWITEM: draw_button((DRAWITEMSTRUCT*)l); return TRUE;
    case WM_COMMAND: if (LOWORD(w) == IDOK) { command(playable() ? PLAY : FOLDER); return 0; } if (HIWORD(w) == BN_CLICKED && LOWORD(w) >= TITLE) command(LOWORD(w)); return 0;
    case DM_GETDEFID: { int id = GetDlgCtrlID(GetFocus()); return MAKELRESULT(id >= FOLDER ? id : playable() ? PLAY : FOLDER, DC_HASDEFID); }
    case WM_DROPFILES: { wchar_t b[2048]; if (DragQueryFileW((HDROP)w, 0, b, 2048)) L->use(b); DragFinish((HDROP)w); refresh(); return 0; }
    case WM_ACTIVATEAPP: if (w && L && !L->game && IsWindowVisible(h)) { L->look(); refresh(); } return 0;      // a drive connected or removed meanwhile
    case WM_DPICHANGED: { const RECT*r = (RECT*)l; POINT p = {r->left, r->top}; resize(HIWORD(w), &p); refresh(); return 0; }
    case PADS: { auto*v = (vector<Pad>*)l; if (controller && pads_in) { pads = *v; refresh(); } delete v; return 0; }
    case ENDED: L->ended(); if (controller) start_pads(h); ShowWindow(h, SW_SHOW); SetForegroundWindow(h); refresh(); return 0;      // back to choose another game or to quit
    case WM_TIMER: if (w == STEP && L->step()) { if (L->busy()) { RECT r = {0, px(660), px(W - 24 - 200), px(H)}; InvalidateRect(h, &r, FALSE); } else refresh(); } return 0;
    case WM_DESTROY: L->cancel(); PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l); }
static bool open_window(bool show) {
    WNDCLASSEXW c = {}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1)); c.hIconSm = c.hIcon; c.lpszClassName = L"ScreamerLauncher"; RegisterClassExW(&c);
    if (!CreateWindowExW(0, c.lpszClassName, L"Screamer", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, W, H, nullptr, nullptr, c.hInstance, nullptr)) return false;
    BOOL dark = TRUE; DwmSetWindowAttribute(win, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof dark); resize(GetDpiForWindow(win), nullptr); if (show) { ShowWindow(win, SW_SHOW); SetForegroundWindow(win); } refresh(); SetFocus(ctl[playable() ? PLAY : FOLDER]); return true; }
#ifdef SHARE_TEST
#include "../tests/share_test.cpp"
#elif defined(LAUNCHER_TEST)
#include "../tests/launcher_test.cpp"
#else
/// Started by another launcher (recomplauncher.json): --play=screamer1|screamer2|rally --game=FOLDER starts that game at once, without the window, and
/// ends with it. The settings are those of Screamer.ini, which is only read. -1: no game was asked for; 20: it can't be started.
static void print(const string&s) { DWORD w; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), (DWORD)s.size(), &w, nullptr); }
/// Converts the game if that hasn't been done, without a window; tells how far it is.
static bool set_up(Launcher&l, int t, const fs::path&copy) {
    l.s.title = t; fs::path f = play_folder(copy, t); if (is_converted(t) && !f.empty()) { l.s.folder[t] = f.wstring(); return true; }
    if (copy.empty()) { l.look(); return l.state == Launcher::Ready; }
    l.convert(copy); while (l.busy()) { if (l.step() && l.busy()) { char p[16]; snprintf(p, sizeof p, "%.2f", l.at); print(string("progress ") + p + " " + l.what + "\n"); } Sleep(50); } return l.error.empty(); }
/// --prepare --screamer1=COPY --screamer2=COPY --rally=COPY (each if wanted): only the set-up, for another launcher.
static int prepare(const wstring (&copy)[3]) {
    Launcher l; l.keep = false; for (int t = 0; t < 3; t++) if (shared() && !copy[t].empty() && !set_up(l, t, fs::path(copy[t]).make_preferred())) { print(string("wrong-input ") + titles[t].id + " " + utf8(l.error) + "\n"); return 20; }
    print("progress 1 Already built\n"); return 0; }
static int direct() {
    { int n = 0; LPWSTR*a = CommandLineToArgvW(GetCommandLineW(), &n); wstring copy[3]; bool only = false; for (int i = 1; i < n; i++) { wstring x = a[i]; if (x == L"--prepare") only = true; for (int t = 0; t < 3; t++) { wstring o = L"--" + wide(titles[t].id) + L"="; if (x.starts_with(o)) copy[t] = x.substr(o.size()); } } LocalFree(a); if (only) return prepare(copy); }
    int n = 0; LPWSTR*a = CommandLineToArgvW(GetCommandLineW(), &n); wstring id, dir; for (int i = 1; i < n; i++) { wstring x = a[i]; if (x.starts_with(L"--play=")) id = x.substr(7); else if (x.starts_with(L"--game=")) dir = x.substr(7); } LocalFree(a); if (id.empty()) return -1;
    Launcher l; l.keep = false; int t = 0; while (t < 3 && wide(titles[t].id) != id) t++;
    if (t < 3) { l.s.title = t; if (!dir.empty()) l.s.folder[t] = fs::path(dir).make_preferred().wstring(); if (env(L"RECOMPLAUNCHER_MODE") == L"bigpicture") l.s.fullscreen = true; bool ok = !shared() || set_up(l, t, l.s.folder[t]); if (ok && l.play(false)) { WaitForSingleObject(l.game, INFINITE); DWORD code = 0; GetExitCodeProcess(l.game, &code); return (int)code; } }
    string why = utf8(t == 3 ? L"There is no game called \u201c" + id + L"\u201d." : l.error.empty() ? l.status() : l.error) + "\r\n"; DWORD w; WriteFile(GetStdHandle(STD_ERROR_HANDLE), why.data(), (DWORD)why.size(), &w, nullptr); std::ofstream(l.log, std::ios::binary | std::ios::app) << why; return 20; }
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    if (int r = direct(); r != -1) return r;
    if (HWND o = FindWindowW(L"ScreamerLauncher", nullptr)) { if (IsWindowVisible(o)) { SetForegroundWindow(o); return 0; } }      // open already
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); GdiplusStartupInput gi; ULONG_PTR gt; GdiplusStartup(&gt, &gi, nullptr); Launcher la; L = &la; if (!open_window(true)) return 1;
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!IsDialogMessageW(win, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } return (int)m.wParam; }
#endif
