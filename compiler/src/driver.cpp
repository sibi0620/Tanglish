#include "tl/driver.h"
#include "tl/codegen_llvm.h"
#include "tl/lexer.h"
#include "tl/parser.h"
#include "tl/sema.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>

namespace {

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign((std::istreambuf_iterator<char>(in)),
               std::istreambuf_iterator<char>());
    return true;
}

bool write_file(const std::string& path, const std::string& contents) {
    std::ofstream o(path, std::ios::binary);
    if (!o) return false;
    o << contents;
    return static_cast<bool>(o);
}

// Quote a shell argument when it contains whitespace or quotes.
std::string quote_arg(const std::string& s) {
    if (!s.empty() && s.find_first_of(" \t\"") == std::string::npos) return s;
    std::string r = "\"";
    for (char c : s) {
        if (c == '"') r += "\\\"";
        else r += c;
    }
    r += "\"";
    return r;
}

bool run_command(const std::string& cmd, bool verbose) {
    if (verbose) std::cout << "[tanglishc] " << cmd << "\n";
    int rc = std::system(cmd.c_str());
    return rc == 0;
}

std::string clang_exe() { return "clang"; }
std::string llvm_ar_exe() { return "llvm-ar"; }

// Self-contained runtime, compiled on demand for executable output. Kept in
// sync with the declarations CodegenLLVM emits.
const char* kRuntimeSource = R"TLRT(
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char* ptr; long long len; } tl_soll;

void tl_print_soll(const char* p, long long n) {
    if (n > 0 && p) fwrite(p, 1, (size_t)n, stdout);
}
void tl_print_csoll(const char* p) { if (p) fputs(p, stdout); }
void tl_print_i64(long long v) { printf("%lld", v); }
void tl_print_f64(double v) { printf("%g", v); }
void tl_print_bool(int v) { fputs(v ? "aam" : "illai", stdout); }
void tl_print_newline(void) { fputc('\n', stdout); }

// Returns a pointer to a heap tl_soll. Returning the 16-byte struct by value
// would use a hidden sret pointer on MS x64 but registers on SysV, so a
// pointer keeps the ABI identical across targets.
tl_soll* tl_soll_concat(const char* a, long long an, const char* b, long long bn) {
    static tl_soll empty = { NULL, 0 };
    long long alen = an > 0 ? an : 0;
    long long blen = bn > 0 ? bn : 0;
    long long n = alen + blen;
    tl_soll* r = (tl_soll*)malloc(sizeof(tl_soll) + (size_t)n + 1);
    if (!r) return &empty;
    char* p = (char*)(r + 1);
    if (alen > 0 && a) memcpy(p, a, (size_t)alen);
    if (blen > 0 && b) memcpy(p + alen, b, (size_t)blen);
    p[n] = '\0';
    r->ptr = p;
    r->len = n;
    return r;
}

int tl_soll_eq(const char* a, long long an, const char* b, long long bn) {
    if (an != bn) return 0;
    if (an <= 0) return 1;
    if (!a || !b) return 0;
    return memcmp(a, b, (size_t)an) == 0 ? 1 : 0;
}
)TLRT";

}  // namespace

