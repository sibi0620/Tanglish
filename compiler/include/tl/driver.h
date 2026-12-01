#pragma once

#include "tl/diag.h"
#include "tl/types.h"

#include <string>
#include <vector>
#include <optional>

enum class EmitKind {
    Ll,    // emit LLVM IR text
    Asm,   // emit assembly (.s)
    Obj,   // emit object file (.o)
    Exe,   // link executable
    Lib,   // link static library (.a)
};

struct CompileRequest {
    std::string input;
    std::string output;
    EmitKind emit = EmitKind::Exe;
    std::string target;       // e.g. x86_64-windows-gnu, x86_64-unknown-linux-gnu
    std::string sysroot;
    std::vector<std::string> link_inputs; // extra objects / libs
    std::vector<std::string> link_libs;   // -lXXX
    bool verbose = false;
    bool keep_ir = false;
};

// Runs the full pipeline: lex, parse, sema, codegen, then invokes clang/lld
// to produce the requested output. Returns 0 on success.
int compile(const CompileRequest& req, Diagnostics& diags, TypeArena& arena);
