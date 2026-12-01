#include "tl/parser.h"

Parser::Parser(Diagnostics& diags, Lexer& lex, TypeArena& arena)
    : diags_(diags), lex_(lex), arena_(arena) {
    advance(); // prime cur_
}

Program Parser::parse_program() {
    Program prog;
    prog.diags = &diags_;
    prog.arena = &arena_;
    while (!check(TokenKind::eof)) {
        if (check(TokenKind::error)) {
            advance();
            continue;
        }
        uint32_t before = lex_.pos();
        prog.items.push_back(parse_item());
        // If parse_item did not consume any token (e.g. unexpected token),
        // skip past it to avoid an infinite loop allocating items.
        if (lex_.pos() == before) {
            advance();
        }
    }
    return prog;
}

// ---------- items ----------

ItemPtr Parser::parse_item() {
    bool is_pub = false;
    if (check_kw(Keyword::pothu)) { advance(); is_pub = true; }
    if (check_kw(Keyword::thani)) advance(); // private = default

    if (check_kw(Keyword::seyal)) {
        auto fd = parse_func_decl(false);
        if (fd) { static_cast<Item*>(fd.get())->is_pub = is_pub; }
        return fd;
    }
    if (check_kw(Keyword::veli)) {
        return parse_extern_block();
    }
    if (check_kw(Keyword::kattamaippu)) return parse_struct_decl();
    if (check_kw(Keyword::pattiyal)) return parse_enum_decl();
    if (check_kw(Keyword::puguthu)) {
        advance(); // puguthu
        auto it = std::make_unique<Item>();
        it->kind = Item::Kind::Extern; // import marker
        if (check(TokenKind::soll_lit)) {
            it->name = std::string(cur_.text);
            advance();
        } else {
            error("expected string literal after 'puguthu'");
        }
        expect(TokenKind::semi);
        return it;
    }
    if (check_kw(Keyword::oppantham)) {
        advance();
        error("trait declarations not yet implemented (M1)");
        auto it = std::make_unique<Item>();
        it->kind = Item::Kind::Trait;
        return it;
    }

    error("expected declaration (seyal, kattamaippu, pattiyal, veli, puguthu)");
    auto it = std::make_unique<Item>();
    it->kind = Item::Kind::Func;
    return it;
}

ItemPtr Parser::parse_func_decl(bool is_extern) {
    advance(); // seyal
    auto fd = std::make_unique<FuncDecl>();
    Item* item = fd.get();
    item->kind = Item::Kind::Func;
    item->is_pub = false;
    fd->is_extern = is_extern;

    if (check(TokenKind::ident)) {
        item->name = std::string(cur_.text);
        advance();
    } else {
        error("expected function name after 'seyal'");
        item->name = "<unknown>";
    }

    expect(TokenKind::l_paren);
    while (!check(TokenKind::r_paren) && !check(TokenKind::eof)) {
        uint32_t before = lex_.pos();
        // variadic: ...
        if (check(TokenKind::dotdot)) {
            advance();
            if (check(TokenKind::dot)) advance(); // consume third dot of ...
            fd->variadic = true;
            break;
        }
        Param p;
        bool mut = false;
        if (check_kw(Keyword::maari)) { advance(); mut = true; }
        if (check(TokenKind::ident)) {
            p.name = std::string(cur_.text);
            p.is_mut = mut;
            advance();
            expect(TokenKind::colon);
            p.type = parse_type();
            fd->params.push_back(std::move(p));
        } else {
            error("expected parameter name");
            // skip to comma or ) to avoid stalling
            if (!match(TokenKind::comma) && !check(TokenKind::r_paren)) advance();
        }
        if (lex_.pos() == before) advance(); // guarantee forward progress
        if (!match(TokenKind::comma)) break;
    }
    expect(TokenKind::r_paren);

    if (match(TokenKind::arrow)) {
        fd->ret_type = parse_type();
    } else {
        fd->ret_type = arena_.make_unit();
    }

    if (check(TokenKind::l_brace)) {
        fd->body = parse_block_expr();
    } else if (is_extern || check(TokenKind::semi)) {
        expect(TokenKind::semi);
    } else {
        error("expected function body or ';'");
    }

    return fd;
}

