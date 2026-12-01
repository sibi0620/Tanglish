#include "tl/sema.h"

void Scope::define(std::string name, Type* ty, bool is_mut) {
    // Do not move `name` twice: argument evaluation order is unspecified and
    // could store the symbol under an empty key.
    Symbol sym;
    sym.name = name;
    sym.type = ty;
    sym.is_mut = is_mut;
    symbols[std::move(name)] = std::move(sym);
}

Symbol* Scope::resolve(std::string_view name) {
    Scope* s = this;
    while (s) {
        auto it = s->symbols.find(std::string(name));
        if (it != s->symbols.end()) return &it->second;
        s = s->parent;
    }
    return nullptr;
}

// ==== Sema ================================================================

Sema::Sema(Diagnostics& diags, TypeArena& arena)
    : diags_(diags), arena_(arena) {}

void Sema::error(Span sp, std::string msg) {
    diags_.error(sp, std::move(msg));
}

void Sema::analyze(Program& prog) {
    Scope root_scope;
    scope_ = &root_scope;

    // Pass 0: register user-defined struct types so they resolve in signatures.
    for (auto& it : prog.items) {
        if (it->kind == Item::Kind::Struct) {
            auto* sd = static_cast<StructDecl*>(it.get());
            if (sd->name.empty() || arena_.find_named(sd->name)) continue;
            std::vector<std::pair<std::string, Type*>> fields;
            fields.reserve(sd->fields.size());
            for (auto& f : sd->fields) {
                fields.emplace_back(f.name, f.type ? f.type
                                                   : arena_.make_primitive(PrimitiveKind::veedi));
            }
            arena_.make_struct(sd->name, std::move(fields));
        }
    }

    // Pass 1: register every function (including externs) so calls resolve
    // regardless of declaration order.
    auto register_fn = [&](FuncDecl* fd) {
        if (fd->name.empty()) return;
        std::vector<Type*> ptypes;
        ptypes.reserve(fd->params.size());
        for (auto& p : fd->params) {
            ptypes.push_back(p.type ? p.type : arena_.make_primitive(PrimitiveKind::veedi));
        }
        Type* ft = arena_.make_function(ptypes, fd->ret_type ? fd->ret_type : arena_.make_unit(),
                                        fd->variadic);
        scope_->define(fd->name, ft, false);
    };
    for (auto& it : prog.items) {
        if (it->kind == Item::Kind::Func) {
            register_fn(static_cast<FuncDecl*>(it.get()));
        } else if (it->kind == Item::Kind::Extern) {
            auto* ed = static_cast<ExternDecl*>(it.get());
            for (auto& sub : ed->items) {
                if (sub->kind == Item::Kind::Func) register_fn(static_cast<FuncDecl*>(sub.get()));
            }
        }
    }

    // Pass 2: check each item body.
    for (auto& it : prog.items) {
        visit_item(it.get());
    }
}

void Sema::visit_item(Item* it) {
    switch (it->kind) {
        case Item::Kind::Func:
            check_func(static_cast<FuncDecl*>(it));
            break;
        case Item::Kind::Struct:
            check_struct(static_cast<StructDecl*>(it));
            break;
        case Item::Kind::Enum:
            check_enum(static_cast<EnumDecl*>(it));
            break;
        default:
            break;
    }
}

void Sema::check_func(FuncDecl* fd) {
    Scope fn_scope;
    fn_scope.parent = scope_;
    Scope* prev = scope_;
    scope_ = &fn_scope;

    for (auto& p : fd->params) {
        scope_->define(p.name, p.type ? p.type : arena_.make_primitive(PrimitiveKind::veedi), p.is_mut);
    }

    current_fn_ret_ = fd->ret_type ? fd->ret_type : arena_.make_unit();
    if (fd->body) {
        check_expr(fd->body.get()); // body is a BlockExpr
    }
    current_fn_ret_ = nullptr;

    scope_ = prev;
}

void Sema::check_struct(StructDecl* sd) {
    uint64_t offset = 0;
    uint64_t align = 1;
    for (auto& f : sd->fields) {
        if (auto a = type_align_of(f.type)) {
            offset = (offset + *a - 1) / *a * *a;
            if (auto sz = type_size_of(f.type)) offset += *sz;
            align = std::max(align, *a);
        }
    }
    (void)sd;
}

