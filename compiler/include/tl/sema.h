#pragma once

#include "tl/ast.h"
#include "tl/diag.h"
#include "tl/lexer.h"
#include "tl/types.h"

#include <unordered_map>
#include <vector>
#include <string>
#include <string_view>

// Symbol table entry.
struct Symbol {
    std::string name;
    Type* type = nullptr;
    bool is_mut = false;
    bool is_param = false;
};

// Scope: a named scope chain.
class Scope {
public:
    Scope* parent = nullptr;
    std::unordered_map<std::string, Symbol> symbols;

    void define(std::string name, Type* ty, bool is_mut = false);
    Symbol* resolve(std::string_view name);
};

// Semantic analysis: name resolution + type checking. Produces annotated AST
// (Expr::type filled) and collects type errors.
class Sema {
public:
    Sema(Diagnostics& diags, TypeArena& arena);

    void analyze(Program& prog);

private:
    Diagnostics& diags_;
    TypeArena& arena_;
    Scope* scope_ = nullptr;
    Type* current_fn_ret_ = nullptr;
    bool in_loop_ = false;

    // expressions
    void visit_expr(Expr* e);
    Type* check_expr(Expr* e); // returns inferred type

    // statements
    void visit_stmt(Stmt* s);

    // items
    void visit_item(Item* it);
    void check_func(FuncDecl* fd);
    void check_struct(StructDecl* sd);
    void check_enum(EnumDecl* ed);

    // helpers
    Type* unify(Type* a, Type* b, Span sp);
    void error(Span sp, std::string msg);
    void error(Token tok, std::string msg); // needs Token; forward via lexer include
};
