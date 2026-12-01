#include "tl/lexer.h"

#include <cctype>
#include <string>
#include <cstdlib>

// ==== UTF-8 & identifier helpers (file-local) =============================

namespace {

char32_t decode_utf8(const char*& p) {
    const unsigned char* up = reinterpret_cast<const unsigned char*>(p);
    char32_t cp = 0;
    unsigned char lead = up[0];
    if (lead < 0x80) { cp = lead; p += 1; return cp; }
    if ((lead & 0xE0) == 0xC0) {
        cp = (lead & 0x1F) << 6 | (up[1] & 0x3F); p += 2; return cp;
    }
    if ((lead & 0xF0) == 0xE0) {
        cp = (lead & 0x0F) << 12 | (up[1] & 0x3F) << 6 | (up[2] & 0x3F);
        p += 3; return cp;
    }
    if ((lead & 0xF8) == 0xF0) {
        cp = (lead & 0x07) << 18 | (up[1] & 0x3F) << 12 |
             (up[2] & 0x3F) << 6 | (up[3] & 0x3F);
        p += 4; return cp;
    }
    cp = 0xFFFD; p += 1; return cp;
}

int utf8_seq_len(unsigned char lead) {
    if (lead < 0x80) return 1;
    if ((lead & 0xE0) == 0xC0) return 2;
    if ((lead & 0xF0) == 0xE0) return 3;
    if ((lead & 0xF8) == 0xF0) return 4;
    return 1;
}

void advance_utf8(const char*& p) { decode_utf8(p); }

bool is_id_start(char32_t cp) {
    if (cp == '_') return true;
    if (cp >= 'a' && cp <= 'z') return true;
    if (cp >= 'A' && cp <= 'Z') return true;
    if (cp >= 0x0080) {
        return (cp >= 0x0B80 && cp <= 0x0BFF) ||   // Tamil
               (cp >= 0x00C0 && cp <= 0x00FF) ||   // Latin-1 supplement
               (cp >= 0x0100 && cp <= 0x024F) ||   // Latin extended
               (cp >= 0x0E00 && cp <= 0x0E7F) ||   // Thai
               (cp >= 0x4E00 && cp <= 0x9FFF) ||   // CJK
               (cp >= 0xAC00 && cp <= 0xD7AF);     // Hangul
    }
    return false;
}

bool is_id_continue(char32_t cp) {
    if (is_id_start(cp)) return true;
    if (cp >= '0' && cp <= '9') return true;
    return false;
}

bool is_dec(char32_t cp) { return cp >= '0' && cp <= '9'; }
bool is_hex(char32_t cp) {
    return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'f') ||
           (cp >= 'A' && cp <= 'F');
}
int hex_val(char32_t cp) {
    if (cp >= '0' && cp <= '9') return cp - '0';
    if (cp >= 'a' && cp <= 'f') return cp - 'a' + 10;
    return cp - 'A' + 10;
}

}  // namespace

// ==== SourceBuffer ========================================================

SourceBuffer::SourceBuffer(std::string contents, std::string name)
    : contents_(std::move(contents)), name_(std::move(name)) {
    len_ = contents_.size();
    // Pad with NUL bytes so decode_utf8() can safely read up to 3 bytes past a
    // truncated multi-byte sequence at end-of-file (avoids out-of-bounds reads).
    contents_.append(4, '\0');
    line_starts_.push_back(0);
    for (size_t i = 0; i < len_; ++i) {
        if (contents_[i] == '\n') {
            line_starts_.push_back(static_cast<uint32_t>(i + 1));
        }
    }
}

char32_t SourceBuffer::decode_at(const char* p) const {
    const char* q = p;
    return decode_utf8(q);
}

uint32_t SourceBuffer::next_offset(uint32_t offset) const {
    const char* p = contents_.data() + offset;
    decode_utf8(p);
    return static_cast<uint32_t>(p - contents_.data());
}

