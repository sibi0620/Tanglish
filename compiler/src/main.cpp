#include "tl/driver.h"
#include "tl/diag.h"
#include "tl/types.h"

#include <iostream>
#include <string>
#include <vector>

static void print_help() {
    std::cout << R"(tanglishc - Tanglish compiler (M0)
Usage: tanglishc <input.tl> [options]

Options:
  -o <file>        Write output to <file>
  --emit=ll        Emit LLVM IR text (.ll)
  --emit=asm       Emit assembly (.s)
  --emit=obj       Emit object file (.o)
  --emit=exe       Link executable (default)
  --emit=lib       Link static library (.a)
  --target=TRIPLE  LLVM target triple (default: host)
  --sysroot=DIR    Sysroot for cross-target linking
  --link=FILE      Additional object/library to link
  -l LIB           Additional library to link
  -v               Verbose: show backend commands
  --keep-ir        Keep the intermediate .ll file
  --help           Show this help
)";
}

int main(int argc, char** argv) {
    CompileRequest req;
    std::vector<std::string> args(argv + 1, argv + argc);

    for (size_t i = 0; i < args.size(); ++i) {
        std::string a = args[i];
        if (a == "--help" || a == "-h") {
            print_help();
            return 0;
        } else if (a == "-o" && i + 1 < args.size()) {
            req.output = args[++i];
        } else if (a.rfind("--emit=", 0) == 0) {
            std::string e = a.substr(7);
            if (e == "ll") req.emit = EmitKind::Ll;
            else if (e == "asm") req.emit = EmitKind::Asm;
            else if (e == "obj") req.emit = EmitKind::Obj;
            else if (e == "exe") req.emit = EmitKind::Exe;
            else if (e == "lib") req.emit = EmitKind::Lib;
            else { std::cerr << "tanglishc: unknown --emit=" << e << "\n"; return 2; }
        } else if (a.rfind("--target=", 0) == 0) {
            req.target = a.substr(9);
        } else if (a.rfind("--sysroot=", 0) == 0) {
            req.sysroot = a.substr(10);
        } else if (a.rfind("--link=", 0) == 0) {
            req.link_inputs.push_back(a.substr(7));
        } else if (a == "-l" && i + 1 < args.size()) {
            req.link_libs.push_back(args[++i]);
        } else if (a == "-v") {
            req.verbose = true;
        } else if (a == "--keep-ir") {
            req.keep_ir = true;
        } else if (a.rfind("-", 0) == 0) {
            std::cerr << "tanglishc: unknown option " << a << "\n";
            return 2;
        } else {
            req.input = a;
        }
    }

    if (req.input.empty()) {
        std::cerr << "tanglishc: no input file (try --help)\n";
        return 2;
    }

    Diagnostics diags(req.input);
    TypeArena arena;
    int rc = compile(req, diags, arena);
    diags.report(std::cerr);
    if (diags.had_error() && rc == 0) rc = 1;
    return rc;
}