ItemPtr Parser::parse_struct_decl() {
    advance(); // kattamaippu
    auto sd = std::make_unique<StructDecl>();
    Item* item = sd.get();
    item->kind = Item::Kind::Struct;

    if (check(TokenKind::ident)) {
        item->name = std::string(cur_.text);
        advance();
    } else {
        error("expected struct name");
        item->name = "<unknown>";
    }

    expect(TokenKind::l_brace);
    while (!check(TokenKind::r_brace) && !check(TokenKind::eof)) {
        uint32_t before = lex_.pos();
        Field f;
        while (check_kw(Keyword::pothu) || check_kw(Keyword::thani)) advance();
        if (check(TokenKind::ident)) {
            f.name = std::string(cur_.text);
            advance();
            expect(TokenKind::colon);
            f.type = parse_type();
            sd->fields.push_back(std::move(f));
        } else {
            error("expected field name");
            // Skip to the next separator so parsing can recover.
            while (!check(TokenKind::comma) && !check(TokenKind::semi) &&
                   !check(TokenKind::r_brace) && !check(TokenKind::eof)) {
                advance();
            }
        }
        if (lex_.pos() == before) advance(); // guarantee forward progress
        if (!match(TokenKind::comma) && !match(TokenKind::semi)) {
            if (!check(TokenKind::r_brace)) break;
        }
    }
    expect(TokenKind::r_brace);
    return sd;
}

ItemPtr Parser::parse_enum_decl() {
    advance(); // pattiyal
    auto ed = std::make_unique<EnumDecl>();
    Item* item = ed.get();
    item->kind = Item::Kind::Enum;

    if (check(TokenKind::ident)) {
        item->name = std::string(cur_.text);
        advance();
    } else {
        error("expected enum name");
        item->name = "<unknown>";
    }

    expect(TokenKind::l_brace);
    while (!check(TokenKind::r_brace) && !check(TokenKind::eof)) {
        uint32_t before = lex_.pos();
        Variant v;
        if (check(TokenKind::ident)) {
            v.name = std::string(cur_.text);
            advance();
            if (check(TokenKind::l_paren)) {
                advance();
                while (!check(TokenKind::r_paren) && !check(TokenKind::eof)) {
                    uint32_t pbefore = lex_.pos();
                    v.payload.push_back(parse_type());
                    if (!match(TokenKind::comma)) break;
                    if (lex_.pos() == pbefore) advance();
                }
                expect(TokenKind::r_paren);
            }
            ed->variants.push_back(std::move(v));
        } else {
            error("expected variant name");
            while (!check(TokenKind::comma) && !check(TokenKind::semi) &&
                   !check(TokenKind::r_brace) && !check(TokenKind::eof)) {
                advance();
            }
        }
        if (lex_.pos() == before) advance(); // guarantee forward progress
        if (!match(TokenKind::comma) && !match(TokenKind::semi)) {
            if (!check(TokenKind::r_brace)) break;
        }
    }
    expect(TokenKind::r_brace);
    return ed;
}

ItemPtr Parser::parse_extern_block() {
    advance(); // veli
    auto ed = std::make_unique<ExternDecl>();
    Item* item = ed.get();
    item->kind = Item::Kind::Extern;

    if (!check(TokenKind::soll_lit)) {
        error("expected string literal ABI after 'veli'");
        return ed;
    }
    ed->abi = std::string(cur_.text);
    item->name = "extern " + ed->abi;
    advance();

    if (check(TokenKind::l_brace)) {
        advance();
        while (!check(TokenKind::r_brace) && !check(TokenKind::eof)) {
            while (check_kw(Keyword::pothu) || check_kw(Keyword::thani)) advance();
            if (check_kw(Keyword::seyal)) {
                ed->items.push_back(parse_func_decl(true));
            } else {
                error("expected function declaration inside extern block");
                advance();
            }
        }
        expect(TokenKind::r_brace);
    } else {
        if (check_kw(Keyword::seyal)) {
            ed->items.push_back(parse_func_decl(true));
        }
    }

    return ed;
}

// ---------- statements ----------