Span SourceBuffer::location_of(uint32_t offset) const {
    Span s;
    s.offset = offset;
    s.file = name_;
    uint32_t line = 0;
    size_t lo = 0, hi = line_starts_.size();
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (line_starts_[mid] <= offset) {
            line = static_cast<uint32_t>(mid);
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    s.line = line + 1;
    s.column = offset - line_starts_[line] + 1;
    return s;
}

// ==== Lexer ===============================================================

Lexer::Lexer(Diagnostics& diags, SourceBuffer& src)
    : diags_(diags), src_(src) {}

Token Lexer::next() {
    current_ = scan_token();
    return current_;
}

Token Lexer::scan_token() {
    skip_ws_and_comments();

    Span start = src_.location_of(pos_);
    if (pos_ >= src_.length()) {
        return make(TokenKind::eof, start, pos_);
    }

    char32_t cp = peek_cp();

    // c"..." C-string literal. Must be checked before identifier scanning so
    // that `c"..."` is not lexed as the identifier `c` followed by a string.
    if (cp == 'c') {
        const char* q = src_.contents().data() + pos_;
        advance_utf8(q); // past 'c'
        if (src_.decode_at(q) == '"') {
            pos_ = static_cast<uint32_t>(q - src_.contents().data());
            return scan_string(start, true);
        }
    }

    // Identifier / keyword
    if (is_id_start(cp)) {
        return scan_ident_or_keyword(start, cp);
    }

    // Number
    if (is_dec(cp)) {
        return scan_number(start, cp);
    }

    // String / char
    if (cp == '"') {
        return scan_string(start, false);
    }
    if (cp == '\'') {
        return scan_char(start);
    }

    return scan_op_or_punct(start, cp);
}

void Lexer::skip_ws_and_comments() {
    while (pos_ < src_.length()) {
        char32_t cp = peek_cp();
        switch (cp) {
            case ' ': case '\t': case '\r': case '\n':
                advance_cp();
                continue;
            case '/': {
                const char* q = src_.contents().data() + pos_;
                advance_utf8(q); // past '/'
                char32_t nxt = src_.decode_at(q);
                if (nxt == '/') {
                    // line comment: consume through newline (keep newline)
                    while (pos_ < src_.length()) {
                        char32_t c2 = peek_cp();
                        if (c2 == '\n') { advance_cp(); break; }
                        advance_cp();
                    }
                    continue;
                }
                if (nxt == '*') {
                    // block comment /* ... */, nestable
                    advance_cp(); // '/'
                    advance_cp(); // '*'
                    int depth = 1;
                    while (pos_ < src_.length() && depth > 0) {
                        char32_t c2 = peek_cp();
                        if (c2 == '/') {
                            const char* r = src_.contents().data() + pos_;
                            advance_utf8(r);
                            if (src_.decode_at(r) == '*') {
                                depth++;
                                advance_cp();
                                advance_cp();
                                continue;
                            }
                        }
                        if (c2 == '*') {
                            const char* r = src_.contents().data() + pos_;
                            advance_utf8(r);
                            if (src_.decode_at(r) == '/') {
                                depth--;
                                advance_cp();
                                advance_cp();
                                continue;
                            }
                        }
                        advance_cp();
                    }
                    if (depth > 0) {
                        diags_.error(src_.location_of(pos_),
                                     "unterminated block comment");
                    }
                    continue;
                }
                break; // plain '/' operator
            }
            default:
                return; // not whitespace or comment
        }
    }
}

char32_t Lexer::peek_cp() const {
    if (pos_ >= src_.length()) return 0;
    return src_.decode_at(src_.contents().data() + pos_);
}

char32_t Lexer::advance_cp() {
    char32_t cp = peek_cp();
    pos_ = src_.next_offset(pos_);
    return cp;
}

Token Lexer::make(TokenKind k, Span start, uint32_t end_offset) {
    Token t;
    t.kind = k;
    t.span = start;
    t.span.length = end_offset - start.offset;
    t.text = std::string_view(src_.contents().data() + start.offset,
                              t.span.length);
    return t;
}

Token Lexer::error_tok(Span start, std::string msg) {
    diags_.error(start, std::move(msg));
    return make(TokenKind::error, start, start.offset + 1);
}

// ---- identifiers / keywords ----------------------------------------------

Token Lexer::scan_ident_or_keyword(Span start, char32_t /*first*/) {
    pos_ = start.offset;
    advance_cp(); // consume first
    while (pos_ < src_.length()) {
        char32_t cp = peek_cp();
        if (!is_id_continue(cp)) break;
        advance_cp();
    }
    uint32_t end = pos_;
    std::string_view spelling(src_.contents().data() + start.offset,
                              end - start.offset);

    Token t;
    if (auto kw = lookup_keyword(spelling)) {
        t.kind = TokenKind::kw;
        t.kw = *kw;
    } else {
        t.kind = TokenKind::ident;
    }
    t.span = start;
    t.span.length = end - start.offset;
    t.text = spelling;
    return t;
}

// ---- numbers -------------------------------------------------------------

Token Lexer::scan_number(Span start, char32_t first) {
    pos_ = start.offset;
    advance_cp(); // consume first digit

    bool is_hex_num = false;
    if (first == '0' && pos_ < src_.length()) {
        char32_t n = peek_cp();
        if (n == 'x' || n == 'X') {
            is_hex_num = true;
            advance_cp();
        }
    }

    int64_t int_value = 0;
    // Seed the accumulator with the first digit (already consumed above);
    // otherwise "42" would be read as 2 and "1" as 0.
    uint64_t acc = is_hex_num ? 0u : static_cast<uint64_t>(first - '0');
    bool is_float = false;

    while (pos_ < src_.length()) {
        char32_t c = peek_cp();
        if (c == '.') {
            // float only if '.' followed by a digit
            const char* q = src_.contents().data() + pos_;
            advance_utf8(q); // past '.'
            if (is_dec(src_.decode_at(q))) {
                is_float = true;
                advance_cp(); // consume '.'
                while (pos_ < src_.length()) {
                    char32_t fc = peek_cp();
                    if ((is_hex_num ? is_hex(fc) : is_dec(fc))) {
                        advance_cp();
                    } else {
                        break;
                    }
                }
                break;
            }
            break; // '.' not a decimal point
        }
        if ((is_hex_num ? is_hex(c) : is_dec(c))) {
            if (!is_float) {
                // Accumulate in unsigned to avoid signed-overflow UB on large
                // literals, then reinterpret as two's complement.
                acc = is_hex_num ? acc * 16u + static_cast<uint64_t>(hex_val(c))
                                 : acc * 10u + static_cast<uint64_t>(c - '0');
            }
            advance_cp();
        } else {
            break;
        }
    }
    int_value = static_cast<int64_t>(acc);

    uint32_t end = pos_;
    std::string_view text(src_.contents().data() + start.offset,
                          end - start.offset);
    Token t;
    t.span = start;
    t.span.length = end - start.offset;
    t.text = text;
    if (is_float) {
        t.kind = TokenKind::float_lit;
        try { t.float_value = std::stod(std::string(text)); }
        catch (...) { t.float_value = 0.0; }
    } else {
        t.kind = TokenKind::int_lit;
        t.int_value = int_value;
    }
    return t;
}

// ---- char literal --------------------------------------------------------

Token Lexer::scan_char(Span start) {
    advance_cp(); // consume opening '
    char32_t cp = advance_cp(); // the char (or backslash)
    if (cp == '\\') {
        cp = advance_cp();
        switch (cp) {
            case 'n': cp = '\n'; break;
            case 't': cp = '\t'; break;
            case 'r': cp = '\r'; break;
            case '0': cp = '\0'; break;
            case '\\': cp = '\\'; break;
            case '\'': cp = '\''; break;
            case '"': cp = '"'; break;
            default: break; // keep as-is
        }
    }
    if (peek_cp() == '\'') advance_cp(); // closing '
    else diags_.error(src_.location_of(start.offset), "unterminated char literal");
    uint32_t end = pos_;
    std::string_view text(src_.contents().data() + start.offset,
                          end - start.offset);
    Token t = make(TokenKind::char_lit, start, end);
    t.char_value = cp;
    t.text = text;
    {
        char tmp[8];
        int n = 0;
        char32_t v = cp;
        if (v < 0x80) { tmp[n++] = static_cast<char>(v); }
        else if (v < 0x800) {
            tmp[n++] = static_cast<char>(0xC0 | (v >> 6));
            tmp[n++] = static_cast<char>(0x80 | (v & 0x3F));
        } else if (v < 0x10000) {
            tmp[n++] = static_cast<char>(0xE0 | (v >> 12));
            tmp[n++] = static_cast<char>(0x80 | ((v >> 6) & 0x3F));
            tmp[n++] = static_cast<char>(0x80 | (v & 0x3F));
        } else {
            tmp[n++] = static_cast<char>(0xF0 | (v >> 18));
            tmp[n++] = static_cast<char>(0x80 | ((v >> 12) & 0x3F));
            tmp[n++] = static_cast<char>(0x80 | ((v >> 6) & 0x3F));
            tmp[n++] = static_cast<char>(0x80 | (v & 0x3F));
        }
        t.decoded.append(tmp, static_cast<size_t>(n));
    }
    return t;
}

// ---- string literal ------------------------------------------------------

Token Lexer::scan_string(Span start, bool c_string) {
    advance_cp(); // consume opening "
    std::string buf;
    bool terminated = false;
    while (pos_ < src_.length()) {
        char32_t cp = advance_cp();
        if (cp == '"') { terminated = true; break; }
        if (cp == '\\') {
            char32_t esc = advance_cp();
            switch (esc) {
                case 'n': buf.push_back('\n'); break;
                case 't': buf.push_back('\t'); break;
                case 'r': buf.push_back('\r'); break;
                case '0': buf.push_back('\0'); break;
                case '\\': buf.push_back('\\'); break;
                case '\'': buf.push_back('\''); break;
                case '"': buf.push_back('"'); break;
                default: buf.push_back(static_cast<char>(esc & 0xFF)); break;
            }
        } else {
            char tmp[8];
            int n = 0;
            char32_t v = cp;
            if (v < 0x80) { tmp[n++] = static_cast<char>(v); }
            else if (v < 0x800) {
                tmp[n++] = static_cast<char>(0xC0 | (v >> 6));
                tmp[n++] = static_cast<char>(0x80 | (v & 0x3F));
            } else if (v < 0x10000) {
                tmp[n++] = static_cast<char>(0xE0 | (v >> 12));
                tmp[n++] = static_cast<char>(0x80 | ((v >> 6) & 0x3F));
                tmp[n++] = static_cast<char>(0x80 | (v & 0x3F));
            } else {
                tmp[n++] = static_cast<char>(0xF0 | (v >> 18));
                tmp[n++] = static_cast<char>(0x80 | ((v >> 12) & 0x3F));
                tmp[n++] = static_cast<char>(0x80 | ((v >> 6) & 0x3F));
                tmp[n++] = static_cast<char>(0x80 | (v & 0x3F));
            }
            buf.append(tmp, static_cast<size_t>(n));
        }
    }
    if (!terminated) {
        diags_.error(src_.location_of(start.offset), "unterminated string literal");
    }
    uint32_t end = pos_;
    std::string_view text(src_.contents().data() + start.offset,
                          end - start.offset);
    Token t;
    t.kind = c_string ? TokenKind::c_soll_lit : TokenKind::soll_lit;
    t.span = start;
    t.span.length = end - start.offset;
    t.text = text;
    t.decoded = std::move(buf);
    return t;
}

// ---- operators / punctuation ---------------------------------------------

Token Lexer::scan_op_or_punct(Span start, char32_t first) {
    pos_ = start.offset;
    advance_cp(); // consume first

    char32_t second = peek_cp();
    auto try_two = [&](char32_t c2, TokenKind two_kind) -> bool {
        if (second == c2) { advance_cp(); return true; }
        return false;
    };

    TokenKind kind = TokenKind::error;
    switch (first) {
        case '(': kind = TokenKind::l_paren; break;
        case ')': kind = TokenKind::r_paren; break;
        case '{': kind = TokenKind::l_brace; break;
        case '}': kind = TokenKind::r_brace; break;
        case '[': kind = TokenKind::l_bracket; break;
        case ']': kind = TokenKind::r_bracket; break;
        case ',': kind = TokenKind::comma; break;
        case ':': kind = try_two(':', TokenKind::dcolon) ? TokenKind::dcolon : TokenKind::colon; break;
        case ';': kind = TokenKind::semi; break;
        case '.': {
            const char* q = src_.contents().data() + pos_;
            advance_utf8(q);
            kind = (src_.decode_at(q) == '.') ? TokenKind::dotdot : TokenKind::dot;
            if (kind == TokenKind::dotdot) advance_cp();
            break;
        }
        case '+': kind = try_two('=', TokenKind::pluseq) ? TokenKind::pluseq : TokenKind::plus; break;
        case '-': {
            if (try_two('>', TokenKind::arrow)) kind = TokenKind::arrow;
            else if (try_two('=', TokenKind::minuseq)) kind = TokenKind::minuseq;
            else kind = TokenKind::minus;
            break;
        }
        case '*': kind = try_two('=', TokenKind::stareq) ? TokenKind::stareq : TokenKind::star; break;
        case '/': kind = try_two('=', TokenKind::slasheq) ? TokenKind::slasheq : TokenKind::slash; break;
        case '%': kind = TokenKind::percent; break;
        case '^': kind = TokenKind::caret; break;
        case '&': kind = try_two('&', TokenKind::dand) ? TokenKind::dand : TokenKind::amp; break;
        case '|': kind = try_two('|', TokenKind::dor) ? TokenKind::dor : TokenKind::pipe; break;
        case '!': kind = try_two('=', TokenKind::neq) ? TokenKind::neq : TokenKind::bang; break;
        case '=': kind = try_two('=', TokenKind::eqeq) ? TokenKind::eqeq : TokenKind::eq; break;
        case '<': kind = try_two('=', TokenKind::lte) ? TokenKind::lte : TokenKind::lt; break;
        case '>': kind = try_two('=', TokenKind::gte) ? TokenKind::gte : TokenKind::gt; break;
        case '@': kind = TokenKind::at_sign; break;
        case '$': kind = TokenKind::dollar; break;
        case '?': kind = TokenKind::question; break;
        case '#': kind = TokenKind::hash; break;
        case '~': kind = TokenKind::tilde; break;
        default:
            diags_.error(start, "unexpected character");
            kind = TokenKind::error;
            break;
    }
    uint32_t end = pos_;
    std::string_view text(src_.contents().data() + start.offset,
                          end - start.offset);
    Token t = make(kind, start, end);
    t.text = text;
    return t;
}