void Sema::check_enum(EnumDecl* ed) {
    (void)ed;
}

// ==== expressions =========================================================

Type* Sema::check_expr(Expr* e) {
    if (!e) return arena_.make_unit();
    switch (e->kind) {
        case Expr::Kind::Literal: {
            auto* le = static_cast<LiteralExpr*>(e);
            switch (le->lit_kind) {
                case LiteralExpr::LitKind::Int: e->type = arena_.make_primitive(PrimitiveKind::i32); break;
                case LiteralExpr::LitKind::Float: e->type = arena_.make_primitive(PrimitiveKind::f64); break;
                case LiteralExpr::LitKind::Char: e->type = arena_.make_primitive(PrimitiveKind::ezhuthu); break;
                case LiteralExpr::LitKind::String: e->type = arena_.make_primitive(PrimitiveKind::soll); break;
                case LiteralExpr::LitKind::CString: e->type = arena_.make_primitive(PrimitiveKind::c_soll); break;
                case LiteralExpr::LitKind::Bool: e->type = arena_.make_primitive(PrimitiveKind::unmai); break;
                case LiteralExpr::LitKind::Unit: e->type = arena_.make_unit(); break;
            }
            return e->type;
        }
        case Expr::Kind::VarRef: {
            auto* vr = static_cast<VarRefExpr*>(e);
            Symbol* sym = scope_->resolve(vr->name);
            if (!sym) { error(e->span, "unknown variable: " + vr->name); e->type = arena_.make_primitive(PrimitiveKind::veedi); return e->type; }
            e->type = sym->type;
            return e->type;
        }
        case Expr::Kind::Call: {
            auto* ce = static_cast<CallExpr*>(e);
            auto* vr0 = dynamic_cast<VarRefExpr*>(ce->callee.get());
            // Builtin print: handled before name resolution so `kooru` never
            // produces an "unknown variable" diagnostic.
            if (vr0 && vr0->name == "kooru") {
                for (auto& a : ce->args) check_expr(a.get());
                e->type = arena_.make_unit();
                return e->type;
            }
            Type* callee_ty = check_expr(ce->callee.get());
            if (callee_ty->kind == TypeKind::Function) {
                auto* ft = callee_ty->as_function();
                for (size_t i = 0; i < ce->args.size(); ++i) {
                    Type* at = check_expr(ce->args[i].get());
                    if (i < ft->params.size()) unify(at, ft->params[i], ce->args[i]->span);
                }
                e->type = ft->ret ? ft->ret : arena_.make_unit();
            } else {
                std::string nm = vr0 ? vr0->name : std::string("<expr>");
                error(e->span, "callee is not a function: " + nm + " (" +
                                   callee_ty->to_string() + ")");
                e->type = arena_.make_primitive(PrimitiveKind::veedi);
            }
            return e->type;
        }
        case Expr::Kind::Binary: {
            auto* be = static_cast<BinaryExpr*>(e);
            bool is_assign = (be->op == TokenKind::eq || be->op == TokenKind::pluseq ||
                              be->op == TokenKind::minuseq || be->op == TokenKind::stareq ||
                              be->op == TokenKind::slasheq);
            if (is_assign) {
                // The left-hand side must be a mutable lvalue; do not evaluate
                // it as an rvalue here (that would lose the storage location).
                Type* lt = nullptr;
                if (auto* vr = dynamic_cast<VarRefExpr*>(be->lhs.get())) {
                    Symbol* sym = scope_->resolve(vr->name);
                    if (!sym) {
                        error(be->lhs->span, "unknown variable: " + vr->name);
                    } else {
                        if (!sym->is_mut) {
                            error(be->lhs->span,
                                  "cannot assign to immutable variable: " + vr->name);
                        }
                        vr->type = sym->type;
                        lt = sym->type;
                    }
                } else if (dynamic_cast<FieldAccessExpr*>(be->lhs.get())) {
                    lt = check_expr(be->lhs.get());
                } else {
                    error(be->lhs->span, "left side of assignment is not assignable");
                }
                Type* rt = check_expr(be->rhs.get());
                if (lt && rt) unify(lt, rt, e->span);
                e->type = lt ? lt : (rt ? rt : arena_.make_unit());
                return e->type;
            }
            Type* lt = check_expr(be->lhs.get());
            Type* rt = check_expr(be->rhs.get());
            unify(lt, rt, e->span);
            switch (be->op) {
                case TokenKind::eqeq: case TokenKind::neq:
                case TokenKind::lt: case TokenKind::lte:
                case TokenKind::gt: case TokenKind::gte:
                case TokenKind::dand: case TokenKind::dor:
                    e->type = arena_.make_primitive(PrimitiveKind::unmai);
                    break;
                default:
                    e->type = lt;
                    break;
            }
            return e->type;
        }
        case Expr::Kind::Unary: {
            auto* ue = static_cast<UnaryExpr*>(e);
            e->type = check_expr(ue->operand.get());
            return e->type;
        }
        case Expr::Kind::FieldAccess: {
            auto* fe = static_cast<FieldAccessExpr*>(e);
            Type* bt = check_expr(fe->base.get());
            if (bt->kind == TypeKind::Struct) {
                bool found = false;
                for (auto& f : bt->as_struct()->fields) {
                    if (f.first == fe->field) { e->type = f.second; found = true; break; }
                }
                if (!found) error(e->span, "struct has no field: " + fe->field);
            } else {
                error(e->span, "field access on non-struct");
            }
            if (!e->type) e->type = arena_.make_primitive(PrimitiveKind::veedi);
            return e->type;
        }
        case Expr::Kind::Index: {
            auto* ie = static_cast<IndexExpr*>(e);
            check_expr(ie->base.get());
            check_expr(ie->index.get());
            if (ie->base->type && (ie->base->type->kind == TypeKind::Array ||
                                   ie->base->type->kind == TypeKind::Slice)) {
                e->type = ie->base->type->ptr_elem;
            } else {
                e->type = arena_.make_primitive(PrimitiveKind::veedi);
            }
            return e->type;
        }
        case Expr::Kind::Cast: {
            auto* ce = static_cast<CastExpr*>(e);
            check_expr(ce->operand.get());
            e->type = ce->target_type ? ce->target_type : (e->type ? e->type : arena_.make_primitive(PrimitiveKind::veedi));
            return e->type;
        }
        case Expr::Kind::Block: {
            auto* bl = static_cast<BlockExpr*>(e);
            Scope block_scope;
            block_scope.parent = scope_;
            Scope* prev = scope_;
            scope_ = &block_scope;
            Type* last = arena_.make_unit();
            for (auto& s : bl->stmts) {
                visit_stmt(s.get());
                last = arena_.make_unit();
            }
            if (bl->tail) {
                last = check_expr(bl->tail.get());
            }
            scope_ = prev;
            e->type = last;
            return e->type;
        }
        case Expr::Kind::If: {
            auto* ie = static_cast<IfExpr*>(e);
            Type* ct = check_expr(ie->cond.get());
            unify(ct, arena_.make_primitive(PrimitiveKind::unmai), ie->cond->span);
            check_expr(ie->then_block.get());
            Type* then_t = ie->then_block ? ie->then_block->type : arena_.make_unit();
            Type* else_t = arena_.make_unit();
            if (ie->else_block) {
                check_expr(ie->else_block.get());
                else_t = ie->else_block->type ? ie->else_block->type : arena_.make_unit();
            }
            unify(then_t, else_t, e->span);
            e->type = then_t;
            return e->type;
        }
        case Expr::Kind::Loop: {
            auto* le = static_cast<LoopExpr*>(e);
            bool saved = in_loop_;
            in_loop_ = true;
            check_expr(le->body.get());
            in_loop_ = saved;
            e->type = arena_.make_unit();
            return e->type;
        }
        case Expr::Kind::Match: {
            auto* me = static_cast<MatchExpr*>(e);
            check_expr(me->subject.get());
            Type* common = arena_.make_unit();
            for (auto& arm : me->arms) {
                Scope arm_scope;
                arm_scope.parent = scope_;
                Scope* prev = scope_;
                scope_ = &arm_scope;
                if (!arm->binder.empty()) {
                    arm_scope.define(arm->binder,
                                     me->subject ? me->subject->type : arena_.make_primitive(PrimitiveKind::veedi),
                                     false);
                }
                check_expr(arm->body.get());
                Type* at = arm->body ? arm->body->type : arena_.make_unit();
                common = unify(common, at, e->span);
                scope_ = prev;
            }
            e->type = common;
            return e->type;
        }
        case Expr::Kind::Let: {
            auto* le = static_cast<LetExpr*>(e);
            Type* init_t = check_expr(le->init.get());
            Type* decl_t = le->declared_type ? le->declared_type : init_t;
            unify(init_t, decl_t, e->span);
            scope_->define(le->name, decl_t, le->is_mut);
            e->type = arena_.make_unit();
            return e->type;
        }
        case Expr::Kind::Return: {
            auto* re = static_cast<ReturnExpr*>(e);
            Type* vt = re->value ? check_expr(re->value.get()) : arena_.make_unit();
            unify(vt, current_fn_ret_ ? current_fn_ret_ : arena_.make_unit(), e->span);
            e->type = arena_.make_never();
            return e->type;
        }
        case Expr::Kind::Break:
        case Expr::Kind::Continue:
            if (!in_loop_) error(e->span, "break/continue outside loop");
            e->type = arena_.make_never();
            return e->type;
        case Expr::Kind::Defer: {
            auto* de = static_cast<DeferExpr*>(e);
            check_expr(de->cleanup.get());
            e->type = arena_.make_unit();
            return e->type;
        }
        case Expr::Kind::Tuple: {
            auto* te = static_cast<TupleExpr*>(e);
            std::vector<Type*> etypes;
            for (auto& el : te->elems) etypes.push_back(check_expr(el.get()));
            e->type = arena_.make_tuple(etypes);
            return e->type;
        }
        case Expr::Kind::Array: {
            auto* ae = static_cast<ArrayExpr*>(e);
            Type* elem = arena_.make_primitive(PrimitiveKind::veedi);
            for (auto& el : ae->elems) {
                Type* t = check_expr(el.get());
                if (elem->kind == TypeKind::Primitive && elem->prim == PrimitiveKind::veedi) elem = t;
                else unify(t, elem, el->span);
            }
            e->type = arena_.make_array(elem, static_cast<uint64_t>(ae->elems.size()));
            return e->type;
        }
        case Expr::Kind::SizeOf:
        case Expr::Kind::AlignOf:
            e->type = arena_.make_primitive(PrimitiveKind::u64);
            return e->type;
        default:
            e->type = arena_.make_primitive(PrimitiveKind::veedi);
            return e->type;
    }
}