StmtPtr Parser::parse_stmt() {
    if (check_kw(Keyword::edu)) {
        advance(); // consume edu
        bool is_mut = false;
        if (check_kw(Keyword::maari)) { advance(); is_mut = true; }
        else if (check_kw(Keyword::maradha)) { advance(); is_mut = false; }
        return parse_let_stmt_after_edu(is_mut);
    }
    if (check_kw(Keyword::maari)) {
        return parse_let_stmt(true);
    }
    if (check_kw(Keyword::thirumbu)) return parse_return_stmt();
    if (check_kw(Keyword::pinbu)) return parse_defer_stmt();
    if (check_kw(Keyword::niruthu)) {
        advance();
        expect(TokenKind::semi);
        auto b = std::make_unique<BreakStmt>();
        b->kind = Stmt::Kind::Break;
        return b;
    }
    if (check_kw(Keyword::thodar)) {
        advance();
        expect(TokenKind::semi);
        auto c = std::make_unique<ContinueStmt>();
        c->kind = Stmt::Kind::Continue;
        return c;
    }
    auto es = std::make_unique<ExprStmt>();
    es->kind = Stmt::Kind::Expr;
    es->expr = parse_expr();
    if (!check(TokenKind::eof) && !check(TokenKind::r_brace)) {
        Expr::Kind k = es->expr->kind;
        bool block_like = (k == Expr::Kind::If || k == Expr::Kind::Loop ||
                           k == Expr::Kind::Match || k == Expr::Kind::Block);
        if (!(block_like && !check(TokenKind::semi))) {
            expect(TokenKind::semi);
        }
    }
    return es;
}

// edu [maari|maradha] name [: type] = init ;
StmtPtr Parser::parse_let_stmt_after_edu(bool is_mut) {
    auto ls = std::make_unique<LetStmt>();
    ls->kind = Stmt::Kind::Let;
    ls->is_mut = is_mut;
    if (check(TokenKind::ident)) {
        ls->name = std::string(cur_.text);
        advance();
    } else {
        error("expected variable name after 'edu'");
        while (!check(TokenKind::semi) && !check(TokenKind::r_brace) &&
               !check(TokenKind::eof)) {
            advance();
        }
    }
    if (match(TokenKind::colon)) {
        ls->declared_type = parse_type();
    }
    if (match(TokenKind::eq)) {
        ls->init = parse_expr();
    }
    expect(TokenKind::semi);
    return ls;
}

// maari name [: type] = init ;  (standalone shorthand)
StmtPtr Parser::parse_let_stmt(bool is_mut) {
    advance(); // maari
    auto ls = std::make_unique<LetStmt>();
    ls->kind = Stmt::Kind::Let;
    ls->is_mut = is_mut;
    if (check(TokenKind::ident)) {
        ls->name = std::string(cur_.text);
        advance();
    } else {
        error("expected variable name after 'maari'");
        while (!check(TokenKind::semi) && !check(TokenKind::r_brace) &&
               !check(TokenKind::eof)) {
            advance();
        }
    }
    if (match(TokenKind::colon)) {
        ls->declared_type = parse_type();
    }
    if (match(TokenKind::eq)) {
        ls->init = parse_expr();
    }
    expect(TokenKind::semi);
    return ls;
}

StmtPtr Parser::parse_return_stmt() {
    advance(); // thirumbu
    auto rs = std::make_unique<ReturnStmt>();
    rs->kind = Stmt::Kind::Return;
    rs->span = cur_.span;
    if (!check(TokenKind::semi) && !check(TokenKind::r_brace) &&
        !check(TokenKind::eof)) {
        rs->value = parse_expr();
    }
    expect(TokenKind::semi);
    return rs;
}

StmtPtr Parser::parse_defer_stmt() {
    advance(); // pinbu
    auto ds = std::make_unique<DeferStmt>();
    ds->kind = Stmt::Kind::Defer;
    ds->cleanup = parse_expr();
    expect(TokenKind::semi);
    return ds;
}

// ---------- expressions ----------

