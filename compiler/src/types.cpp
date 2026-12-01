#include "tl/types.h"

#include <cstring>

namespace {

const PrimitiveInfo kPrimInfo[] = {
    // llvm_name, size, align, is_float, is_integer
    {"i8",   1, 1, false, true},   // i8
    {"i16",  2, 2, false, true},   // i16
    {"i32",  4, 4, false, true},   // i32
    {"i64",  8, 8, false, true},   // i64
    {"i128",16,16, false, true},   // i128
    {"i8",   1, 1, false, true},   // u8
    {"i16",  2, 2, false, true},   // u16
    {"i32",  4, 4, false, true},   // u32
    {"i64",  8, 8, false, true},   // u64
    {"i128",16,16, false, true},   // u128
    {"float",4,4, true, false},    // f32
    {"double",8,8, true, false},   // f64
    {"i1",   1, 1, false, true},   // unmai (bool)
    {"i8",   1, 1, false, true},   // ezhuthu (char)
    {"i8*",  8, 8, false, true},   // soll (ptr to bytes)
    {"i8*",  8, 8, false, true},   // c_soll
    {"void", 0, 1, false, false},  // veedi
};

}  // namespace

const PrimitiveInfo& primitive_info(PrimitiveKind k) {
    return kPrimInfo[static_cast<size_t>(k)];
}

// ==== TypeArena ===========================================================

Type* TypeArena::make_primitive(PrimitiveKind k) {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Primitive;
    t->prim = k;
    t->name = primitive_info(k).llvm_name;
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_struct(std::string name,
                             std::vector<std::pair<std::string, Type*>> fields) {
    auto st = std::make_unique<StructType>();
    st->kind = TypeKind::Struct;
    st->name = std::move(name);
    st->fields = std::move(fields);
    for (size_t i = 0; i < st->fields.size(); ++i) {
        st->field_index[st->fields[i].first] = static_cast<uint32_t>(i);
    }
    Type* raw = st.get();
    storage_.push_back(std::move(st));
    named_[raw->name] = raw;
    return raw;
}

Type* TypeArena::make_enum(std::string name,
                           std::vector<std::pair<std::string, std::vector<Type*>>> variants) {
    auto et = std::make_unique<EnumType>();
    et->kind = TypeKind::Enum;
    et->name = std::move(name);
    et->variants = std::move(variants);
    for (size_t i = 0; i < et->variants.size(); ++i) {
        et->variant_index[et->variants[i].first] = static_cast<uint32_t>(i);
    }
    Type* raw = et.get();
    storage_.push_back(std::move(et));
    named_[raw->name] = raw;
    return raw;
}

Type* TypeArena::make_function(std::vector<Type*> params, Type* ret, bool variadic) {
    auto ft = std::make_unique<FunctionType>();
    ft->kind = TypeKind::Function;
    ft->params = std::move(params);
    ft->ret = ret;
    ft->variadic = variadic;
    ft->name = "fn";
    Type* raw = ft.get();
    storage_.push_back(std::move(ft));
    return raw;
}

Type* TypeArena::make_pointer(Type* elem) {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Pointer;
    t->ptr_elem = elem;
    t->name = elem->name + "*";
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_array(Type* elem, uint64_t size) {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Array;
    t->ptr_elem = elem;
    t->array_size = size;
    t->name = "[" + elem->name + ";" + std::to_string(size) + "]";
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_slice(Type* elem) {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Slice;
    t->ptr_elem = elem;
    t->name = "[]" + elem->name;
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_tuple(std::vector<Type*> elems) {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Tuple;
    t->tuple_elems = std::move(elems);
    std::string n = "(";
    for (size_t i = 0; i < t->tuple_elems.size(); ++i) {
        if (i) n += ", ";
        n += t->tuple_elems[i]->name;
    }
    n += ")";
    t->name = n;
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_unit() {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Unit;
    t->name = "()";
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_never() {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::Never;
    t->name = "!";
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::make_type_param(std::string name) {
    auto t = std::make_unique<Type>();
    t->kind = TypeKind::TypeParam;
    t->name = std::move(name);
    Type* raw = t.get();
    storage_.push_back(std::move(t));
    return raw;
}

Type* TypeArena::find_named(std::string_view name) const {
    auto it = named_.find(std::string(name));
    return it == named_.end() ? nullptr : it->second;
}

std::string Type::to_string() const { return name; }

std::optional<uint64_t> type_size_of(Type* t) {
    switch (t->kind) {
        case TypeKind::Primitive:
            return primitive_info(t->prim).size;
        case TypeKind::Pointer: return uint64_t(8);
        case TypeKind::Slice: return uint64_t(16); // {ptr, len}
        case TypeKind::Unit: return uint64_t(0);
        case TypeKind::Never: return uint64_t(0);
        case TypeKind::Struct: {
            if (auto s = t->as_struct()) return s->size;
            return std::nullopt;
        }
        default: return std::nullopt;
    }
}

std::optional<uint64_t> type_align_of(Type* t) {
    switch (t->kind) {
        case TypeKind::Primitive:
            return primitive_info(t->prim).align;
        case TypeKind::Pointer: return uint64_t(8);
        case TypeKind::Slice: return uint64_t(8);
        case TypeKind::Unit: return uint64_t(1);
        case TypeKind::Never: return uint64_t(1);
        case TypeKind::Struct: {
            if (auto s = t->as_struct()) return s->align;
            return std::nullopt;
        }
        default: return std::nullopt;
    }
}
