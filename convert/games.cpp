// Made by convert/mkgames.py from tools/games/*.py: do not edit
#include "games.h"
#include <cstdio>
#include <cstdlib>
static void bad(const std::string &s) { fprintf(stderr, "patch does not fit: %s\n", s.c_str()); exit(4); }
static Patch rep(std::string a, std::string b) { return [=](std::string s) { size_t p = 0; bool any = false; while ((p = s.find(a, p)) != s.npos) { s.replace(p, a.size(), b); p += b.size(); any = true; } if (!any) bad(s); return s; }; }
static Patch pre(std::string c) { return [=](std::string s) { return c + s; }; }
// c.r[N]=X;  ->  c.r[N]=f(X);
static Patch wrap(std::string f) { return [=](std::string s) { if (s.size() < 9 || s.compare(0, 4, "c.r[") || s.compare(5, 2, "]=") || s.back() != ';') bad(s); return s.substr(0, 7) + f + "(" + s.substr(7, s.size() - 8) + ");"; }; }
[[maybe_unused]] static Patch both(Patch a, Patch b) { return [=](std::string s) { return b(a(s)); }; }
bool game_info(const std::string &id, Game &g) {
    g = {}; g.name = id;
    if (id == "screamer1") {
        g.hooks[0x8ac78] = "view_draw();";
        g.hooks[0x81ab0] = "world_draw();";
        g.hooks[0x4c850] = "set_view();";
        g.hooks[0x2aa98] = "flip();RET(4);";
        g.hooks[0x25020] = "op(0);";
        g.hooks[0x25af0] = "op(1);";
        g.hooks[0x25d28] = "op(2);";
        g.hooks[0x102e4] = "op(3);";
        g.hooks[0x102b0] = "op(4);";
        g.hooks[0x1075f] = "op(5);";
        g.hooks[0x107a1] = "op(6);";
        g.hooks[0x8c160] = "op(7);";
        g.hooks[0x8c150] = "op(8);";
        g.hooks[0x24da0] = "pad_in();";
        for (uint32_t a : {0xcaaaf, 0xcab4a, 0xd77a1, 0xd78e2, 0xd7b3f, 0xd7c6f, 0xd848f, 0xd852a, 0xd8675, 0xd86ff, 0xda987, 0xdaab0, 0xdaceb, 0xdae17}) g.patches[a] = rep("0x13fu", "(0x13fu+wo)");
        for (uint32_t a : {0x83673}) g.patches[a] = rep("0x13f0000u", "(0x13f0000u+(wo<<16))");
        for (uint32_t a : {0xcae84, 0xcaed8, 0xcaf10, 0xcb0f7, 0xcb118, 0xcb216, 0xcb238, 0xcd22c, 0xcd288, 0xcd2ee, 0xcd579, 0xcd5b8, 0xcd83a, 0xcd859, 0xd5123, 0xd51b2, 0xd523c, 0xd5585, 0xd55d8, 0xd586a, 0xd5889, 0xd8864, 0xd88b8, 0xd88f0, 0xd8ad7, 0xd8af8, 0xd8bf6, 0xd8c18, 0xdb16b, 0xdb1f4, 0xdb26a, 0xdb595, 0xdb5d4, 0xdb849, 0xdb868, 0xdc0ec, 0xdc148, 0xdc1ae, 0xdc439, 0xdc478, 0xdc6ee, 0xdc70d}) g.patches[a] = rep("0x27f0000u", "(rx<<16)");
        for (uint32_t a : {0xcaec8, 0xcaf00, 0xcd276, 0xcd2dc, 0xd519e, 0xd5228, 0xd88a8, 0xd88e0, 0xdb1e2, 0xdb258, 0xdc136, 0xdc19c}) g.patches[a] = rep("0x27fu", "rx");
        for (uint32_t a : {0x83ced}) g.patches[a] = pre("c.r[0]-=(u32)((s32)wo/2);");
        for (uint32_t a : {0x1fc40}) g.patches[a] = pre("idle(0x107f9u+0x400000u,2);");
        for (uint32_t a : {0x1fc4b}) g.patches[a] = pre("tw_tick(r32(0x107f9u+0x400000u));");
        for (uint32_t a : {0x82eae, 0x82ed3, 0x83168, 0x8318d}) g.patches[a] = wrap("corner_x");
        for (uint32_t a : {0x82eb3, 0x82ed8, 0x8316d, 0x83192}) g.patches[a] = wrap("corner_z");
        for (uint32_t a : {0x82ecd, 0x82ed0, 0x82ef3, 0x82ef6, 0x83187, 0x8318a, 0x831ad, 0x831b0}) g.patches[a] = rep("(0xeu)", "(0xcu)");
        for (uint32_t a : {0x2500d}) g.patches[a] = pre("pad_out();");
        g.entries = {0x25b10};
        g.ds_dyn = {{0xc6000, 0xe8000}};
        g.hot = {0xd5610, 0xdc4a4, 0xd54a0, 0x83ca8};
        return true;
    }
    if (id == "screamer2") {
        for (uint32_t i = 0; i < 130; i++) g.hooks[0xf064c + i*5] = "glide_call(" + std::to_string(i) + ");return;";
        g.hooks[0x54d2c] = "set_view();";
        g.hooks[0x4c464] = "hud_begin();";
        g.hooks[0x34954] = "if(view_call(0))RET(4);";
        g.hooks[0x4f658] = "if(view_call(1))RET(4);";
        g.hooks[0x3a0a0] = "pad_in();";
        for (uint32_t a : {0xd0c5e, 0xd0d97, 0xd0ff2, 0xd112e, 0xd1930, 0xd19bb, 0xd1b1c, 0xd1bb2, 0xd6cb0, 0xd6dbd, 0xd6fd0, 0xd70e0}) g.patches[a] = rep("0x13fu", "(0x13fu+wx)");
        for (uint32_t a : {0x7c548, 0x7c64c}) g.patches[a] = rep("0x13f0000u", "(0x13f0000u+(wx<<16))");
        for (uint32_t a : {0xcc039, 0xcc088, 0xcc27f, 0xcc29e, 0xcfe19, 0xcfe68, 0xd005d, 0xd007c, 0xd0679, 0xd06c8, 0xd08bd, 0xd08dc, 0xd1d18, 0xd1d6c, 0xd1da4, 0xd1f9b, 0xd1fbc, 0xd20f0, 0xd2110, 0xd4249, 0xd4298, 0xd448d, 0xd44ac, 0xd4aa9, 0xd4af8, 0xd4ced, 0xd4d0c, 0xd7315, 0xd7360, 0xd7619, 0xd7638, 0xd7bb9, 0xd7c08, 0xd7dfd, 0xd7e1c}) g.patches[a] = rep("0x27e0000u", "(0x27e0000u+(wx<<17))");
        for (uint32_t a : {0xd1d5c, 0xd1d94}) g.patches[a] = rep("0x27eu", "(0x27eu+2*wx)");
        for (uint32_t a : {0xe0f9a}) g.patches[a] = rep("0x27fu", "(0x27fu+2*wx)");
        for (uint32_t a : {0xcd3d1, 0xcd51e}) g.patches[a] = rep("0x9fcu", "(0x9fcu+8*wx)");
        for (uint32_t a : {0x7bb9d, 0x7bbc2, 0x7bd84, 0x7bda9}) g.patches[a] = wrap("corner_x");
        for (uint32_t a : {0x7bba2, 0x7bbc7, 0x7bd89, 0x7bdae}) g.patches[a] = wrap("corner_z");
        for (uint32_t a : {0x7bbbc, 0x7bbbf, 0x7bbe2, 0x7bbe5, 0x7bda3, 0x7bda6, 0x7bdc9, 0x7bdcc}) g.patches[a] = rep("(0xeu)", "(0xcu)");
        for (uint32_t a : {0x519b5}) g.patches[a] = pre("idle(0x519eau+0x400000u,2);");
        for (uint32_t a : {0x50c6d}) g.patches[a] = pre("tw_tick(r32(0x519eau+0x400000u));");
        for (uint32_t a : {0xe4bec}) g.patches[a] = pre("{u32 m_=r32(c.r[5]+0x44u)-0x10u;if(c.r[0]>m_)c.r[0]=m_;}");
        for (uint32_t a : {0x7a87e}) g.patches[a] = pre("exact();");
        for (uint32_t a : {0x3a276}) g.patches[a] = pre("pad_out();");
        g.entries = {};
        g.ds_dyn = {{0xbc000, 0xf1000}};
        g.hot = {};
        return true;
    }
    if (id == "rally") {
        for (uint32_t i = 0; i < 130; i++) g.hooks[0xee92c + i*5] = "glide_call(" + std::to_string(i) + ");return;";
        g.hooks[0x53300] = "set_view();";
        g.hooks[0x4b6c4] = "hud_begin();";
        g.hooks[0x349b8] = "if(view_call(0))RET(4);";
        g.hooks[0x4e224] = "if(view_call(1))RET(4);";
        g.hooks[0x4f780] = "wait_ticks=3;";
        g.hooks[0x4f6de] = "wait_ticks=2;";
        g.hooks[0x3a2e0] = "pad_in();";
        for (uint32_t a : {0x504e2}) g.patches[a] = rep("0x1u", "(u32)wait_ticks");
        for (uint32_t a : {0x79d91, 0x79e70, 0x7b4d6, 0x7b84f, 0x7b89a, 0xca2b1, 0xca37c, 0xcddd1, 0xcde9c, 0xce631, 0xce6fc, 0xcfc10, 0xcfc9b, 0xd2201, 0xd22cc, 0xd2a61, 0xd2b2c, 0xd326c, 0xd32f7, 0xd5bab, 0xd5c56, 0xcef3e, 0xcf077, 0xcf2d2, 0xcf40e, 0xcfdfc, 0xcfe92, 0xd3436, 0xd34ce, 0xd4f90, 0xd509d, 0xd52b0, 0xd53c0}) g.patches[a] = rep("0x13fu", "(0x13fu+wx)");
        for (uint32_t a : {0x7ab18, 0x7ac1c}) g.patches[a] = rep("0x13f0000u", "(0x13f0000u+(wx<<16))");
        for (uint32_t a : {0xca5d9, 0xca628, 0xca81f, 0xca83e, 0xce0f9, 0xce148, 0xce33d, 0xce35c, 0xce959, 0xce9a8, 0xceb9d, 0xcebbc, 0xcfff8, 0xd004c, 0xd0084, 0xd027b, 0xd029c, 0xd03d0, 0xd03f0, 0xd2529, 0xd2578, 0xd276d, 0xd278c, 0xd2d89, 0xd2dd8, 0xd2fcd, 0xd2fec, 0xd3634, 0xd3688, 0xd36c0, 0xd386b, 0xd388c, 0xd394e, 0xd3970, 0xd55f5, 0xd5640, 0xd58f9, 0xd5918, 0xd5e99, 0xd5ee8, 0xd60dd, 0xd60fc}) g.patches[a] = rep("0x27e0000u", "(0x27e0000u+(wx<<17))");
        for (uint32_t a : {0xd003c, 0xd0074, 0xd3678, 0xd36b0}) g.patches[a] = rep("0x27eu", "(0x27eu+2*wx)");
        for (uint32_t a : {0xdf25a}) g.patches[a] = rep("0x27fu", "(0x27fu+2*wx)");
        for (uint32_t a : {0xcb971, 0xcbabe}) g.patches[a] = rep("0x9fcu", "(0x9fcu+8*wx)");
        for (uint32_t a : {0x7a16d, 0x7a192, 0x7a354, 0x7a379}) g.patches[a] = wrap("corner_x");
        for (uint32_t a : {0x7a172, 0x7a197, 0x7a359, 0x7a37e}) g.patches[a] = wrap("corner_z");
        for (uint32_t a : {0x7a18c, 0x7a18f, 0x7a1b2, 0x7a1b5, 0x7a373, 0x7a376, 0x7a399, 0x7a39c}) g.patches[a] = rep("(0xeu)", "(0xcu)");
        for (uint32_t a : {0x504dd}) g.patches[a] = pre("idle(0x50512u+0x400000u,(u32)wait_ticks);");
        for (uint32_t a : {0x4f793}) g.patches[a] = pre("tw_tick(r32(0x50512u+0x400000u));");
        for (uint32_t a : {0xe2ed0}) g.patches[a] = pre("{u32 m_=r32(c.r[5]+0x44u)-0x10u;if(c.r[0]>m_)c.r[0]=m_;}");
        for (uint32_t a : {0x78e4e}) g.patches[a] = pre("exact();");
        for (uint32_t a : {0x3a4b6}) g.patches[a] = pre("pad_out();");
        g.entries = {};
        g.ds_dyn = {{0xba000, 0xef000}};
        g.hot = {};
        return true;
    }
    return false;
}
