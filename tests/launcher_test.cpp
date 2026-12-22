// Included by win/launcher.cpp (LAUNCHER_TEST): the checks of launcher_test.swift for the Windows launcher. usage: OUTDIR GAMES_DIR
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s | %s\n", __LINE__, #x, utf8(L->error + L" | " + L->status()).c_str()); fflush(stdout); _exit(1); } } while (0)
static fs::path outdir;
static void snap(const wchar_t*name) {
    refresh(); Bitmap b(px(W), px(H), PixelFormat32bppRGB); { Graphics g(&b); paint(g); }
    for (auto [id, h] : ctl) if (GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE) { RECT r; GetWindowRect(h, &r); MapWindowPoints(nullptr, win, (POINT*)&r, 2); int w = r.right - r.left, hh = r.bottom - r.top; Bitmap c(w, hh, PixelFormat32bppRGB);
        { Graphics g(&c); HDC d = g.GetHDC(); DRAWITEMSTRUCT i = {}; i.CtlID = (UINT)id; i.hDC = d; i.rcItem = {0, 0, w, hh}; i.itemState = (IsWindowEnabled(h) ? 0u : (UINT)ODS_DISABLED) | (id == PLAY ? (UINT)ODS_FOCUS : 0u); draw_button(&i); g.ReleaseHDC(d); } Graphics g(&b); g.DrawImage(&c, r.left, r.top, w, hh); }
    CLSID png = {}; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png); CHECK(b.Save((outdir / (wstring(name) + L".png")).c_str(), &png, nullptr) == Ok); }
static void press(int id) { SendMessageW(win, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)ctl[id]); }
int wmain(int ac, wchar_t**av) {
    if (ac < 3) return 2; outdir = av[1]; fs::path games = av[2]; CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); GdiplusStartupInput gi; ULONG_PTR gt; GdiplusStartup(&gt, &gi, nullptr); Launcher la; L = &la; CHECK(open_window(true));
    fs::path bad = outdir / L"bad"; fs::create_directories(bad); for (auto&f : L->s.folder) f.clear(); L->use(bad); CHECK(!L->error.empty()); printf("empty: %s\n", utf8(L->error).c_str());
    std::ofstream(bad / "starth.exe") << "other"; L->use(bad); CHECK(!L->error.empty()); printf("other version: %s\n", utf8(L->error).c_str()); L->state = Launcher::None; snap(L"1wrong");
    L->s.folder[0] = L"Q:\\Gone\\Screamer"; L->error.clear(); L->look(); CHECK(L->state == Launcher::Gone); snap(L"2gone");
    L->use(games / L"Screamer 2"); CHECK(ready() && L->s.title == 1 && L->error.empty()); L->use(games / L"Screamer"); CHECK(ready() && L->s.title == 0);
    { Launcher n; CHECK(n.s.folder[0] == L->s.folder[0] && n.s.folder[1] == L->s.folder[1] && n.s.title == 0 && n.state == Launcher::Ready); }      // remembered
    press(SHAPE + 2); CHECK((L->s.window == ::Size{1680, 720})); press(WIDE); CHECK((L->s.window == ::Size{960, 720})); CHECK(!IsWindowEnabled(ctl[SHAPE])); press(SMOOTH); CHECK(!L->s.smooth); snap(L"3classic"); printf("%s\n", utf8(L->command()).c_str());
    press(WIDE); press(SHAPE + 1); press(SMOOTH); press(MODE + 1); CHECK(L->s.fullscreen && !IsWindowEnabled(ctl[SIZE_])); snap(L"4full"); printf("%s\n", utf8(L->command()).c_str()); press(MODE);
    { Ini i(L->ini); CHECK(i.get("video", "window") == "1280x720" && i.get("video", "shape") == "16:9" && i.get("video", "smooth") == "1"); i.set("other", "kept", "yes"); CHECK(i.save()); L->save(); CHECK(Ini(L->ini).get("other", "kept") == "yes"); }
    L->use(games / L"Screamer Rally"); CHECK(ready() && L->s.title == 2 && L->error.empty());
    for (int t = 0; t < 3; t++) { press(TITLE + t); CHECK(L->s.title == t && ready()); snap((wstring(L"5") + wide(titles[t].id)).c_str()); press(PLAY); CHECK(L->game); CHECK(!IsWindowVisible(win)); MSG m; while (L->game && GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m); CHECK(L->error.empty()); CHECK(IsWindowVisible(win)); printf("%s ended normally\n", utf8(titles[t].name).c_str()); }
    double was = k; resize(192, nullptr); printf("scale %.2f, at twice the size %.2f\n", was, k); k = 2; place(); if (ready()) MoveWindow(ctl[FOLDER], px(W - 24 - 336), px(644), px(122), px(34), TRUE); snap(L"6big"); puts("launcher ok"); fflush(stdout); return 0; }
