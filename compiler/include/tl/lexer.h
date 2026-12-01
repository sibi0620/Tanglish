#pragma once

#include "tl/diag.h"
#include "tl/keywords.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

enum class TokenKind : uint16_t {
    // End / error
    eof,
    error,

    // Keywords (kind == kw; Keyword field says which)
    kw,

    // Identifiers
    ident,

    // Literals
    int_lit,      // decimal / hex integer
    float_lit,    // floating point
    char_lit,     // 'x'
    soll_lit,     // "..."  -> soll (length-prefixed UTF-8, not NUL-terminated)
    c_soll_lit,   // c"..." -> c_soll (NUL-terminated C string)

    // Punctuation
    l_paren, r_paren, l_brace, r_brace, l_bracket, r_bracket,
    comma, colon, semi, dot, dotdot, arrow, fat_arrow, at_sign,
    dollar, question, hash, tilde,

    // Operators
    plus, minus, star, slash, percent, caret, amp, pipe, bang,
    eq, neq, lt, lte, gt, gte, eqeq, dand, dor,
    pluseq, minuseq, stareq, slasheq,
    dcolon,   // ::
};

struct Token {
    TokenKind kind = TokenKind::eof;
    Keyword kw = Keyword::SENTINEL;   // valid when kind == kw
    Span span;
    std::string_view text;            // raw source text (view into source buffer)
    std::string decoded;              // decoded literal value (strings/chars)

    // Literal values (filled for literal kinds)
    int64_t int_value = 0;
    double float_value = 0.0;
    char32_t char_value = 0;
};

class SourceBuffer {
public:
    explicit SourceBuffer(std::string contents, std::string name);

    const std::string& contents() const noexcept { return contents_; }
    const std::string& name() const noexcept { return name_; }
    char32_t decode_at(const char* p) const;   // decode one code point at p
    uint32_t next_offset(uint32_t offset) const; // advance past one code point
    uint32_t length() const noexcept { return static_cast<uint32_t>(len_); }

    // Line/column for a byte offset.
    Span location_of(uint32_t offset) const;

private:
    std::string contents_;
    std::string name_;
    size_t len_ = 0;  // logical length (contents_ has NUL padding for safe decode)
    std::vector<uint32_t> line_starts_;
};

class Lexer {
public:
    Lexer(Diagnostics& diags, SourceBuffer& src);

    Token next();
    Token peek() const { return current_; }

    SourceBuffer& source() { return src_; }
    Diagnostics& diags() { return diags_; }

    uint32_t pos() const noexcept { return pos_; }

private:
    Diagnostics& diags_;
    SourceBuffer& src_;
    uint32_t pos_ = 0;
    Token current_ = {TokenKind::eof};

    Token scan_token();
    void skip_ws_and_comments();
    Token scan_number(Span start, char32_t first);
    Token scan_string(Span start, bool c_string);
    Token scan_char(Span start);
    Token scan_ident_or_keyword(Span start, char32_t first);
    Token scan_op_or_punct(Span start, char32_t first);
    Token make(TokenKind k, Span start, uint32_t end_offset);
    Token error_tok(Span start, std::string msg);

    char32_t peek_cp() const;
    char32_t advance_cp();
};
