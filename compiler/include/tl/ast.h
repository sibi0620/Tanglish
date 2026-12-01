#pragma once

#include "tl/diag.h"
#include "tl/lexer.h"
#include "tl/types.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <memory>
#include <variant>
#include <optional>

class Type;

struct Expr;
struct Stmt;
struct Item;
struct Param;
struct Field;
struct Variant;
struct Arm; // match arm

using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;
using ItemPtr = std::unique_ptr<Item>;
using ParamPtr = std::unique_ptr<Param>;
using FieldPtr = std::unique_ptr<Field>;
using VariantPtr = std::unique_ptr<Variant>;
using ArmPtr = std::unique_ptr<Arm>;

// ========================================================================
// Core
// ========================================================================

struct Span;

// Base for all nodes carrying a span and inferred type.
struct Node {
    Span span;
    Type* type = nullptr; // filled by semantic analysis
    virtual ~Node() = default;
};

struct Expr : public Node {
    enum class Kind : uint8_t {
        Error,
        Literal,
        VarRef,
        Call,
        Binary,
        Unary,
        FieldAccess,
        Index,
        Cast,
        Block,
        If,
        Loop,
        Match,
        Let,
        Return,
        Break,
        Continue,
        Defer,
        Tuple,
        Array,
        SizeOf,
        AlignOf,
        Fn,        // function literal (closure) - M1
        ExternBlock,
    };
    Kind kind = Kind::Error;
    virtual ~Expr() = default;
};

struct Stmt : public Node {
    enum class Kind : uint8_t {
        Let,
        Expr,
        Return,
        Break,
        Continue,
        Defer,
        Empty,
    };
    Kind kind = Kind::Empty;
    virtual ~Stmt() = default;
};

struct Item : public Node {
    enum class Kind : uint8_t {
        Func,
        Struct,
        Enum,
        Extern,
        Trait,
        Impl,
        TypeAlias,
    };
    Kind kind = Kind::Func;
    std::string name;
    bool is_pub = false;
    virtual ~Item() = default;
};

// ========================================================================
// Expressions
// ========================================================================

struct LiteralExpr : public Expr {
    enum class LitKind : uint8_t {
        Int, Float, Char, String, CString, Bool, Unit,
    };
    LitKind lit_kind;
    int64_t int_value = 0;
    double float_value = 0.0;
    char32_t char_value = 0;
    std::string string_value;   // decoded UTF-8 bytes (soll)
    std::string c_string_value; // decoded bytes (c_soll, NUL-terminated)
    bool bool_value = false;
};

struct VarRefExpr : public Expr {
    std::string name;
};

struct CallExpr : public Expr {
    ExprPtr callee;
    std::vector<ExprPtr> args;
    bool is_method = false;
};

struct BinaryExpr : public Expr {
    ExprPtr lhs, rhs;
    TokenKind op; // from tl/lexer.h
};

struct UnaryExpr : public Expr {
    ExprPtr operand;
    TokenKind op;
};

struct FieldAccessExpr : public Expr {
    ExprPtr base;
    std::string field;
};

struct IndexExpr : public Expr {
    ExprPtr base;
    ExprPtr index;
};

struct CastExpr : public Expr {
    ExprPtr operand;
    Type* target_type = nullptr;
};

struct BlockExpr : public Expr {
    std::vector<StmtPtr> stmts;
    ExprPtr tail; // optional trailing expression (the block's value)
};

struct IfExpr : public Expr {
    ExprPtr cond;
    ExprPtr then_block;
    std::vector<std::pair<ExprPtr, ExprPtr>> else_if_chain; // (cond, block)
    ExprPtr else_block;
};

struct LoopExpr : public Expr {
    // loop { ... }  - infinite; break/continue inside
    ExprPtr body;
};

struct MatchExpr : public Expr {
    ExprPtr subject;
    std::vector<ArmPtr> arms;
};

struct LetExpr : public Expr {
    std::string name;
    bool is_mut = false;
    Type* declared_type = nullptr;
    ExprPtr init;
};

struct ReturnExpr : public Expr {
    ExprPtr value; // null for bare return (unit)
};

struct BreakExpr : public Expr {};
struct ContinueExpr : public Expr {};

struct DeferExpr : public Expr {
    ExprPtr cleanup; // expression to run on scope exit
};

struct TupleExpr : public Expr {
    std::vector<ExprPtr> elems;
};

struct ArrayExpr : public Expr {
    std::vector<ExprPtr> elems;
    Type* elem_type = nullptr;
};

struct SizeOfExpr : public Expr {
    Type* target_type = nullptr; // or ExprPtr operand
};

struct AlignOfExpr : public Expr {
    Type* target_type = nullptr;
};

// ========================================================================
// Statements
// ========================================================================

struct LetStmt : public Stmt {
    std::string name;
    bool is_mut = false;
    Type* declared_type = nullptr;
    ExprPtr init;
};

struct ExprStmt : public Stmt {
    ExprPtr expr;
};

struct ReturnStmt : public Stmt {
    ExprPtr value;
};

struct BreakStmt : public Stmt {};
struct ContinueStmt : public Stmt {};

struct DeferStmt : public Stmt {
    ExprPtr cleanup;
};

// ========================================================================
// Items / declarations
// ========================================================================

struct Param {
    std::string name;
    Type* type = nullptr;
    bool is_mut = false;
};

struct Field {
    std::string name;
    Type* type = nullptr;
};

struct Variant {
    std::string name;
    std::vector<Type*> payload; // empty = unit variant
};

struct Arm {
    // pattern (M1: full patterns; M0: literal or identifier binder)
    std::string binder;          // if a simple identifier binding
    std::optional<int64_t> int_lit;
    ExprPtr guard;               // M1
    ExprPtr body;
};

struct FuncDecl : public Item {
    std::vector<Param> params;
    Type* ret_type = nullptr;
    bool variadic = false;
    bool is_extern = false;
    bool is_c_export = false;
    std::string link_lib;        // @link("m")
    ExprPtr body;                // null for extern declarations
};

struct StructDecl : public Item {
    std::vector<Field> fields;
};

struct EnumDecl : public Item {
    std::vector<Variant> variants;
};

struct ExternDecl : public Item {
    std::string abi;             // "C"
    std::vector<ItemPtr> items;  // functions declared inside `veli "C" { ... }`
};

// ========================================================================
// Program
// ========================================================================

struct Program {
    std::vector<ItemPtr> items;
    Diagnostics* diags = nullptr;
    TypeArena* arena = nullptr;
};
