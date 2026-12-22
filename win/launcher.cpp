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
static const wchar_t*shapes[3] = {L"16:10", L"16:9", L"21:9"};
struct Size { int w, h; bool operator==(const Size&) const = default; };
static const vector<Size> sizes[4] = {
    {{960, 600}, {1280, 800}, {1440, 900}, {1680, 1050}, {1920, 1200}},
    {{960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}},
    {{1260, 540}, {1680, 720}, {2100, 900}, {2520, 1080}},
    {{640, 480}, {960, 720}, {1280, 960}, {1600, 1200}}};      // 4:3

static wstring wide(const string&s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); wstring w((size_t)n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }
static string utf8(const wstring&w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); string s((size_t)n, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr); return s; }
static wstring env(const wchar_t*n) { wchar_t b[2048]; DWORD k = GetEnvironmentVariableW(n, b, 2048); return k && k < 2048 ? wstring(b, k) : L""; }
static fs::path own_dir() { wchar_t b[2048]; DWORD n = GetModuleFileNameW(nullptr, b, 2048); return fs::path(wstring(b, n)).parent_path(); }
static fs::path support() {
    static fs::path p = [] {
        wstring e = env(L"SCREAMER_SUPPORT"); fs::path d = e;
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

struct Settings {
    int title = 0, shape = 1; wstring folder[3]; bool fullscreen = false, widescreen = true, smooth = true; Size window = {1280, 720};
    const vector<Size>&choices() const { return sizes[widescreen ? shape : 3]; }
    void load(const Ini&ini) {
        for (int i = 0; i < 3; i++) { if (ini.get("launcher", "game") == titles[i].id) title = i; folder[i] = wide(ini.get(titles[i].id, "folder")); if (ini.get("video", "shape") == utf8(shapes[i])) shape = i; }
        fullscreen = ini.flag("video", "fullscreen", fullscreen); widescreen = ini.flag("video", "widescreen", widescreen); smooth = ini.flag("video", "smooth", smooth);
        Size s; if (sscanf(ini.get("video", "window").c_str(), "%dx%d", &s.w, &s.h) == 2) window = s;
        auto&c = choices(); if (std::find(c.begin(), c.end(), window) == c.end()) window = c[1];
    }
    void store(Ini&ini) const {
        ini.set("launcher", "game", titles[title].id); for (int i = 0; i < 3; i++) if (!folder[i].empty()) ini.set(titles[i].id, "folder", utf8(folder[i]));
        ini.set("video", "fullscreen", fullscreen ? "1" : "0"); ini.set("video", "widescreen", widescreen ? "1" : "0"); ini.set("video", "shape", utf8(shapes[shape]));
        ini.set("video", "window", std::to_string(window.w) + "x" + std::to_string(window.h)); ini.set("video", "smooth", smooth ? "1" : "0");
    }
    void reshape(bool wide_, int s) { auto&a = choices(); size_t i = (size_t)(std::find(a.begin(), a.end(), window) - a.begin()); if (i >= a.size()) i = 1; widescreen = wide_; shape = s; auto&b = choices(); window = b[min(i, b.size() - 1)]; } // another shape keeps the closest size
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
/// Empty: this is the game. Otherwise why not.
static wstring check(const fs::path&f, int t) {
    const Title&g = titles[t]; if (!there(f / g.program)) return quoted(f) + L" is incomplete: " + g.program + L" is missing.";
    if (sha256(f / g.program) != g.sha) return quoted(f) + L" is another version of " + g.name + L" (" + g.program + L" differs). This launcher only runs the version it was built from.";
    if (!is_dir(f / L"GFX") || !is_dir(f / L"DATA")) return quoted(f) + L" is incomplete: its GFX or DATA folder is missing.";
    return L"";
}
static fs::path program(int t) { return own_dir() / L"program" / (wide(titles[t].id) + L".exe"); }

struct Launcher {
    enum State { NotBuilt, None, Gone, Unsupported, Ready };
    Settings s; State state = None; wstring why, error; fs::path folder; HANDLE game = nullptr; DWORD pid = 0;
    fs::path ini = support() / L"Screamer.ini", log = support() / L"game.log";
    Launcher() { s.load(Ini(ini)); look(); }
    fs::path saves() const { return support() / titles[s.title].name; }
    /// A folder with the game's name beside the launcher or beside another game's folder.
    wstring guess(int t) const { vector<fs::path> p = {own_dir(), own_dir().parent_path()}; for (auto&f : s.folder) if (!f.empty()) p.push_back(fs::path(f).parent_path()); for (auto&d : p) { fs::path f = d / titles[t].name; if (there(f / titles[t].program) && check(f, t).empty()) return f.wstring(); } return L""; }
    void look() {
        int t = s.title; why.clear(); if (!there(program(t))) { state = NotBuilt; return; }
        wstring p = s.folder[t].empty() ? guess(t) : s.folder[t]; if (p.empty()) { state = None; return; }
        folder = p; if (!there(folder / titles[t].program)) { wstring g = guess(t); if (g.empty()) { state = Gone; return; } folder = p = g; }
        why = check(folder, t); state = why.empty() ? Ready : Unsupported; if (state == Ready) s.folder[t] = p;
    }
    void save() { Ini f(ini); s.store(f); if (!f.save()) error = L"Couldn\u2019t save the settings in " + ini.wstring() + L"."; }
    /// Takes the folder, or the one inside it that holds a game. A wrong one never replaces a working one.
    void use(fs::path top) {
        if (game) return; error.clear(); top.make_preferred(); if (!is_dir(top)) top = top.parent_path(); vector<fs::path> all = {top}; std::error_code ec;
        for (auto i = fs::directory_iterator(top, fs::directory_options::skip_permission_denied, ec); !ec && i != fs::directory_iterator(); i.increment(ec)) if (is_dir(i->path())) all.push_back(i->path());
        wstring no; int order[3] = {s.title, 0, 0}, n = 1; for (int i = 0; i < 3; i++) if (i != s.title) order[n++] = i;      // the game shown first
        for (int t : order) if (there(program(t))) for (auto&f : all) if (there(f / titles[t].program)) { wstring w = check(f, t); if (w.empty()) { s.folder[t] = f.wstring(); s.title = t; save(); look(); return; } if (no.empty()) no = w; }
        error = no.empty() ? quoted(top) + L" is not a " + titles[s.title].name + L" folder: it has no " + titles[s.title].program + L"." : no;
    }
    static wstring quote(const wstring&a) { wstring o = L"\""; size_t b = 0; for (wchar_t c : a) { if (c == L'\\') { b++; continue; } o.append(c == L'"' ? b * 2 + 1 : b, L'\\'); b = 0; o += c; } o.append(b * 2, L'\\'); return o + L"\""; }
    wstring command() const {
        wstring w = std::to_wstring(s.window.w) + L"x" + std::to_wstring(s.window.h), shape = s.widescreen ? shapes[s.shape] : L"4:3";
        wstring c = quote(program(s.title).wstring()) + L" --game " + quote(folder.wstring()) + L" --save " + quote(saves().wstring()) + L" --log " + quote(log.wstring()) + L" --fps " + (s.smooth ? L"60" : L"original");
        c += s.fullscreen ? wstring(L" --fullscreen --aspect ") + (s.widescreen ? L"screen" : L"4:3") : L" --window " + w + L" --aspect " + shape;
        wstring x = env(L"SCREAMER_ARGS"); return x.empty() ? c : c + L" " + x;      // (tests)
    }
    bool play() {
        if (game) return false; look(); if (state != Ready) return false; save(); error.clear(); std::error_code ec; fs::create_directories(saves(), ec);
        wstring c = command(); STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(program(s.title).c_str(), c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { error = L"Couldn\u2019t start the game (error " + std::to_wstring(GetLastError()) + L")."; return false; }
        CloseHandle(pi.hThread); game = pi.hProcess; pid = pi.dwProcessId; return true;
    }
    void ended() { DWORD code = 0; GetExitCodeProcess(game, &code); CloseHandle(game); game = nullptr; look(); if (code) error = L"The game stopped unexpectedly. Its log is " + log.wstring() + L"."; }
    wstring status() const {
        const Title&g = titles[s.title];
        switch (state) {
        case Ready: return L"Ready to play";
        case NotBuilt: return wstring(g.name) + L" isn\u2019t part of this folder: " + program(s.title).filename().wstring() + L" is missing from \u201cprogram\u201d.";
        case None: return wstring(L"Choose your own ") + g.name + L" folder, the one with " + g.program + L", to play.";
        case Gone: return L"The game folder isn\u2019t there any more: " + folder.wstring() + L". Is its drive connected?";
        default: return why; }
    }
    wstring note() const { return wstring(s.widescreen ? L"Races show more of the track at the sides. Menus stay 4:3. " : L"Everything is shown in 4:3, as on DOS. ") + (s.smooth ? L"Races run at 60 frames a second." : L"Races run at the original rate: 50 steps a second, 33 in Rally."); }
};

// ---- the window
using namespace Gdiplus;
constexpr int TITLE = 10, MODE = 20, SHAPE = 30, SIZE_ = 40, WIDE = 41, SMOOTH = 42, FOLDER = 50, SAVES = 51, PLAY = 52, W = 740, H = 706, HEAD = 416, ENDED = WM_APP;
static const Color back(255, 8, 13, 31), accent(255, 219, 51, 23), soft(255, 40, 46, 66), line(255, 74, 82, 106), white(255, 240, 242, 247), grey(255, 164, 171, 190), warm(255, 255, 140, 115);
static Launcher*L; static HWND win; static double k = 1; static std::map<int, HWND> ctl; static Image*art[3];
static int px(double v) { return (int)lround(v * k); }
static Image*picture(int t) { if (!art[t]) { HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(101 + t), (LPCWSTR)RT_RCDATA); HGLOBAL g = r ? LoadResource(nullptr, r) : nullptr; if (g) { IStream*s = SHCreateMemStream((BYTE*)LockResource(g), SizeofResource(nullptr, r)); if (s) { art[t] = Image::FromStream(s); s->Release(); } } } return art[t]; }
static void round_rect(GraphicsPath&p, RectF r, float d) { d = min(d, min(r.Width, r.Height)); p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90); p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure(); }
static void text(Graphics&g, const wstring&s, RectF r, double size, Color c, bool bold = false, StringAlignment h = StringAlignmentNear, bool wrap = false, StringTrimming trim = StringTrimmingEllipsisCharacter) {
    static const wchar_t*face = [] { for (auto n : {L"Segoe UI", L"Arial"}) { FontFamily y(n); if (y.IsAvailable()) return n; } return L"Tahoma"; }();
    Font f(face, (REAL)(size * k), bold ? FontStyleBold : FontStyleRegular, UnitPixel); SolidBrush b(c); StringFormat q(StringFormat::GenericTypographic()); q.SetAlignment(h); q.SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter); q.SetTrimming(trim); q.SetFormatFlags(wrap ? 0 : StringFormatFlagsNoWrap); g.DrawString(s.c_str(), -1, &f, r, &q, &b); }
static RectF rf(double x, double y, double w, double h) { return RectF((REAL)(x * k), (REAL)(y * k), (REAL)(w * k), (REAL)(h * k)); }
static bool ready() { return L->state == Launcher::Ready; }

static void paint(Graphics&g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); g.SetInterpolationMode(InterpolationModeHighQualityBicubic); g.SetPixelOffsetMode(PixelOffsetModeHighQuality); g.Clear(back);
    if (Image*a = picture(L->s.title)) { double iw = a->GetWidth(), ih = a->GetHeight(), sw = min(iw, ih * W / HEAD), sh = min(ih, iw * HEAD / W); g.DrawImage(a, rf(0, 0, W, HEAD), (REAL)((iw - sw) / 2), (REAL)((ih - sh) / 2), (REAL)sw, (REAL)sh, UnitPixel); }
    { RectF r = rf(0, HEAD - 40, W, 41); LinearGradientBrush b(RectF(r.X, r.Y - 1, r.Width, r.Height + 2), Color(0, back.GetR(), back.GetG(), back.GetB()), back, LinearGradientModeVertical); g.FillRectangle(&b, r); }
    text(g, L"Display", rf(24, 484, 300, 24), 17, white, true); text(g, L"Graphics", rf(388, 484, 300, 24), 17, white, true);
    text(g, L"Mode", rf(24, 516, 150, 28), 13.5, white); text(g, L"Window shape", rf(24, 550, 150, 28), 13.5, white); text(g, L"Window size", rf(24, 584, 150, 28), 13.5, white);
    text(g, L"Widescreen races", rf(388, 516, 240, 28), 13.5, white); text(g, L"60 frames a second", rf(388, 550, 240, 28), 13.5, white); text(g, L->note(), rf(388, 582, 328, 40), 12.5, grey, false, StringAlignmentNear, true);
    double right = ready() ? 336 : 200, w = W - 48 - right - 12, y = 632; bool two = !L->error.empty() || !ready();
    if (ready()) { if (!two) y += 8; text(g, L->status(), rf(24, y, w, 18), 13.5, white); text(g, L->folder.wstring(), rf(24, y + 19, w, 16), 11.5, grey, false, StringAlignmentNear, false, StringTrimmingEllipsisPath); if (two) text(g, L->error, rf(24, y + 37, w, 34), 11.5, warm, false, StringAlignmentNear, true); }
    else { text(g, L->status(), rf(24, y, w, L->error.empty() ? 68 : 34), 12.5, white, false, StringAlignmentNear, true); if (!L->error.empty()) text(g, L->error, rf(24, y + 36, w, 34), 11.5, warm, false, StringAlignmentNear, true); }
}
static void draw_button(const DRAWITEMSTRUCT*d) {
    int id = (int)d->CtlID, w = d->rcItem.right, h = d->rcItem.bottom; Bitmap bm(w, h, PixelFormat32bppRGB); { Graphics g(&bm); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHighQuality); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit); g.Clear(back);
        const Settings&s = L->s; bool off = d->itemState & ODS_DISABLED, down = d->itemState & ODS_SELECTED, focus = (d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT), on = false; wstring t; int group = id / 10 * 10, n = id - group;
        RectF r(0.5f, 0.5f, (REAL)w - 1, (REAL)h - 1);
        if (id == WIDE || id == SMOOTH) { // a switch at the right end of its row
            on = id == WIDE ? s.widescreen : s.smooth; float sw = (float)px(42), sh = (float)px(22); RectF q((REAL)w - sw - (REAL)px(3), ((REAL)h - sh) / 2, sw, sh); GraphicsPath p; round_rect(p, q, sh); SolidBrush b(on ? accent : soft); g.FillPath(&b, &p); if (!on) { Pen e(line); g.DrawPath(&e, &p); }
            float m = (float)px(3), c = sh - 2 * m; SolidBrush kn(white); g.FillEllipse(&kn, on ? q.GetRight() - m - c : q.X + m, q.Y + m, c, c); if (focus) { Pen e(white, (REAL)max(1, px(1.5))); GraphicsPath f; q.Inflate((REAL)px(2), (REAL)px(2)); round_rect(f, q, q.Height); g.DrawPath(&e, &f); } }
        else { bool seg = group == TITLE || group == MODE || group == SHAPE;
            if (seg) { on = group == TITLE ? s.title == n : group == MODE ? s.fullscreen == (n == 1) : s.shape == n; t = group == TITLE ? titles[n].name : group == MODE ? (n ? L"Full screen" : L"Window") : shapes[n]; }
            else if (id == SIZE_) t = std::to_wstring(s.window.w) + L" \u00d7 " + std::to_wstring(s.window.h);
            else if (id == PLAY) { t = L"Play"; on = true; } else if (id == SAVES) t = L"Show Saves"; else { t = ready() ? L"Change Folder\u2026" : L"Choose Game Folder\u2026"; on = !ready(); }
            Color f = on ? accent : soft; if (down) f = Color(255, (BYTE)(f.GetR() * 4 / 5), (BYTE)(f.GetG() * 4 / 5), (BYTE)(f.GetB() * 4 / 5)); if (off) f = on ? Color(255, 78, 38, 38) : Color(255, 24, 29, 46);
            GraphicsPath p; round_rect(p, r, (float)px(12)); SolidBrush b(f); g.FillPath(&b, &p); if (!on && !off) { Pen e(line); g.DrawPath(&e, &p); } Color ink = off ? Color(255, 112, 118, 136) : white;
            text(g, t, RectF((REAL)px(id == SIZE_ ? 12 : 4), 0, (REAL)(w - px(id == SIZE_ ? 30 : 8)), (REAL)h), group == TITLE || group == FOLDER ? 13.5 : 12.5, ink, id == PLAY, id == SIZE_ ? StringAlignmentNear : StringAlignmentCenter);
            if (id == SIZE_) { Pen e(ink, (REAL)max(1.0, 1.5 * k)); float cx = (float)(w - px(15)), cy = (float)h / 2, a = (float)(4 * k); PointF v[3] = {{cx - a, cy - a / 2}, {cx, cy + a / 2}, {cx + a, cy - a / 2}}; g.DrawLines(&e, v, 3); }
            if (focus) { Pen e(white, (REAL)max(1.0, 1.5 * k)); RectF q = r; q.Inflate(-(REAL)(1.5 * k), -(REAL)(1.5 * k)); GraphicsPath c; round_rect(c, q, (float)px(10)); g.DrawPath(&e, &c); } } }
    Graphics o(d->hDC); o.DrawImage(&bm, 0, 0, w, h);
}
/// The texts screen readers get, what can be used, and everything drawn again.
static void refresh() {
    const Settings&s = L->s; auto name = [](int id, const wstring&t) { SetWindowTextW(ctl[id], t.c_str()); }; auto sel = [](bool b) { return b ? L", selected" : L""; };
    for (int i = 0; i < 3; i++) { name(TITLE + i, wstring(titles[i].name) + sel(s.title == i)); name(SHAPE + i, wstring(L"Window shape ") + shapes[i] + sel(s.shape == i)); EnableWindow(ctl[SHAPE + i], !s.fullscreen && s.widescreen); }
    name(MODE, wstring(L"Window") + sel(!s.fullscreen)); name(MODE + 1, wstring(L"Full screen") + sel(s.fullscreen)); name(SIZE_, L"Window size " + std::to_wstring(s.window.w) + L" by " + std::to_wstring(s.window.h)); EnableWindow(ctl[SIZE_], !s.fullscreen);
    name(WIDE, wstring(L"Widescreen races, ") + (s.widescreen ? L"on" : L"off")); name(SMOOTH, wstring(L"60 frames a second, ") + (s.smooth ? L"on" : L"off")); name(PLAY, L"Play"); name(SAVES, L"Show Saves"); name(FOLDER, ready() ? L"Change Folder\u2026" : L"Choose Game Folder\u2026");
    ShowWindow(ctl[PLAY], ready() ? SW_SHOW : SW_HIDE); ShowWindow(ctl[SAVES], ready() ? SW_SHOW : SW_HIDE); ShowWindow(ctl[FOLDER], L->state == Launcher::NotBuilt ? SW_HIDE : SW_SHOW);
    if (ready()) MoveWindow(ctl[FOLDER], px(W - 24 - 336), px(644), px(122), px(34), TRUE); else MoveWindow(ctl[FOLDER], px(W - 24 - 190), px(644), px(190), px(34), TRUE);
    if (!IsWindowVisible(GetFocus()) || !IsWindowEnabled(GetFocus())) if (IsWindowVisible(win)) SetFocus(ctl[ready() ? PLAY : FOLDER]);
    RedrawWindow(win, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN); }