ExprPtr Parser::parse_expr(Prec p) {
    ExprPtr lhs = parse_postfix(std::move(parse_prefix()));
    while (true) {
        Prec next = prec_of(cur_.kind);
        // Lowest means "not a binary operator" (e.g. }, ;, eof) — always stop.
        if (next == Prec::Lowest || static_cast<uint8_t>(next) < static_cast<uint8_t>(p)) break;
        TokenKind op = cur_.kind;
        advance();
        ExprPtr rhs = parse_postfix(std::move(parse_expr(static_cast<Prec>(static_cast<uint8_t>(next) + 1))));
        auto be = std::make_unique<BinaryExpr>();
        be->kind = Expr::Kind::Binary;
        be->op = op;
        be->lhs = std::move(lhs);
        be->rhs = std::move(rhs);
        be->span = be->lhs->span;
        lhs = std::move(be);
    }
    return lhs;
}

ExprPtr Parser::parse_prefix() {
    // Prefix unary operators: negation, logical not, bitwise not.
    if (cur_.kind == TokenKind::minus || cur_.kind == TokenKind::bang ||
        cur_.kind == TokenKind::tilde) {
        TokenKind op = cur_.kind;
        Span sp = cur_.span;
        advance();
        auto ue = std::make_unique<UnaryExpr>();
        ue->kind = Expr::Kind::Unary;
        ue->op = op;
        // Bind postfix tighter than the unary operator: -a.b is -(a.b).
        ue->operand = parse_postfix(parse_prefix());
        ue->span = sp;
        return ue;
    }
    switch (cur_.kind) {
        case TokenKind::int_lit: {
            auto e = std::make_unique<LiteralExpr>();
            e->kind = Expr::Kind::Literal;
            e->lit_kind = LiteralExpr::LitKind::Int;
            e->int_value = cur_.int_value;
            e->span = cur_.span;
            advance();
            return e;
        }
        case TokenKind::float_lit: {
            auto e = std::make_unique<LiteralExpr>();
            e->kind = Expr::Kind::Literal;
            e->lit_kind = LiteralExpr::LitKind::Float;
            e->float_value = cur_.float_value;
            e->span = cur_.span;
            advance();
            return e;
        }
        case TokenKind::char_lit: {
            auto e = std::make_unique<LiteralExpr>();
            e->kind = Expr::Kind::Literal;
            e->lit_kind = LiteralExpr::LitKind::Char;
            e->char_value = cur_.char_value;
            e->span = cur_.span;
            advance();
            return e;
        }
        case TokenKind::soll_lit: {
            auto e = std::make_unique<LiteralExpr>();
            e->kind = Expr::Kind::Literal;
            e->lit_kind = LiteralExpr::LitKind::String;
            e->string_value = cur_.decoded;
            e->span = cur_.span;
            advance();
            return e;
        }
        case TokenKind::c_soll_lit: {
            auto e = std::make_unique<LiteralExpr>();
            e->kind = Expr::Kind::Literal;
            e->lit_kind = LiteralExpr::LitKind::CString;
            e->c_string_value = cur_.decoded;
            e->span = cur_.span;
            advance();
            return e;
        }
        case TokenKind::kw: {
            switch (cur_.kw) {
                case Keyword::aam: {
                    auto e = std::make_unique<LiteralExpr>();
                    e->kind = Expr::Kind::Literal;
                    e->lit_kind = LiteralExpr::LitKind::Bool;
                    e->bool_value = true;
                    e->span = cur_.span;
                    advance();
                    return e;
                }
                case Keyword::illai: {
                    auto e = std::make_unique<LiteralExpr>();
                    e->kind = Expr::Kind::Literal;
                    e->lit_kind = LiteralExpr::LitKind::Bool;
                    e->bool_value = false;
                    e->span = cur_.span;
                    advance();
                    return e;
                }
                case Keyword::enil: return parse_if_expr();
                case Keyword::sutru: return parse_loop_expr();
                case Keyword::poruthu: return parse_match_expr();
                default: break;
            }
            break;
        }
        case TokenKind::ident: {
            auto e = std::make_unique<VarRefExpr>();
            e->kind = Expr::Kind::VarRef;
            e->name = std::string(cur_.text);
            e->span = cur_.span;
            advance();
            return e;
        }
        case TokenKind::l_paren: {
            advance();
            if (check(TokenKind::r_paren)) {
                advance();
                auto e = std::make_unique<LiteralExpr>();
                e->kind = Expr::Kind::Literal;
                e->lit_kind = LiteralExpr::LitKind::Unit;
                e->span = cur_.span;
                return e;
            }
            ExprPtr inner = parse_expr();
            if (check(TokenKind::comma)) {
                auto te = std::make_unique<TupleExpr>();
                te->kind = Expr::Kind::Tuple;
                te->elems.push_back(std::move(inner));
                while (match(TokenKind::comma)) {
                    if (check(TokenKind::r_paren)) break;
                    te->elems.push_back(parse_expr());
                }
                expect(TokenKind::r_paren);
                return te;
            }
            expect(TokenKind::r_paren);
            return inner;
        }
        case TokenKind::l_brace:
            return parse_block_expr();
        case TokenKind::l_bracket: {
            advance();
            auto ae = std::make_unique<ArrayExpr>();
            ae->kind = Expr::Kind::Array;
            if (!check(TokenKind::r_bracket)) {
                ae->elems.push_back(parse_expr());
                while (match(TokenKind::comma)) {
                    if (check(TokenKind::r_bracket)) break;
                    ae->elems.push_back(parse_expr());
                }
            }
            expect(TokenKind::r_bracket);
            return ae;
        }
        default:
            break;
    }
    error("unexpected token in expression");
    auto e = std::make_unique<LiteralExpr>();
    e->kind = Expr::Kind::Error;
    e->span = cur_.span;
    // Consume the offending token unless it is a structural delimiter, so the
    // surrounding loop always makes progress.
    if (!check(TokenKind::eof) && !check(TokenKind::r_brace) &&
        !check(TokenKind::r_paren) && !check(TokenKind::r_bracket) &&
        !check(TokenKind::semi) && !check(TokenKind::comma)) {
        advance();
    }
    return e;
}

