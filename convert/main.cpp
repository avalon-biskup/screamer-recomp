// convert GAME SOURCE OUT_DIR: makes GAME.code and GAME.bin from the player's own copy; both stay on this computer.
// SOURCE: see import.h. What has to be unpacked goes to OUT_DIR/GAME. Prints "progress 0.4 Text" lines, then "folder PATH": where the game's
// files are. When everything is there already and up to date it only says so.
#include "compile.h"
#include "import.h"
#include "translate.h"
#include "stamp.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>
namespace fs = std::filesystem; using std::string;
static string slurp(const fs::path &p) { std::ifstream f(p, std::ios::binary); if (!f) throw Bad("can't read "+p.string()); return string(std::istreambuf_iterator<char>(f), {}); }
static void spit(const fs::path &p, const string &s) { std::ofstream f(p, std::ios::binary); f << s; f.close(); if (!f) throw Bad("can't write "+p.string()); }
static void say(double p, const char *t) { printf("progress %.2f %s\n", p, t); fflush(stdout); }
static string sum(const string &s) { uint64_t h = 14695981039346656037ull; for (unsigned char c : s) h = (h ^ c)*1099511628211ull; char t[20]; snprintf(t, sizeof t, "%016llx", (unsigned long long)h); return t; }
int main(int n, char **a) {
    if (n != 4) { fprintf(stderr, "usage: convert screamer1|screamer2|rally SOURCE OUT_DIR\n"); return 2; }
    string id = a[1]; fs::path out = a[3], work;
    try {
        Game g; if (!game_info(id, g)) throw Bad("no such game: "+id);
        say(0.01, "Checking your copy"); fs::create_directories(out); Found found = import(id, a[2], (out/id).string(), [](double p) { say(0.01+0.29*p, "Unpacking your copy"); }); const string &exe = found.program; string stamp = string(STAMP)+" "+sum(exe)+"\n"; fs::path mark = out/(id+".made");
        if (fs::exists(mark) && slurp(mark) == stamp && fs::exists(out/(id+".code")) && fs::exists(out/(id+".bin"))) { say(1, "Already built"); printf("folder %s\n", found.folder.c_str()); return 0; }
        // left over from a run that was stopped
        for (auto &e : fs::directory_iterator(out)) if (e.path().filename().string().rfind("work-"+id+"-", 0) == 0) fs::remove_all(e.path());
        work = out/("work-"+id+"-"+std::to_string(getpid())); fs::create_directory(work); fs::remove(mark);
        say(0.3, "Reading the game's program"); auto files = translate(exe, g);
        say(0.32, "Converting it for this computer"); compile(id, files, work.string(), (work/"code").string(), [](double p) { say(0.32+0.67*p, "Converting it for this computer"); });
        spit(work/"bin", files["image.bin"]); fs::rename(work/"code", out/(id+".code")); fs::rename(work/"bin", out/(id+".bin")); spit(work/"made", stamp); fs::rename(work/"made", mark); { std::error_code x; fs::remove_all(work, x); }
        say(1, "Done"); printf("folder %s\n", found.folder.c_str()); return 0;
    } catch (std::exception &e) { std::error_code x; if (!work.empty()) fs::remove_all(work, x); fprintf(stderr, "error: %s\n", e.what()); return 1; } }