static void place() {
    auto at = [](int id, double x, double y, double w, double h) { MoveWindow(ctl[id], px(x), px(y), px(w), px(h), FALSE); };
    at(TITLE, 24, 432, 104, 34); at(TITLE + 1, 132, 432, 104, 34); at(TITLE + 2, 240, 432, 124, 34); for (int i = 0; i < 2; i++) at(MODE + i, 182 + i * 86, 517, 84, 27); for (int i = 0; i < 3; i++) at(SHAPE + i, 182 + i * 57.33, 551, 55.33, 27); at(SIZE_, 182, 585, 170, 27);
    at(WIDE, 656, 517, 60, 27); at(SMOOTH, 656, 551, 60, 27); at(SAVES, W - 24 - 208, 644, 98, 34); at(PLAY, W - 24 - 104, 644, 104, 34); }
/// The scale of the display, less on one that is too low for the whole window.
static void resize(UINT dpi, const POINT*where) {
    MONITORINFO m = {}; m.cbSize = sizeof m; GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTOPRIMARY), &m); RECT r = {0, 0, 0, 0}; DWORD st = (DWORD)GetWindowLongPtrW(win, GWL_STYLE); AdjustWindowRectExForDpi(&r, st, FALSE, 0, dpi); int bw = r.right - r.left, bh = r.bottom - r.top, sw = m.rcWork.right - m.rcWork.left, sh = m.rcWork.bottom - m.rcWork.top;
    k = min(dpi / 96.0, min((sh - bh) / (double)H, (sw - bw) / (double)W)); int w = px(W) + bw, h = px(H) + bh, x = where ? where->x : m.rcWork.left + (sw - w) / 2, y = where ? where->y : m.rcWork.top + (sh - h) / 2; SetWindowPos(win, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); place(); }