ExprPtr Parser::parse_block_expr() {
    advance(); // {
    auto be = std::make_unique<BlockExpr>();
    be->kind = Expr::Kind::Block;
    while (!check(TokenKind::r_brace) && !check(TokenKind::eof)) {
        uint32_t before = lex_.pos();
        if (check_kw(Keyword::edu)) {
            advance(); // consume edu
            bool is_mut = false;
            if (check_kw(Keyword::maari)) { advance(); is_mut = true; }
            else if (check_kw(Keyword::maradha)) { advance(); is_mut = false; }
            be->stmts.push_back(parse_let_stmt_after_edu(is_mut));
        } else if (check_kw(Keyword::maari)) {
            be->stmts.push_back(parse_let_stmt(true));
        } else if (check_kw(Keyword::thirumbu)) {
            be->stmts.push_back(parse_return_stmt());
        } else if (check_kw(Keyword::pinbu)) {
            be->stmts.push_back(parse_defer_stmt());
        } else if (check_kw(Keyword::niruthu)) {
            advance();
            auto b = std::make_unique<BreakStmt>();
            b->kind = Stmt::Kind::Break;
            be->stmts.push_back(std::move(b));
            expect(TokenKind::semi);
        } else if (check_kw(Keyword::thodar)) {
            advance();
            auto c = std::make_unique<ContinueStmt>();
            c->kind = Stmt::Kind::Continue;
            be->stmts.push_back(std::move(c));
            expect(TokenKind::semi);
        } else {
            auto stmt = std::make_unique<ExprStmt>();
            stmt->kind = Stmt::Kind::Expr;
            stmt->expr = parse_expr();
            if (check(TokenKind::r_brace) || check(TokenKind::eof)) {
                be->tail = std::move(stmt->expr);
                break;
            }
            // Block-like expressions (enil/sutru/poruthu/blocks) are valid
            // statements without a trailing ';'.
            Expr::Kind k = stmt->expr->kind;
            bool block_like = (k == Expr::Kind::If || k == Expr::Kind::Loop ||
                               k == Expr::Kind::Match || k == Expr::Kind::Block);
            if (!(block_like && !check(TokenKind::semi))) {
                expect(TokenKind::semi);
            }
            be->stmts.push_back(std::move(stmt));
        }
        // Error recovery: if nothing was consumed this iteration, skip the
        // offending token so the loop always makes forward progress. Without
        // this, a stray token inside a block loops forever and exhausts memory.
        if (lex_.pos() == before) {
            advance();
        }
    }
    expect(TokenKind::r_brace);
    return be;
}

