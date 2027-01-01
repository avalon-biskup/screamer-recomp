// Included by win/launcher.cpp and linux/launcher.cpp (SHARE_TEST): the checks of share_test.swift for the shared version. usage: OUTDIR GAMES_DIR
#ifdef _WIN32
#define U8(x) utf8(x)
static void pump() { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); }      // (converting goes on by the window's own timer)
static void press(int id) { SendMessageW(win, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)ctl[id]); }
static bool on(int id) { return IsWindowVisible(ctl[id]); }
static string label(int id) { wchar_t t[80]; GetWindowTextW(ctl[id], t, 80); return utf8(t); }
#define nap(ms) Sleep(ms)
#else
#define U8(x) string(x)
static void pump() { SDL_Event e; while (SDL_PollEvent(&e)) handle(e); if (L->step()) refresh(); }
static void press(int id) { command(id); }
static bool on(int id) { return visible(id); }
static string label(int) { return ""; }
#define nap(ms) SDL_Delay(ms)
#endif
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s | %s | %s\n", __LINE__, #x, U8(L->error).c_str(), U8(L->status()).c_str()); fflush(stdout); _exit(1); } } while (0)
static fs::path outdir;
static void snap(const char*name) {
    refresh(); string f = string(name) + ".png";
#ifdef _WIN32
    Bitmap b(px(W), px(H), PixelFormat32bppRGB); { Graphics g(&b); paint(g); }
    for (auto [id, h] : ctl) if (GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE) { RECT r; GetWindowRect(h, &r); MapWindowPoints(nullptr, win, (POINT*)&r, 2); int w = r.right - r.left, hh = r.bottom - r.top; Bitmap c(w, hh, PixelFormat32bppRGB);
        { Graphics g(&c); HDC d = g.GetHDC(); DRAWITEMSTRUCT i = {}; i.CtlID = (UINT)id; i.hDC = d; i.rcItem = {0, 0, w, hh}; i.itemState = IsWindowEnabled(h) ? 0u : (UINT)ODS_DISABLED; draw_button(&i); g.ReleaseHDC(d); } Graphics g(&b); g.DrawImage(&c, r.left, r.top, w, hh); }
    CLSID png = {}; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png); CHECK(b.Save((outdir / f).c_str(), &png, nullptr) == Ok);
#else
    show(); SDL_Surface*s = SDL_CreateSurfaceFrom(can.w, can.h, SDL_PIXELFORMAT_XRGB8888, can.px.data(), can.w * 4); CHECK(s && SDL_SavePNG(s, (outdir / f).c_str())); SDL_DestroySurface(s);
#endif
}
static void wait_done() { refresh(); while (L->busy()) { pump(); nap(20); } pump(); }
static int run(const fs::path&out, const fs::path&games) {
    outdir = out; Launcher la; L = &la; CHECK(shared()); CHECK(open_window(
#ifdef _WIN32
        true      // (seen by nobody: tests/wine.sh)
#endif
    ));
    press(TITLE + 2); CHECK(L->state == Launcher::None && !on(PLAY)); snap("0rally"); press(TITLE); CHECK(L->state == Launcher::None && !on(PLAY)); snap("1first");
    fs::path bad = out / "setup.exe"; std::ofstream(bad) << "x"; L->use(bad); CHECK(L->busy()); wait_done(); CHECK(U8(L->error).find("installer") != string::npos && !playable()); snap("2installer");
    L->use(out / "No CD"); wait_done(); CHECK(U8(L->error).find("CD image is missing") != string::npos && !playable()); snap("2nocd");
    // stopped in the middle
    L->use(games / "Screamer"); refresh(); while (L->busy() && L->at < 0.4) { pump(); nap(20); } CHECK(L->busy() && L->error.empty() && !on(PLAY) && !on(SAVES)); snap("3converting"); CHECK(!L->play()); press(FOLDER); wait_done(); CHECK(!playable() && L->error.empty() && L->s.folder[0].empty()); printf("cancelled\n"); fflush(stdout);
    // each game, from what a player may have
    L->use(games / "Screamer"); wait_done(); CHECK(ready()); snap("4ready"); L->use(games / "Screamer 2"); CHECK(L->s.title == 1); wait_done(); CHECK(ready()); press(TITLE + 2); L->use(games / "Screamer Rally" / "CD.cue"); wait_done(); CHECK(ready()); CHECK(fs::path(L->s.folder[2]) == unpacked(2));
    { Launcher n; CHECK(n.state == Launcher::Ready && n.s.folder[2] == L->s.folder[2]); } for (auto&e : fs::directory_iterator(converted_dir())) { string f = e.path().filename().string(); CHECK(f.rfind("work-", 0) != 0 && e.path().extension() != ".new"); }
    for (int t = 0; t < 3; t++) { press(TITLE + t); CHECK(ready()); CHECK(L->play()); for (;;) { nap(50);
#ifdef _WIN32
            if (WaitForSingleObject(L->game, 0) == WAIT_OBJECT_0) { L->ended(); break; }
#else
            if (L->ended()) break;
#endif
        } CHECK(L->error.empty()); printf("%s ended normally\n", U8(titles[t].name).c_str()); fflush(stdout); }
    // a newer converter: set up again
    press(TITLE); std::ofstream(converted_dir() / "screamer1.made") << "old 1\n"; L->look(); CHECK(L->state == Launcher::Found && playable() && !ready()); refresh(); CHECK(on(PLAY) && !on(SAVES)); if (!label(PLAY).empty()) CHECK(label(PLAY) == "Set Up"); snap("5again"); press(PLAY); CHECK(L->busy()); wait_done(); CHECK(ready());
    puts("shared launcher ok"); fflush(stdout); return 0; }
#ifdef _WIN32
int wmain(int n, wchar_t**a) { if (n < 3) return 2; CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); GdiplusStartupInput gi; ULONG_PTR gt; GdiplusStartup(&gt, &gi, nullptr); return run(a[1], a[2]); }
#else
int main(int n, char**a) { return n < 3 ? 2 : run(a[1], a[2]); }
#endif
