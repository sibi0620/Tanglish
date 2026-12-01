#pragma once

#include "tl/diag.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <memory>
#include <optional>

enum class PrimitiveKind : uint8_t {
    i8, i16, i32, i64, i128,
    u8, u16, u32, u64, u128,
    f32, f64,
    unmai,   // bool (source spelling: boolium)
    ezhuthu, // char
    soll,    // length-prefixed UTF-8 string
    c_soll,  // NUL-terminated C string
    veedi,   // void (source spelling: inmai)
};

enum class TypeKind : uint8_t {
    Primitive,
    Struct,
    Enum,
    Function,
    Pointer,
    Array,
    Slice,
    Tuple,
    Unit,
    Never,
    TypeParam, // generic parameter (M1)
};

// Base type. Derived kinds add payload fields; use as_struct()/as_enum() etc.
struct StructType;
struct EnumType;
struct FunctionType;

class Type {
public:
    TypeKind kind;
    std::string name;
    PrimitiveKind prim = PrimitiveKind::veedi;

    virtual ~Type() = default;

    StructType* as_struct();
    const StructType* as_struct() const;

    EnumType* as_enum();
    const EnumType* as_enum() const;

    FunctionType* as_function();
    const FunctionType* as_function() const;

    // Pointer / array / slice / tuple payload (only valid for those kinds)
    Type* ptr_elem = nullptr;
    uint64_t array_size = 0;
    std::vector<Type*> tuple_elems;
    std::vector<Type*> func_params;
    Type* func_ret = nullptr;
    bool func_variadic = false;

    std::string to_string() const;
};

struct StructType : public Type {
    std::vector<std::pair<std::string, Type*>> fields; // name, type
    std::unordered_map<std::string, uint32_t> field_index; // name -> index
    uint64_t size = 0;      // bytes (after layout)
    uint64_t align = 1;
};

struct EnumType : public Type {
    // variant name -> payload types (empty = unit variant)
    std::vector<std::pair<std::string, std::vector<Type*>>> variants;
    std::unordered_map<std::string, uint32_t> variant_index;
    uint64_t tag_size = 1;  // discriminant byte size
};

struct FunctionType : public Type {
    std::vector<Type*> params;
    Type* ret = nullptr;
    bool variadic = false;
};

inline StructType* Type::as_struct() { return kind == TypeKind::Struct ? static_cast<StructType*>(this) : nullptr; }
inline const StructType* Type::as_struct() const { return kind == TypeKind::Struct ? static_cast<const StructType*>(this) : nullptr; }
inline EnumType* Type::as_enum() { return kind == TypeKind::Enum ? static_cast<EnumType*>(this) : nullptr; }
inline const EnumType* Type::as_enum() const { return kind == TypeKind::Enum ? static_cast<const EnumType*>(this) : nullptr; }
inline FunctionType* Type::as_function() { return kind == TypeKind::Function ? static_cast<FunctionType*>(this) : nullptr; }
inline const FunctionType* Type::as_function() const { return kind == TypeKind::Function ? static_cast<const FunctionType*>(this) : nullptr; }

// A uniquely-owned type arena. All Types live here; pointers are stable.
class TypeArena {
public:
    Type* make_primitive(PrimitiveKind k);
    Type* make_struct(std::string name, std::vector<std::pair<std::string, Type*>> fields);
    Type* make_enum(std::string name,
                    std::vector<std::pair<std::string, std::vector<Type*>>> variants);
    Type* make_function(std::vector<Type*> params, Type* ret, bool variadic = false);
    Type* make_pointer(Type* elem);
    Type* make_array(Type* elem, uint64_t size);
    Type* make_slice(Type* elem);
    Type* make_tuple(std::vector<Type*> elems);
    Type* make_unit();
    Type* make_never();
    Type* make_type_param(std::string name);

    Type* find_named(std::string_view name) const;

private:
    std::vector<std::unique_ptr<Type>> storage_;
    std::unordered_map<std::string, Type*> named_;
};

// Primitive type info: LLVM type name, size in bytes, alignment.
struct PrimitiveInfo {
    const char* llvm_name;
    uint64_t size;
    uint64_t align;
    bool is_float;
    bool is_integer;
};

const PrimitiveInfo& primitive_info(PrimitiveKind k);

std::optional<uint64_t> type_size_of(Type* t);
std::optional<uint64_t> type_align_of(Type* t);
