// C -> a library, in this process: clang and lld, nothing of theirs is started or looked for on the computer
#include "compile.h"
#include "headers.h"
#include "translate.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/CodeGen/CodeGenAction.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/CompilerInvocation.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/Driver.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFImportFile.h"
LLD_HAS_DRIVER(coff)
#elif defined(__APPLE__)
LLD_HAS_DRIVER(macho)
#else
LLD_HAS_DRIVER(elf)
#endif
#ifdef __APPLE__
#define CPU(x) LLVMInitializeAArch64##x
#else
#define CPU(x) LLVMInitializeX86##x
#endif
extern "C" { void CPU(TargetInfo)(); void CPU(Target)(); void CPU(TargetMC)(); void CPU(AsmPrinter)(); void CPU(AsmParser)(); }

// what cpu.h wants from the C library, so that no system headers are needed
static const char *const LIBC[][2] = {
    {"stdint.h", "#pragma once\ntypedef __UINT8_TYPE__ uint8_t;typedef __UINT16_TYPE__ uint16_t;typedef __UINT32_TYPE__ uint32_t;typedef __UINT64_TYPE__ uint64_t;typedef __INT8_TYPE__ int8_t;typedef __INT16_TYPE__ int16_t;typedef __INT32_TYPE__ int32_t;typedef __INT64_TYPE__ int64_t;\n"
                 "#define INT32_MAX 2147483647\n#define INT32_MIN (-INT32_MAX-1)\n#define INT64_MAX 9223372036854775807LL\n#define INT64_MIN (-INT64_MAX-1)\n"},
    {"string.h", "#pragma once\nvoid*memcpy(void*,const void*,__SIZE_TYPE__);void*memset(void*,int,__SIZE_TYPE__);void*memmove(void*,const void*,__SIZE_TYPE__);int memcmp(const void*,const void*,__SIZE_TYPE__);\n"},
    {"math.h", "#pragma once\ndouble fabs(double);double exp2(double);double log2(double);double tan(double);double atan2(double,double);double remainder(double,double);double sqrt(double);double sin(double);double cos(double);double ldexp(double,int);double rint(double);double floor(double);double ceil(double);double trunc(double);double fmod(double,double);\n"
               "#define isnan(x) __builtin_isnan(x)\n#define isinf(x) __builtin_isinf(x)\n#define signbit(x) __builtin_signbit(x)\n"}};
// What a game's program hands to the library (needs/GAME.def); with ` DATA`: a variable
struct Need { std::string name; bool data; };
static std::vector<Need> needs(const std::string &game) {
    std::vector<Need> v; const auto &t = need_lists.at(game); for (size_t q = 0, e; q < t.size(); q = e+1) { e = std::min(t.find('\n', q), t.size()); std::string l = t.substr(q, e-q); if (l.empty() || l[0] == ';' || l == "EXPORTS") continue; size_t s = l.find(' '); v.push_back({l.substr(0, s), s != l.npos}); } return v; }
#ifdef __APPLE__
// the functions a library may take from macOS itself
static const char TBD[] = "--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-macos ]\ninstall-name: '/usr/lib/libSystem.B.dylib'\nexports:\n  - targets: [ arm64-macos ]\n"
    "    symbols: [ dyld_stub_binder, _memcpy, _memset, _memmove, _memcmp, _bzero, ___bzero, _exp2, _log2, _tan, _atan2, _remainder, _sin, _cos, ___sincos_stret, _ldexp, _fmod ]\n...\n";
#endif

static std::string object(const std::map<std::string, std::string> &files, const std::string &libc_h, const std::string &name, const std::string &to) {
    using namespace clang;
    auto fs = llvm::makeIntrusiveRefCnt<llvm::vfs::InMemoryFileSystem>();
    auto put = [&](const std::string &n, llvm::StringRef text) { fs->addFile("/c/"+n, 0, llvm::MemoryBuffer::getMemBuffer(text, n)); };
    for (auto &f : files) if (f.first == name || f.first == "funcs.h") put(f.first, f.second);
    for (auto &f : headers) put(f.first, f.second);
    for (auto &f : LIBC) if (strcmp(f[0], "stdint.h")) put(f[0], f[1]);
    put("stdint.h", libc_h);
    std::string in = "/c/"+name, text; llvm::raw_string_ostream err(text);
    const char *args[] = {
#ifdef __APPLE__
        "-triple", "arm64-apple-macosx14.0.0", "-target-cpu", "apple-m1", "-target-abi", "darwinpcs", "-mframe-pointer=non-leaf", "-fmax-type-align=16", "-fgnuc-version=4.2.1",
#elif defined(_WIN32)
        "-triple", "x86_64-w64-windows-gnu", "-target-cpu", "x86-64", "-tune-cpu", "generic", "-mframe-pointer=none", "-funwind-tables=2", "-fgnuc-version=4.2.1",
#else
        "-triple", "x86_64-unknown-linux-gnu", "-target-cpu", "x86-64", "-tune-cpu", "generic", "-mframe-pointer=none", "-fgnuc-version=4.2.1",
#endif
        "-emit-obj", "-clear-ast-before-backend", "-disable-llvm-verifier", "-discard-value-names", "-mrelocation-model", "pic", "-pic-level", "2",
        "-fno-delete-null-pointer-checks", "-relaxed-aliasing", "-ffp-contract=on", "-fno-rounding-math", "-nostdsysteminc", "-nobuiltininc",
        "-internal-isystem", "/c", "-O2", "-w", "-std=gnu11", "-fwrapv", "-vectorize-loops", "-vectorize-slp", "-o", to.c_str(), "-x", "c", in.c_str()};
    CompilerInstance ci; auto *print = new TextDiagnosticPrinter(err, new DiagnosticOptions); ci.createDiagnostics(print, true);
    if (!CompilerInvocation::CreateFromArgs(ci.getInvocation(), args, ci.getDiagnostics())) return "compiler set-up: "+err.str();
    ci.createFileManager(fs); EmitObjAction act;
    return ci.ExecuteAction(act) && !ci.getDiagnostics().hasErrorOccurred() ? "" : name+": "+err.str().substr(0, 600); }