void Sema::visit_stmt(Stmt* s) {
    if (!s) return;
    switch (s->kind) {
        case Stmt::Kind::Let: {
            auto* ls = static_cast<LetStmt*>(s);
            Type* init_t = ls->init ? check_expr(ls->init.get()) : arena_.make_primitive(PrimitiveKind::veedi);
            Type* decl_t = ls->declared_type ? ls->declared_type : init_t;
            unify(init_t, decl_t, s->span);
            scope_->define(ls->name, decl_t, ls->is_mut);
            break;
        }
        case Stmt::Kind::Expr:
            check_expr(static_cast<ExprStmt*>(s)->expr.get());
            break;
        case Stmt::Kind::Return: {
            auto* rs = static_cast<ReturnStmt*>(s);
            Type* vt = rs->value ? check_expr(rs->value.get()) : arena_.make_unit();
            unify(vt, current_fn_ret_ ? current_fn_ret_ : arena_.make_unit(), s->span);
            break;
        }
        case Stmt::Kind::Break:
        case Stmt::Kind::Continue:
            if (!in_loop_) error(s->span, "break/continue outside loop");
            break;
        case Stmt::Kind::Defer:
            check_expr(static_cast<DeferStmt*>(s)->cleanup.get());
            break;
        default:
            break;
    }
}

Type* Sema::unify(Type* a, Type* b, Span sp) {
    if (a == b) return a;
    if (!a) return b;
    if (!b) return a;
    if (a->kind != b->kind) {
        // i32 literal can coerce to other primitive types in M0.
        if (a->kind == TypeKind::Primitive && a->prim == PrimitiveKind::i32 &&
            b->kind == TypeKind::Primitive) {
            return b;
        }
        error(sp, "type mismatch: " + a->to_string() + " vs " + b->to_string());
        return b;
    }
    return b;
}