static void choose() {
    IFileOpenDialog*d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return; DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    wstring t = wstring(L"Choose your ") + titles[L->s.title].name + L" folder (the one with " + titles[L->s.title].program + L")"; d->SetTitle(t.c_str());
    if (SUCCEEDED(d->Show(win))) { IShellItem*i = nullptr; if (SUCCEEDED(d->GetResult(&i))) { PWSTR p = nullptr; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) L->use(p); CoTaskMemFree(p); i->Release(); } } d->Release(); refresh(); }
static void command(int id) {
    Settings&s = L->s; if (L->game) return; int n = id % 10;
    if (id >= TITLE && id < TITLE + 3) { s.title = n; L->error.clear(); L->look(); } else if (id == MODE || id == MODE + 1) s.fullscreen = n == 1; else if (id >= SHAPE && id < SHAPE + 3) s.reshape(true, n); else if (id == WIDE) s.reshape(!s.widescreen, s.shape); else if (id == SMOOTH) s.smooth = !s.smooth;
    else if (id == SIZE_) { HMENU m = CreatePopupMenu(); auto&c = s.choices(); for (size_t i = 0; i < c.size(); i++) AppendMenuW(m, MF_STRING | (c[i] == s.window ? MF_CHECKED : 0), i + 1, (std::to_wstring(c[i].w) + L" \u00d7 " + std::to_wstring(c[i].h)).c_str()); RECT r; GetWindowRect(ctl[SIZE_], &r); int i = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, win, nullptr); DestroyMenu(m); if (i > 0) s.window = c[(size_t)i - 1]; }
    else if (id == FOLDER) { choose(); return; } else if (id == SAVES) { std::error_code e; fs::create_directories(L->saves(), e); ShellExecuteW(win, L"open", L->saves().c_str(), nullptr, nullptr, SW_SHOWNORMAL); return; }
    else if (id == PLAY) { if (L->play()) { AllowSetForegroundWindow(L->pid); ShowWindow(win, SW_HIDE); HANDLE w; RegisterWaitForSingleObject(&w, L->game, [](void*, BOOLEAN) { PostMessageW(win, ENDED, 0, 0); }, nullptr, INFINITE, WT_EXECUTEONLYONCE); return; } refresh(); return; }
    L->save(); refresh(); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: win = h; for (int id : {TITLE, TITLE + 1, TITLE + 2, MODE, MODE + 1, SHAPE, SHAPE + 1, SHAPE + 2, SIZE_, WIDE, SMOOTH, FOLDER, SAVES, PLAY}) ctl[id] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | (id == TITLE || id == MODE || id == SHAPE || id >= SIZE_ ? WS_GROUP : 0), 0, 0, 10, 10, h, (HMENU)(INT_PTR)id, nullptr, nullptr); DragAcceptFiles(h, TRUE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: case WM_PAINT: { PAINTSTRUCT p; HDC d = m == WM_PAINT ? BeginPaint(h, &p) : (HDC)w; RECT r; GetClientRect(h, &r); if (r.right > 0 && r.bottom > 0) { Bitmap b(r.right, r.bottom, PixelFormat32bppRGB); { Graphics g(&b); paint(g); } Graphics g(d); g.DrawImage(&b, 0, 0, r.right, r.bottom); } if (m == WM_PAINT) EndPaint(h, &p); return 0; }
    case WM_DRAWITEM: draw_button((DRAWITEMSTRUCT*)l); return TRUE;
    case WM_COMMAND: if (LOWORD(w) == IDOK) { command(ready() ? PLAY : FOLDER); return 0; } if (HIWORD(w) == BN_CLICKED && LOWORD(w) >= TITLE) command(LOWORD(w)); return 0;
    case DM_GETDEFID: { int id = GetDlgCtrlID(GetFocus()); return MAKELRESULT(id >= FOLDER ? id : ready() ? PLAY : FOLDER, DC_HASDEFID); }
    case WM_DROPFILES: { wchar_t b[2048]; if (DragQueryFileW((HDROP)w, 0, b, 2048)) L->use(b); DragFinish((HDROP)w); refresh(); return 0; }
    case WM_ACTIVATEAPP: if (w && L && !L->game && IsWindowVisible(h)) { L->look(); refresh(); } return 0;      // a drive connected or removed meanwhile
    case WM_DPICHANGED: { const RECT*r = (RECT*)l; POINT p = {r->left, r->top}; resize(HIWORD(w), &p); refresh(); return 0; }
    case ENDED: L->ended(); ShowWindow(h, SW_SHOW); SetForegroundWindow(h); refresh(); return 0;      // back to choose another game or to quit
    case WM_DESTROY: PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l); }
static bool open_window(bool show) {
    WNDCLASSEXW c = {}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1)); c.hIconSm = c.hIcon; c.lpszClassName = L"ScreamerLauncher"; RegisterClassExW(&c);
    if (!CreateWindowExW(0, c.lpszClassName, L"Screamer", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, W, H, nullptr, nullptr, c.hInstance, nullptr)) return false;
    BOOL dark = TRUE; DwmSetWindowAttribute(win, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof dark); resize(GetDpiForWindow(win), nullptr); if (show) { ShowWindow(win, SW_SHOW); SetForegroundWindow(win); } refresh(); SetFocus(ctl[ready() ? PLAY : FOLDER]); return true; }
#ifdef LAUNCHER_TEST
#include "../tests/launcher_test.cpp"
#else
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    if (HWND o = FindWindowW(L"ScreamerLauncher", nullptr)) { if (IsWindowVisible(o)) { SetForegroundWindow(o); return 0; } }      // open already
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); GdiplusStartupInput gi; ULONG_PTR gt; GdiplusStartup(&gt, &gi, nullptr); Launcher la; L = &la; if (!open_window(true)) return 1;
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!IsDialogMessageW(win, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } return (int)m.wParam; }
#endif