ExprPtr Parser::parse_if_expr() {
    advance(); // enil
    auto ie = std::make_unique<IfExpr>();
    ie->kind = Expr::Kind::If;
    ie->cond = parse_expr();
    ie->then_block = parse_block_expr();
    // At most one `illayenil` tail; a chained `illayenil enil` is represented
    // as a nested if in the else slot (previously the while-loop overwrote the
    // earlier else block, silently dropping branches).
    if (check_kw(Keyword::illayenil)) {
        advance();
        if (check_kw(Keyword::enil)) {
            ie->else_block = parse_if_expr();
        } else {
            ie->else_block = parse_block_expr();
        }
    }
    return ie;
}

ExprPtr Parser::parse_loop_expr() {
    advance(); // sutru
    auto le = std::make_unique<LoopExpr>();
    le->kind = Expr::Kind::Loop;
    le->body = parse_block_expr();
    return le;
}

ExprPtr Parser::parse_match_expr() {
    advance(); // poruthu
    auto me = std::make_unique<MatchExpr>();
    me->kind = Expr::Kind::Match;
    me->subject = parse_expr();
    expect(TokenKind::l_brace);
    while (!check(TokenKind::r_brace) && !check(TokenKind::eof)) {
        uint32_t before = lex_.pos();
        auto arm = std::make_unique<Arm>();
        if (check(TokenKind::ident)) {
            arm->binder = std::string(cur_.text);
            advance();
        } else if (check(TokenKind::int_lit)) {
            arm->int_lit = cur_.int_value;
            advance();
        }
        match(TokenKind::arrow);
        if (check(TokenKind::l_brace)) {
            arm->body = parse_block_expr();
        } else {
            error("expected '{' to start match arm body");
        }
        match(TokenKind::comma);
        me->arms.push_back(std::move(arm));
        if (lex_.pos() == before) advance(); // guarantee forward progress
    }
    expect(TokenKind::r_brace);
    return me;
}

// ---------- postfix ----------

ExprPtr Parser::parse_postfix(ExprPtr e) {
    while (true) {
        if (check(TokenKind::l_paren)) {
            advance();
            auto ce = std::make_unique<CallExpr>();
            ce->kind = Expr::Kind::Call;
            ce->span = e->span;
            ce->callee = std::move(e);
            if (!check(TokenKind::r_paren)) {
                ce->args.push_back(parse_expr());
                while (match(TokenKind::comma)) {
                    if (check(TokenKind::r_paren)) break;
                    ce->args.push_back(parse_expr());
                }
            }
            expect(TokenKind::r_paren);
            e = std::move(ce);
        } else if (check(TokenKind::dot)) {
            advance();
            if (check(TokenKind::ident)) {
                auto fe = std::make_unique<FieldAccessExpr>();
                fe->kind = Expr::Kind::FieldAccess;
                fe->span = e->span;
                fe->base = std::move(e);
                fe->field = std::string(cur_.text);
                advance();
                e = std::move(fe);
            } else {
                error("expected field after '.'");
                return e;
            }
        } else if (check(TokenKind::l_bracket)) {
            advance();
            auto ie = std::make_unique<IndexExpr>();
            ie->kind = Expr::Kind::Index;
            ie->span = e->span;
            ie->base = std::move(e);
            ie->index = parse_expr();
            expect(TokenKind::r_bracket);
            e = std::move(ie);
        } else {
            break;
        }
    }
    return e;
}

// ---------- types ----------

