#pragma once

#include "tl/ast.h"
#include "tl/diag.h"
#include "tl/types.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <memory>

// A value in the emitted LLVM IR: either a virtual register, a constant, or a
// global. `operand` is the LLVM operand text.
struct CGValue {
    std::string operand;
    Type* type = nullptr;
    bool is_const = false;
};

// Emits LLVM IR text (module level) from a type-checked AST. Output is a
// `.ll` string that `clang` can assemble into an object/executable.
class CodegenLLVM {
public:
    CodegenLLVM(Diagnostics& diags, TypeArena& arena);

    // Emit the whole program to `out`. Returns the LLIR module text.
    std::string emit(Program& prog);

    const std::string& out() const noexcept { return out_; }

private:
    Diagnostics& diags_;
    TypeArena& arena_;
    std::string out_;
    std::string globals_;   // module-level global constants (string literals)
    uint32_t temp_ = 0;
    uint32_t str_count_ = 0;
    uint32_t block_count_ = 0;

    // Current function being emitted.
    Type* cur_ret_ = nullptr;
    bool cur_variadic_ = false;
    std::string cur_block_;
    std::string cur_fn_name_;

    // Locals: variable name -> alloca register. Valid while inside one
    // function; reset on each function.
    std::unordered_map<std::string, std::string> locals_;
    std::unordered_set<std::string> params_;
    // Break / continue targets for loops (label names).
    std::vector<std::string> break_targets_;
    std::vector<std::string> continue_targets_;

    // Alloca instructions are collected and spliced into the function entry
    // block. Emitting `alloca` inline inside a loop would grow the stack on
    // every iteration, so all locals are hoisted to entry.
    std::string entry_allocas_;
    size_t entry_insert_pos_ = 0;
    bool in_function_ = false;

    std::string temp() { return "%t" + std::to_string(temp_++); }
    std::string str_label() { return "@str." + std::to_string(str_count_++); }
    std::string block_label() { return "bb" + std::to_string(block_count_++); }

    // ---- module / types ----
    void emit_type_decl(Type* t);
    std::string llvm_type(Type* t);
    std::string llvm_type_storage(Type* t); // for alloca / pointee
    bool type_is_soll(Type* t);
    bool type_is_csoll(Type* t);

    // ---- program / items ----
    void emit_program(Program& prog);
    void emit_func(FuncDecl* fd);
    void emit_extern_decl(FuncDecl* fd);
    void emit_struct(StructDecl* sd);
    void emit_enum(EnumDecl* ed);

    // ---- expressions / statements ----
    CGValue emit_expr(Expr* e);
    void emit_stmt(Stmt* s);
    // Address (pointer operand) of an lvalue expression, materializing a
    // temporary alloca for rvalues.
    std::string address_of(Expr* e);

    CGValue emit_if(IfExpr* ie);
    CGValue emit_loop(LoopExpr* le);
    CGValue emit_match(MatchExpr* me);
    CGValue emit_literal(LiteralExpr* le);
    CGValue emit_varref(VarRefExpr* vr);
    CGValue emit_call(CallExpr* ce);
    CGValue emit_binary(BinaryExpr* be);
    // Shared arithmetic/comparison lowering, also used by compound assignment.
    CGValue emit_binop(TokenKind op, CGValue l, CGValue r, Span sp);
    CGValue emit_unary(UnaryExpr* ue);
    CGValue emit_field_access(FieldAccessExpr* fe);
    CGValue emit_index(IndexExpr* ie);
    CGValue emit_cast(CastExpr* ce);
    CGValue emit_tuple(TupleExpr* te);
    CGValue emit_array(ArrayExpr* ae);

    // Emit a block's statements; `out` receives the tail value if present.
    // Returns true if the block ended with a terminator (ret/br/break/continue).
    bool emit_block(BlockExpr* bl, CGValue* out = nullptr);

    // ---- block control flow ----
    void start_block(std::string label);
    void emit_inst(std::string inst);
    void emit_alloca(const std::string& inst);
    void emit_terminator(std::string term);
    void br(std::string label);
    void cond_br(CGValue cond, std::string on_true, std::string on_false);
    void ret(CGValue val);
    void ret_void();

    // ---- helpers ----
    std::string escaped_string(const std::string& s);
    void error(Span sp, std::string msg);

    // True if the most recent emit_terminator closed the current block.
    bool block_terminated() const noexcept { return block_terminated_; }
    void set_block_terminated(bool v) { block_terminated_ = v; }

private:
    bool block_terminated_ = false;
};
