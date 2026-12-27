// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "front/parser_impl.h"
#include "os/macos/dylib.h"

namespace Ftl {

namespace {

struct NativeShape {
    enum Kind : u8 { None, Int, Float, Floats, Small, Indirect, Unsupported } kind = None;
    u32 size = 0, align = 1, elem = 0, count = 0;
};
struct NativePlace {
    enum Where : u8 { Nowhere, Ints, Floats, Stack } where = Nowhere;
    u32 at = 0;
};

bool empty_class(const Type* t) {
    if (!t->is_struct() || !t->sd || !t->sd->fields.empty()) return false;
    for (const BaseSpec& b : t->sd->bases)
        if (!empty_class(b.ty)) return false;
    return true;
}

bool float_leaves(const Type* t, u32 off, u32& elem, Vec<u32>& at) {
    if (t->is_float() && t->is_scalar() && (t->size == 4 || t->size == 8)) {
        if (elem && elem != t->size) return false;
        elem = t->size;
        if (!contains(at, off)) at.push_back(off);
        return at.size() <= 4;
    }
    if (t->kind == TypeKind::Array) {
        if (t->count < 0 || t->count > 4) return false;
        for (u32 i = 0; i < u32(t->count); ++i)
            if (!float_leaves(t->base, off + i * t->base->size, elem, at)) return false;
        return true;
    }
    if (!t->is_struct() || !t->sd) return false;
    Vec<u32> own;
    for (const BaseSpec& b : t->sd->bases) {
        if (empty_class(b.ty)) continue;
        if (b.is_virtual || !float_leaves(b.ty, b.offset, elem, own)) return false;
    }
    for (const Field& f : t->sd->fields) {
        if (f.no_unique && empty_class(f.ty)) continue;
        if (f.bit_width || !float_leaves(f.ty, f.offset, elem, own)) return false;
    }
    if (own.size() * elem != t->size) return false;
    for (u32 o : own)
        if (!contains(at, off + o)) at.push_back(off + o);
    return at.size() <= 4;
}

struct NativeArgs {
    u32 ints = 0, floats = 0, stack = 0;
    u32 on_stack(u32 size, u32 align) {
        u32 at = (stack + align - 1) / align * align;
        stack = at + size;
        return at;
    }
    NativePlace place(const NativeShape& s) {
        switch (s.kind) {
            case NativeShape::Int:
                if (ints < 8) return {NativePlace::Ints, ints++};
                return {NativePlace::Stack, on_stack(s.size, s.align)};
            case NativeShape::Float:
            case NativeShape::Floats:
                if (floats + s.count <= 8) return floats += s.count, NativePlace{NativePlace::Floats, floats - s.count};
                floats = 8;
                return {NativePlace::Stack, on_stack(s.size, s.elem)};
            case NativeShape::Small: {
                u32 words = (s.size + 7) / 8;
                if (ints + words <= 8) return ints += words, NativePlace{NativePlace::Ints, ints - words};
                ints = 8;
                return {NativePlace::Stack, on_stack(8 * words, max(s.align, 8u))};
            }
            case NativeShape::Indirect:
                if (ints < 8) return {NativePlace::Ints, ints++};
                return {NativePlace::Stack, on_stack(8, 8)};
            default: return {};
        }
    }
};

}

static bool holds_vector(const Type* t) {
    if (t->kind == TypeKind::Array) return holds_vector(t->base);
    if (!t->is_struct() || !t->sd) return false;
    return t->sd->gnu_vector || (t->sd->tmpl && t->sd->tmpl->name == S___ftl_gvec)
        || std::ranges::any_of(t->sd->fields, [](const Field& f) { return holds_vector(f.ty); })
        || std::ranges::any_of(t->sd->bases, [](const BaseSpec& b) { return holds_vector(b.ty); });
}

static NativeShape native_shape(const Type* t) {
    if (t->kind == TypeKind::Ref && t->copy_in) t = t->base;
    NativeShape s{.size = t->size, .align = max(t->align, 1u)};
    if (t->kind == TypeKind::Void || t->size == 0) return s;
    if (t->is_float() && t->is_scalar())
        return s.kind = NativeShape::Float, s.elem = s.size, s.count = 1, s;
    if (t->kind == TypeKind::Ref || (t->is_scalar() && t->size <= 8)) return s.kind = NativeShape::Int, s;
    if (!t->is_struct() || !t->sd || !trivially_copyable(const_cast<Type*>(t)) || holds_vector(t))
        return s.kind = NativeShape::Unsupported, s;
    if (t->size == 1 && empty_class(t)) return s;
    Vec<u32> at;
    if (float_leaves(t, 0, s.elem, at) && !at.empty())
        return s.kind = NativeShape::Floats, s.count = u32(at.size()), s;
    s.kind = s.size <= 16 ? NativeShape::Small : NativeShape::Indirect;
    return s;
}

namespace {

bool Parser::c_vararg(const Type* t) const {
    return !cxx() || (native_ && trivially_copyable(const_cast<Type*>(t)));
}

bool Parser::native_vararg_by_address(const Type* t) const {
    return native_ && c_vararg(t) && t->is_struct() && !is_sf(t) && native_shape(t).kind == NativeShape::Indirect;
}

Expr* Parser::native_at(Expr* base, u32 off, Type* t, SrcLoc loc) {
    Expr* p = cast(base, ptr(char_type));
    if (off) p = bin(ExprKind::Add, ptr(char_type), p, int_lit(i64(off), long_type, loc));
    return pun(un(ExprKind::Deref, t, cast(p, ptr(t))));
}

Expr* Parser::native_move(Expr* buffer, Expr* object, Type* t, u32 off, bool to_buffer, SrcLoc loc) {
    NativeShape s = native_shape(t);
    if (s.kind != NativeShape::Floats) {
        Expr* slot = native_at(buffer, off, t, loc);
        return cast(bin(ExprKind::Assign, t, to_buffer ? slot : object, to_buffer ? object : slot), void_type);
    }
    Type* e = s.elem == 4 ? float_type : double_type;
    Expr* all = nullptr;
    for (u32 i = 0; i < s.count; ++i) {
        Expr* slot = native_at(buffer, off + 8 * i, e, loc);
        Expr* part = native_at(addr_of(object), i * s.elem, e, loc);
        all = comma(all, bin(ExprKind::Assign, e, to_buffer ? slot : part, to_buffer ? part : slot));
    }
    return cast(all, void_type);
}

bool Parser::native_type(const Type* t) { return native_shape(t).kind != NativeShape::Unsupported; }

void Parser::native_check(const Type* t, SrcLoc loc) {
    if (!native_type(t))
        fatal(loc, "a '{}' passed to or from a dynamic library is not supported by FTLC yet",
              Types::display(t->kind == TypeKind::Ref ? t->base : const_cast<Type*>(t)));
}

void Parser::native_call_body(Func* f, usize first, usize end, Type* ret, Expr* target, Vec<Stmt*>& out, SrcLoc loc) {
    NativeArgs args;
    Vec<NativePlace> places;
    for (usize i = first; i < end; ++i) {
        native_check(f->params[i]->ty, loc);
        places.push_back(args.place(native_shape(f->params[i]->ty)));
    }
    u32 named = (args.stack + 7) & ~7u;
    Var* b = new_temp(array(long_type, (native_stack_args + named) / 8), loc);
    auto buffer = [&] { return addr_of(var_node(b, b->ty, loc)); };
    auto put = [&](u32 off, Expr* v) {
        out.push_back(expr_stmt(bin(ExprKind::Assign, long_type, native_at(buffer(), off, long_type, loc), v), loc));
    };
    for (usize i = first; i < end; ++i) {
        Var* p = f->params[i];
        NativeShape s = native_shape(p->ty);
        NativePlace at = places[i - first];
        if (at.where == NativePlace::Nowhere) continue;
        u32 off = at.where == NativePlace::Ints ? native_ints + 8 * at.at
            : at.where == NativePlace::Floats   ? native_floats + 8 * at.at
                                                : native_stack_args + at.at;
        if (s.kind == NativeShape::Int || s.kind == NativeShape::Float) {
            Type* t = p->ty->kind == TypeKind::Ref ? ptr(p->ty->base) : p->ty;
            Expr* v = var_node(p, t, loc);
            if (at.where == NativePlace::Ints) put(off, cast(v, long_type));
            else out.push_back(expr_stmt(bin(ExprKind::Assign, t, native_at(buffer(), off, t, loc), v), loc));
            continue;
        }
        Type* t = Types::unqual(p->ty->kind == TypeKind::Ref ? p->ty->base : p->ty);
        Expr* object = p->ty->kind == TypeKind::Ref ? pun(un(ExprKind::Deref, t, var_node(p, ptr(t), loc)))
                                                    : var_node(p, t, loc);
        if (s.kind == NativeShape::Indirect) {
            Var* copy = new_temp(t, loc);
            out.push_back(expr_stmt(cast(bin(ExprKind::Assign, t, var_node(copy, t, loc), object), void_type), loc));
            put(off, cast(addr_of(var_node(copy, t, loc)), long_type));
        } else if (at.where == NativePlace::Stack) {
            out.push_back(expr_stmt(cast(bin(ExprKind::Assign, t, native_at(buffer(), off, t, loc), object), void_type), loc));
        } else out.push_back(expr_stmt(native_move(buffer(), object, t, off, true, loc), loc));
    }
    put(native_stack, int_lit(named, long_type, loc));
    Expr *va = int_lit(0, long_type, loc), *words = va;
    if (f->va) {
        va = cast(var_node(f->va, f->va->ty, loc), long_type);
        Expr* count = bin(ExprKind::Sub, ptr(char_type), var_node(f->va, f->va->ty, loc), int_lit(8, long_type, loc));
        words = pun(un(ExprKind::Deref, long_type, cast(count, ptr(long_type))));
    }
    put(native_varargs, va), put(native_vararg_count, words);
    native_check(ret, loc);
    NativeShape r = native_shape(ret);
    auto result = [&] { return un(ExprKind::Deref, ret, var_node(f->params[0], ptr(ret), loc)); };
    if (r.kind == NativeShape::Indirect) put(native_result, cast(var_node(f->params[0], ptr(ret), loc), long_type));
    Func* call = runtime_func("__ftl_native_call");
    Expr* c = mk(ExprKind::Call, void_type, loc);
    c->fn = call, use(call);
    c->args() = {cast(buffer(), ptr(long_type)), cast(target, long_type)};
    out.push_back(expr_stmt(c, loc));
    if (r.kind == NativeShape::Floats) out.push_back(expr_stmt(native_move(buffer(), result(), ret, native_floats, false, loc), loc));
    else if (r.kind == NativeShape::Small) out.push_back(expr_stmt(native_move(buffer(), result(), ret, native_ints, false, loc), loc));
    Stmt* back = mk_stmt(StmtKind::Return, loc);
    if (r.kind == NativeShape::Int || r.kind == NativeShape::Float) {
        Type* t = ret->kind == TypeKind::Ref ? ptr(ret->base) : ret;
        back->expr = native_at(buffer(), r.kind == NativeShape::Float ? native_floats : native_ints, t, loc);
    }
    out.push_back(back);
}

Func* Parser::native_entry(Func* f, i64 k) {
    SrcLoc loc = f->loc;
    Func* e = internal_func(interner().intern("__ftl_native_entry." + std::to_string(k)), void_type, {ptr(long_type)});
    e->native_entry = true;
    Override in(fn_, e);
    Vec<Stmt*> out;
    auto buffer = [&] { return var_node(e->params[0], ptr(long_type), loc); };
    Type* ret = f->ty->base;
    NativeShape r = native_shape(ret);
    NativeArgs args;
    Expr* c = mk(ExprKind::Call, ret->is_aggregate() ? void_type : ret->kind == TypeKind::Ref ? ptr(ret->base) : ret, loc);
    c->fn = f;
    use(f);
    Var* made = nullptr;
    if (r.kind == NativeShape::Indirect) c->args().push_back(cast(native_at(buffer(), native_result, long_type, loc), ptr(ret)));
    else if (ret->is_aggregate()) made = new_temp(Types::unqual(ret), loc), c->args().push_back(addr_of(var_node(made, made->ty, loc)));
    auto stack = [&] { return cast(native_at(buffer(), native_stack, long_type, loc), ptr(char_type)); };
    for (usize i = f->hidden; i < f->ty->params.size(); ++i) {
        Type* p = f->ty->params[i];
        NativeShape s = native_shape(p);
        NativePlace at = args.place(s);
        Expr* base = at.where == NativePlace::Stack ? stack() : buffer();
        u32 off = at.where == NativePlace::Ints ? native_ints + 8 * at.at
            : at.where == NativePlace::Floats   ? native_floats + 8 * at.at
                                                : at.at;
        if (s.kind == NativeShape::Int || s.kind == NativeShape::Float) {
            c->args().push_back(native_at(base, off, p->kind == TypeKind::Ref ? ptr(p->base) : p, loc));
            continue;
        }
        Type* t = Types::unqual(p->kind == TypeKind::Ref ? p->base : p);
        Var* copy = new_temp(t, loc);
        Expr* object = var_node(copy, t, loc);
        if (s.kind == NativeShape::Indirect)
            object = un(ExprKind::Deref, t, cast(native_at(base, off, long_type, loc), ptr(t)));
        else if (at.where == NativePlace::Stack)
            out.push_back(expr_stmt(cast(bin(ExprKind::Assign, t, object, native_at(base, off, t, loc)), void_type), loc));
        else if (at.where != NativePlace::Nowhere)
            out.push_back(expr_stmt(native_move(base, object, t, off, false, loc), loc));
        c->args().push_back(p->kind == TypeKind::Ref ? addr_of(object) : object);
    }
    if (f->ty->variadic)
        c->args().push_back(bin(ExprKind::Add, ptr(char_type), stack(), int_lit((args.stack + 7) & ~7u, long_type, loc)));
    Var* flown = nullptr;
    if (exc_active_ && prog_.uncaught) {
        flown = new_temp(int_type, loc);
        out.push_back(expr_stmt(assign(var_ref(flown, loc), var_ref(exc_active_, loc)), loc));
        out.push_back(expr_stmt(assign(var_ref(exc_active_, loc), int_lit(0, int_type, loc)), loc));
    }
    if (r.kind == NativeShape::Int)
        out.push_back(expr_stmt(bin(ExprKind::Assign, long_type, native_at(buffer(), native_ints, long_type, loc), cast(c, long_type)), loc));
    else if (r.kind == NativeShape::Float)
        out.push_back(expr_stmt(bin(ExprKind::Assign, ret, native_at(buffer(), native_floats, ret, loc), c), loc));
    else out.push_back(expr_stmt(c, loc));
    if (flown) {
        Stmt* thrown = mk_stmt(StmtKind::If, loc);
        thrown->expr = var_ref(exc_active_, loc);
        thrown->body = expr_stmt(call(prog_.uncaught, {}, loc), loc);
        out.push_back(thrown);
        out.push_back(expr_stmt(assign(var_ref(exc_active_, loc), var_ref(flown, loc)), loc));
    }
    if (made && r.kind != NativeShape::None)
        out.push_back(expr_stmt(native_move(buffer(), var_node(made, made->ty, loc), made->ty,
                                            r.kind == NativeShape::Floats ? native_floats : native_ints, true, loc), loc));
    Func* settle = runtime_func("__ftl_native_settle");
    use(settle);
    out.push_back(expr_stmt(call(settle, {}, loc), loc));
    e->body = block_of({}, loc);
    e->body->list() = std::move(out);
    return e;
}

bool Parser::native_callable(const Func* f) const {
    if (f->cls && !f->is_static) return false;
    return native_type(f->ty->base) && std::all_of(f->ty->params.begin() + f->hidden, f->ty->params.end(), native_type);
}

Var* Parser::native_var(Func* f) {
    Var*& at = native_vars_[f];
    if (!at) at = new_global(String(interner().name(f->name)), char_type), at->undefined = true;
    return at;
}

void Parser::export_native_functions() {
    for (const char* name : {"__ftl_native_term", "__ftl_native_detach", "__ftl_native_exit", "__ftl_native_refuse"})
        if (Func* f = runtime_func(name)) use(f), prog_.roots.push_back(f);
    if (!native_output()) return;
    for (usize i = 0; i < prog_.funcs.size(); ++i) {
        Func* f = prog_.funcs[i];
        if (!f->body || f->runtime || f->cls || f->dispatcher || f->implicit || f == prog_.main || (f->attrs & FnAttr::Internal)) continue;
        auto named = prog_.host_names.find(f);
        u32 name = named != prog_.host_names.end() && named->second[2] ? named->second[2] - 1 : f->name;
        if (name == f->name && cxx() && !f->extern_c && f->c_linkage != 1) continue;
        if (named != prog_.host_names.end()) named->second[2] = 0;
        if (StringView shown = interner().name(name); name == f->name && cxx())
            if (usize at = shown.rfind("::"); at != StringView::npos) name = interner().intern(shown.substr(at + 2));
        prog_.native_exports.push_back({name, u32((func_id(f, visible_func_type(f)) - native_func_base) >> 3)});
    }
}

bool Parser::build_native_glue() {
    if (!native_ || !native_finishing_) return false;
    bool changed = false;
    if (!native_exported_) native_exported_ = true, export_native_functions();
    while (native_done_ < native_uses_.size()) {
        Func* f = native_uses_[native_done_++];
        while (f->link) f = f->link;
        StringView name = interner().name(f->name);
        if (f->body || f->lazy || f->queued || !native_symbol(name)) continue;
        SrcLoc loc = f->loc;
        Var* at = native_var(f);
        native_bound_.insert(f);
        f->params.clear();
        for (Type* t : f->ty->params) f->params.push_back(new_var(0, t));
        if (f->ty->variadic) f->params.push_back(f->va = new_var(0, ptr(char_type)));
        f->locals = f->params;
        Override in(fn_, f);
        Stmt* body = mk_stmt(StmtKind::Block, loc);
        native_call_body(f, f->hidden, f->ty->params.size(), f->ty->base, addr_of(var_node(at, char_type, loc)), body->list(), loc);
        f->body = body;
        if (!contains(prog_.funcs, f)) prog_.funcs.push_back(f);
        changed = true;
    }
    Func* call = runtime_func("__ftl_native_call");
    for (; native_entries_.size() < func_by_id_.size(); changed = true) {
        Func* f = func_by_id_[native_entries_.size()];
        while (f->link) f = f->link;
        native_imports_.push_back(native_bound_.contains(f) ? native_var(f) : nullptr);
        native_entries_.push_back(!native_imports_.back() && native_callable(f) ? native_entry(f, i64(native_entries_.size())) : nullptr);
    }
    if (call && (changed || !native_edges_built_)) {
        native_edges_built_ = changed = true;
        SrcLoc loc{};
        use(call);
        Func* edges = runtime_func("__ftl_native_edges");
        if (edges->params.empty()) edges->params = edges->locals = {new_var(0, long_type)}, prog_.funcs.push_back(edges);
        Stmt *sw = mk_stmt(StmtKind::Switch, loc), *arms = mk_stmt(StmtKind::Block, loc);
        sw->expr = var_node(edges->params[0], long_type, loc);
        for (usize k = 0; k < native_entries_.size(); ++k) {
            if (!native_entries_[k]) continue;
            Stmt* cs = mk_stmt(StmtKind::Case, loc);
            cs->case_value = i64(k);
            sw->list().push_back(cs), arms->list().push_back(cs);
            Expr* c = mk(ExprKind::Call, void_type, loc);
            c->fn = native_entries_[k];
            c->args().push_back(cast(var_node(edges->params[0], long_type, loc), ptr(long_type)));
            arms->list().push_back(expr_stmt(c, loc));
            arms->list().push_back(mk_stmt(StmtKind::Return, loc));
        }
        sw->body = arms;
        edges->body = block_of({sw}, loc);
    }
    prog_.native_entries = native_entries_, prog_.native_imports = native_imports_;
    return changed;
}

}
}