Type* Parser::parse_type() {
    Type* base = nullptr;
    if (check(TokenKind::ident)) {
        std::string name = std::string(cur_.text);
        advance();
        if (name == "en8") base = arena_.make_primitive(PrimitiveKind::i8);
        else if (name == "en16") base = arena_.make_primitive(PrimitiveKind::i16);
        else if (name == "en32") base = arena_.make_primitive(PrimitiveKind::i32);
        else if (name == "en64") base = arena_.make_primitive(PrimitiveKind::i64);
        else if (name == "en128") base = arena_.make_primitive(PrimitiveKind::i128);
        else if (name == "uen8") base = arena_.make_primitive(PrimitiveKind::u8);
        else if (name == "uen16") base = arena_.make_primitive(PrimitiveKind::u16);
        else if (name == "uen32") base = arena_.make_primitive(PrimitiveKind::u32);
        else if (name == "uen64") base = arena_.make_primitive(PrimitiveKind::u64);
        else if (name == "uen128") base = arena_.make_primitive(PrimitiveKind::u128);
        else if (name == "paguthi32") base = arena_.make_primitive(PrimitiveKind::f32);
        else if (name == "paguthi64") base = arena_.make_primitive(PrimitiveKind::f64);
        else if (name == "boolium") base = arena_.make_primitive(PrimitiveKind::unmai);
        else if (name == "ezhuthu") base = arena_.make_primitive(PrimitiveKind::ezhuthu);
        else if (name == "soll") base = arena_.make_primitive(PrimitiveKind::soll);
        else if (name == "c_soll") base = arena_.make_primitive(PrimitiveKind::c_soll);
        else if (name == "inmai") base = arena_.make_primitive(PrimitiveKind::veedi);
        else {
            // User-defined type (struct/enum) if already registered; otherwise
            // treat it as a type parameter placeholder.
            if (Type* named = arena_.find_named(name)) base = named;
            else base = arena_.make_type_param(name);
        }
    } else {
        error("expected type");
        base = arena_.make_primitive(PrimitiveKind::veedi);
    }
    return parse_type_suffix(base);
}

Type* Parser::parse_type_suffix(Type* base) {
    if (match(TokenKind::star)) {
        return arena_.make_pointer(base);
    }
    if (check(TokenKind::l_bracket)) {
        advance();
        if (match(TokenKind::r_bracket)) {
            return arena_.make_slice(base);
        }
        if (check(TokenKind::int_lit)) {
            uint64_t n = static_cast<uint64_t>(cur_.int_value);
            advance();
            expect(TokenKind::r_bracket);
            return arena_.make_array(base, n);
        }
        error("expected array size");
    }
    return base;
}

// ---------- helpers ----------

bool Parser::match(TokenKind k) {
    if (check(k)) { advance(); return true; }
    return false;
}

bool Parser::match_kw(Keyword k) {
    if (check_kw(k)) { advance(); return true; }
    return false;
}

Token Parser::expect(TokenKind k) {
    if (check(k)) {
        Token t = cur_;
        advance();
        return t;
    }
    error_at(cur_, "expected " + token_name(k));
    return cur_;
}

void Parser::error_at(Token tok, std::string msg) {
    diags_.error(tok.span, std::move(msg));
}

void Parser::error(std::string msg) {
    diags_.error(cur_.span, std::move(msg));
}

static Prec bin_prec(TokenKind k) {
    switch (k) {
        case TokenKind::eq: case TokenKind::pluseq: case TokenKind::minuseq:
        case TokenKind::stareq: case TokenKind::slasheq: return Prec::Assign;
        case TokenKind::dor: return Prec::LogicalOr;
        case TokenKind::dand: return Prec::LogicalAnd;
        case TokenKind::pipe: return Prec::BitOr;
        case TokenKind::caret: return Prec::BitXor;
        case TokenKind::amp: return Prec::BitAnd;
        case TokenKind::eqeq: case TokenKind::neq: return Prec::Equality;
        case TokenKind::lt: case TokenKind::lte: case TokenKind::gt: case TokenKind::gte:
            return Prec::Comparison;
        case TokenKind::plus: case TokenKind::minus: return Prec::Term;
        case TokenKind::star: case TokenKind::slash: case TokenKind::percent:
            return Prec::Factor;
        default: return Prec::Lowest;
    }
}

Prec Parser::prec_of(TokenKind k) {
    if (k == TokenKind::l_paren || k == TokenKind::dot || k == TokenKind::l_bracket)
        return Prec::Call;
    return bin_prec(k);
}

std::string Parser::token_name(TokenKind k) {
    switch (k) {
        case TokenKind::eof: return "end of file";
        case TokenKind::l_paren: return "'('";
        case TokenKind::r_paren: return "')'";
        case TokenKind::l_brace: return "'{'";
        case TokenKind::r_brace: return "'}'";
        case TokenKind::semi: return "';'";
        default: return "token";
    }
}