void compile(const std::string &game, const std::map<std::string, std::string> &files, const std::string &dir, const std::string &out, const std::function<void(double)> &step) {
    CPU(TargetInfo)(); CPU(Target)(); CPU(TargetMC)(); CPU(AsmPrinter)(); CPU(AsmParser)();
    const std::vector<Need> need = needs(game); std::string first = LIBC[0][1];
#ifdef __linux__
    // On Linux a program's names take the place of equal ones in every library (SDL's, the graphics driver's): the programs hand them out as scr_NAME.
    static const std::string own = " memcpy memset memmove memcmp exp2 log2 tan atan2 remainder sin cos sincos ldexp fmod floor ceil trunc rint nearbyint round ";
    for (auto &n : need) if (own.find(" "+n.name+" ") == own.npos) first += "#pragma redefine_extname "+n.name+" scr_"+n.name+"\n";
#endif
    std::vector<std::string> c, o; for (auto &f : files) if (f.first.size() > 2 && !f.first.compare(f.first.size()-2, 2, ".c")) { c.push_back(f.first); o.push_back(dir+"/"+f.first+".o"); }
    std::atomic<size_t> next{0}, done{0}; std::mutex m; std::string bad;
    auto work = [&] { for (size_t k; (k = next++) < c.size();) { std::string e; { std::lock_guard<std::mutex> l(m); if (!bad.empty()) return; } e = object(files, first, c[k], o[k]); std::lock_guard<std::mutex> l(m); if (!e.empty()) bad = e; step(double(++done)/double(c.size()+1)); } };
    // one core stays free for the rest of the computer
    unsigned cores = std::thread::hardware_concurrency(), nt = std::min(8u, cores > 2 ? cores-1 : 1); std::vector<std::thread> t; for (unsigned k = 0; k < nt; k++) t.emplace_back(work); for (auto &x : t) x.join();
    if (!bad.empty()) throw Bad(bad);
    std::string text; llvm::raw_string_ostream err(text); bool ok;
#ifdef __APPLE__
    std::string tbd = dir+"/libSystem.tbd"; { std::ofstream f(tbd); f << TBD; }
    std::vector<const char*> a = {"ld64.lld", "-dylib", "-arch", "arm64", "-platform_version", "macos", "14.0", "14.0", "-undefined", "dynamic_lookup", "-exported_symbol", "_mod", "-install_name", "game", "-o", out.c_str(), tbd.c_str()};
    for (auto &x : o) a.push_back(x.c_str());
    ok = lld::macho::link(a, llvm::nulls(), err, false, false);
#elif defined(_WIN32)
    // the library takes everything from the program that loads it, by the program's name
    std::string lib = dir+"/program.a"; std::vector<llvm::object::COFFShortExport> x; for (auto &n : need) { llvm::object::COFFShortExport e; e.Name = n.name; e.Data = n.data; x.push_back(e); }
    if (llvm::Error e = llvm::object::writeImportLibrary(game+".exe", lib, x, llvm::COFF::IMAGE_FILE_MACHINE_AMD64, true)) throw Bad("link: "+llvm::toString(std::move(e)));
    std::string to = "-out:"+out; std::vector<const char*> a = {"lld-link", "-lldmingw", "-dll", "-noentry", "-nodefaultlib", "-machine:x64", "-auto-import", "-runtime-pseudo-reloc:no", "-export:mod,DATA", "-implib:", "-dynamicbase", "-nxcompat", "-Brepro", to.c_str(), lib.c_str()};
    std::string imp = "-implib:"+dir+"/unused.a"; a[9] = imp.c_str(); for (auto &f : o) a.push_back(f.c_str());
    ok = lld::coff::link(a, llvm::nulls(), err, false, false);
#else
    std::string ver = dir+"/names"; { std::ofstream f(ver); f << "{ global: mod; local: *; };\n"; } std::string vs = "--version-script="+ver;
    std::vector<const char*> a = {"ld.lld", "-shared", "-m", "elf_x86_64", "-Bsymbolic", "-z", "relro", "-z", "noexecstack", "--build-id=none", "--hash-style=gnu", vs.c_str(), "-o", out.c_str()};
    for (auto &x : o) a.push_back(x.c_str());
    ok = lld::elf::link(a, llvm::nulls(), err, false, false);
#endif
    lld::CommonLinkerContext::destroy();       // lets go of the files
    if (!ok) throw Bad("link: "+err.str().substr(0, 600));
    step(1); }
