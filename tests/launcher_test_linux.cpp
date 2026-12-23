// Included by linux/launcher.cpp (LAUNCHER_TEST): the checks of launcher_test.cpp for the Linux launcher. usage: OUTDIR GAMES_DIR
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s | %s | %s\n", __LINE__, #x, L->error.c_str(), L->status().c_str()); fflush(stdout); _exit(1); } } while (0)
static fs::path outdir;
static void snap(const char*name) { refresh(); show(); SDL_Surface*s = SDL_CreateSurfaceFrom(can.w, can.h, SDL_PIXELFORMAT_XRGB8888, can.px.data(), can.w * 4); CHECK(s && SDL_SavePNG(s, (outdir / (string(name) + ".png")).c_str())); SDL_DestroySurface(s); }
static void at(double x, double y, Uint32 type) { SDL_Event e = {}; e.type = type; float d = SDL_GetWindowPixelDensity(win), a = (float)((x * can.k + can.ox) / d), b = (float)((y * can.k + can.oy) / d); if (type == SDL_EVENT_MOUSE_MOTION) { e.motion.x = a; e.motion.y = b; } else { e.button.x = a; e.button.y = b; e.button.button = 1; e.button.clicks = 1; } handle(e); }
static void click(Rect r) { double x = r.x + r.w / 2, y = r.y + r.h / 2; at(x, y, SDL_EVENT_MOUSE_MOTION); at(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN); at(x, y, SDL_EVENT_MOUSE_BUTTON_UP); }
static void press(int id) { click(place(id)); }
static void type(SDL_Keycode k) { SDL_Event e = {}; e.type = SDL_EVENT_KEY_DOWN; e.key.key = k; handle(e); }
static string line_() { string s; for (auto&a : L->command()) s += "[" + a + "] "; return s; }
int main(int ac, char**av) {
    if (ac < 3) return 2; outdir = av[1]; fs::path games = av[2]; Launcher la; L = &la; CHECK(open_window()); show(); printf("%s, scale %.2f, %d x %d\n", SDL_GetCurrentVideoDriver(), can.k, can.w, can.h);
    CHECK(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    fs::path bad = outdir / "bad"; fs::create_directories(bad); for (auto&f : L->s.folder) f.clear(); L->use(bad); CHECK(!L->error.empty()); printf("empty: %s\n", L->error.c_str());
    std::ofstream(bad / "starth.exe") << "other"; L->use(bad); CHECK(!L->error.empty()); printf("other version: %s\n", L->error.c_str()); L->state = Launcher::None; snap("1wrong");
    L->s.folder[0] = "/gone/Screamer"; L->error.clear(); L->look(); CHECK(L->state == Launcher::Gone); snap("2gone");
    L->use(games / "Screamer 2"); CHECK(ready() && L->s.title == 1 && L->error.empty()); L->use((games / "Screamer").string() + "/"); CHECK(ready() && L->s.title == 0);
    { Launcher n; CHECK(n.s.folder[0] == L->s.folder[0] && n.s.folder[1] == L->s.folder[1] && n.s.title == 0 && n.state == Launcher::Ready); }      // remembered
    snap("3plain"); press(SHAPE + 2); CHECK((L->s.window == Size{1680, 720})); press(WIDE); CHECK((L->s.window == Size{960, 720})); CHECK(!enabled(SHAPE)); press(SHAPE); CHECK(!L->s.widescreen); press(SMOOTH); CHECK(!L->s.smooth); snap("3classic"); printf("%s\n", line_().c_str());
    press(WIDE); press(SHAPE + 1); press(SMOOTH); press(MODE + 1); CHECK(L->s.fullscreen && !enabled(SIZE_)); snap("4full"); printf("%s\n", line_().c_str()); press(MODE);
    press(SIZE_); CHECK(menu); click(menu_row(3)); CHECK(!menu && (L->s.window == Size{1920, 1080})); press(SIZE_); snap("4menu"); type(SDLK_UP); type(SDLK_UP); type(SDLK_RETURN); CHECK((L->s.window == Size{1280, 720}));      // the mouse, then the keys
    focus = TITLE; type(SDLK_RIGHT); CHECK(L->s.title == 1 && focus == TITLE + 1); type(SDLK_LEFT); CHECK(L->s.title == 0); for (int i = 0; i < 40 && focus != SMOOTH; i++) type(SDLK_TAB); CHECK(focus == SMOOTH); type(SDLK_SPACE); CHECK(!L->s.smooth); snap("4keys"); type(SDLK_SPACE); CHECK(L->s.smooth);
    { Ini i(L->ini); CHECK(i.get("video", "window") == "1280x720" && i.get("video", "shape") == "16:9" && i.get("video", "smooth") == "1"); i.set("other", "kept", "yes"); CHECK(i.save()); L->save(); CHECK(Ini(L->ini).get("other", "kept") == "yes"); }
    L->s.title = 2; L->s.folder[2].clear(); chosen(nullptr, nullptr, 0); SDL_Event e; while (SDL_PollEvent(&e)) handle(e); CHECK(browsing); enter(games); snap("4browse"); for (int i = 0; i < (int)dirs.size(); i++) if (dirs[(size_t)i].filename() == "Screamer Rally") sel = i + 1; CHECK(sel); type(SDLK_RETURN); CHECK(!browsing && ready() && L->s.title == 2 && L->error.empty());   // no folder dialog on this desktop
    CHECK(url("/a b/\u00c9") == "file:///a%20b/%C3%89");
    for (int t = 0; t < 3; t++) { press(TITLE + t); CHECK(L->s.title == t && ready()); snap((string("5") + titles[t].id).c_str()); press(PLAY); CHECK(L->game); CHECK(SDL_GetWindowFlags(win) & SDL_WINDOW_HIDDEN); while (!after_game()) { while (SDL_PollEvent(&e)) handle(e); SDL_Delay(20); } CHECK(L->error.empty()); CHECK(!(SDL_GetWindowFlags(win) & SDL_WINDOW_HIDDEN)); printf("%s ended normally\n", titles[t].name); fflush(stdout); }
    SDL_SetWindowSize(win, W * 2, H * 2); SDL_SyncWindow(win); snap("6big"); printf("at twice the size: scale %.2f\n", can.k); puts("launcher ok"); return 0; }