int compile(const CompileRequest& req, Diagnostics& diags, TypeArena& arena) {
    // ---- read source ----
    std::string source;
    if (!read_file(req.input, source)) {
        diags.error({0, 1, 1, 0, req.input}, "cannot read input file: " + req.input);
        return 1;
    }

    SourceBuffer src(std::move(source), req.input);
    Lexer lex(diags, src);

    // ---- parse ----
    Parser parser(diags, lex, arena);
    Program prog = parser.parse_program();
    if (diags.had_error()) return 1;

    // ---- semantic analysis ----
    Sema sema(diags, arena);
    sema.analyze(prog);
    if (diags.had_error()) return 1;

    // ---- codegen ----
    CodegenLLVM cg(diags, arena);
    std::string ir = cg.emit(prog);
    if (diags.had_error()) return 1;

    // ---- LLVM IR only ----
    if (req.emit == EmitKind::Ll) {
        std::string out = req.output.empty() ? req.input + ".ll" : req.output;
        if (!write_file(out, ir)) {
            diags.error({0, 1, 1, 0, out}, "cannot write " + out);
            return 1;
        }
        return 0;
    }

    // ---- backend: give clang an .ll input that is distinct from the final
    // output path. Previously the IR was written to `-o <out>` and clang then
    // tried to read `<out>` as an object, producing "unknown file type".
    std::string final_out;
    switch (req.emit) {
        case EmitKind::Asm: final_out = req.output.empty() ? req.input + ".s" : req.output; break;
        case EmitKind::Obj: final_out = req.output.empty() ? req.input + ".o" : req.output; break;
        case EmitKind::Lib: final_out = req.output.empty() ? "liba.a" : req.output; break;
        case EmitKind::Exe:
        default:
#ifdef _WIN32
            final_out = req.output.empty() ? "a.exe" : req.output;
#else
            final_out = req.output.empty() ? "a.out" : req.output;
#endif
            break;
    }

    std::string ll_path = final_out + ".ll";
    if (!write_file(ll_path, ir)) {
        diags.error({0, 1, 1, 0, ll_path}, "cannot write " + ll_path);
        return 1;
    }

    std::string target_opt = req.target.empty() ? "" : ("--target=" + req.target);
    std::string sysroot_opt = req.sysroot.empty() ? "" : ("--sysroot=" + quote_arg(req.sysroot));

    auto cleanup = [&]() {
        if (!req.keep_ir) {
            std::error_code ec;
            std::filesystem::remove(ll_path, ec);
        }
    };

    bool ok = false;
    switch (req.emit) {
        case EmitKind::Asm: {
            ok = run_command(clang_exe() + " " + target_opt + " " + sysroot_opt +
                             " -S " + quote_arg(ll_path) + " -o " +
                             quote_arg(final_out), req.verbose);
            break;
        }
        case EmitKind::Obj: {
            ok = run_command(clang_exe() + " " + target_opt + " " + sysroot_opt +
                             " -c " + quote_arg(ll_path) + " -o " +
                             quote_arg(final_out), req.verbose);
            break;
        }
        case EmitKind::Exe: {
            // Compile the embedded runtime and link it with the module.
            std::string rt_c = ll_path + ".rt.c";
            std::string rt_o = ll_path + ".rt.o";
            if (!write_file(rt_c, kRuntimeSource)) {
                diags.error({0, 1, 1, 0, rt_c}, "cannot write runtime source");
                cleanup();
                return 1;
            }
            bool rt_ok = run_command(clang_exe() + " " + target_opt + " " + sysroot_opt +
                                     " -c " + quote_arg(rt_c) + " -o " +
                                     quote_arg(rt_o), req.verbose);
            std::string link = clang_exe() + " " + target_opt + " " + sysroot_opt + " " +
                               quote_arg(ll_path) + " ";
            if (rt_ok) link += quote_arg(rt_o) + " ";
            for (auto& li : req.link_inputs) link += quote_arg(li) + " ";
            for (auto& lb : req.link_libs) link += "-l" + lb + " ";
            link += "-o " + quote_arg(final_out);
            ok = rt_ok && run_command(link, req.verbose);
            std::error_code ec;
            std::filesystem::remove(rt_c, ec);
            std::filesystem::remove(rt_o, ec);
            break;
        }
        case EmitKind::Lib: {
            std::string obj = ll_path + ".o";
            ok = run_command(clang_exe() + " " + target_opt + " " + sysroot_opt +
                             " -c " + quote_arg(ll_path) + " -o " +
                             quote_arg(obj), req.verbose);
            if (ok) {
                ok = run_command(llvm_ar_exe() + " rcs " + quote_arg(final_out) +
                                 " " + quote_arg(obj), req.verbose);
            }
            std::error_code ec;
            std::filesystem::remove(obj, ec);
            break;
        }
        default:
            ok = false;
            break;
    }

    cleanup();

    if (!ok) {
        diags.error({0, 1, 1, 0, req.input}, "backend command failed");
        return 1;
    }
    return 0;
}
