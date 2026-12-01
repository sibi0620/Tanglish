#pragma once

#include "tl/ast.h"
#include "tl/lexer.h"
#include "tl/types.h"

#include <memory>
#include <vector>

// Precedence levels for Pratt expression parsing.
enum class Prec : uint8_t {
    Lowest = 0,
    Assign,      // = += -= *= /=
    Ternary,     // ?: (M1)
    LogicalOr,   // dor
    LogicalAnd,  // dand
    BitOr,       // pipe
    BitXor,      // caret
    BitAnd,      // amp
    Equality,    // eqeq neq
    Comparison,  // lt lte gt gte
    Shift,       // << >> (M1)
    Term,        // plus minus
    Factor,      // star slash percent
    Prefix,      // unary ! - & *
    Call,        // postfix: (args) .field [index]
    Atom,
    Highest,
};

class Parser {
public:
    Parser(Diagnostics& diags, Lexer& lex, TypeArena& arena);

    // Parse a full program (sequence of top-level items).
    Program parse_program();

private:
    Diagnostics& diags_;
    Lexer& lex_;
    TypeArena& arena_;
    Token cur_;

    void advance() { cur_ = lex_.next(); }
    bool check(TokenKind k) const { return cur_.kind == k; }
    bool check_kw(Keyword k) const { return cur_.kind == TokenKind::kw && cur_.kw == k; }
    bool match(TokenKind k);
    bool match_kw(Keyword k);
    Token expect(TokenKind k);
    Token expect_kw(Keyword k);
    void error_at(Token tok, std::string msg);
    void error(std::string msg);

    // ---------- items ----------
    ItemPtr parse_item();
    ItemPtr parse_func_decl(bool is_extern);
    ItemPtr parse_struct_decl();
    ItemPtr parse_enum_decl();
    ItemPtr parse_extern_block();

    // ---------- statements ----------
    StmtPtr parse_stmt();
    StmtPtr parse_let_stmt(bool is_mut);
    StmtPtr parse_let_stmt_after_edu(bool is_mut);
    StmtPtr parse_return_stmt();
    StmtPtr parse_defer_stmt();

    // ---------- expressions ----------
    ExprPtr parse_expr(Prec p = Prec::Lowest);
    ExprPtr parse_expr_stmt();
    ExprPtr parse_block_expr();
    ExprPtr parse_if_expr();
    ExprPtr parse_loop_expr();
    ExprPtr parse_match_expr();

    ExprPtr parse_atom();
    ExprPtr parse_primary();
    ExprPtr parse_prefix();
    ExprPtr parse_call_args(ExprPtr callee);
    ExprPtr parse_postfix(ExprPtr e);

    // ---------- types ----------
    Type* parse_type();
    Type* parse_type_suffix(Type* base); // * [] [N]

    // ---------- helpers ----------
    bool is_type_keyword(TokenKind k);
    bool is_pun(TokenKind k);

    static Prec prec_of(TokenKind k);
    static std::string token_name(TokenKind k);
};
