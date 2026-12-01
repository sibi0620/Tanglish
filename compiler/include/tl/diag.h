#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <iosfwd>

// A source location: byte offset, line, column (1-based), and length.
struct Span {
    uint32_t offset = 0;
    uint32_t line = 1;
    uint32_t column = 1;
    uint32_t length = 0;
    // Owned (not a view): diagnostics outlive the SourceBuffer they came from.
    std::string file;
};

enum class DiagLevel : uint8_t {
    Note,
    Warning,
    Error,
    Fatal,
};

struct Diagnostic {
    DiagLevel level;
    Span span;
    std::string message;
    std::vector<std::pair<Span, std::string>> labels;  // secondary spans + notes
};

// Diagnostic sink: collect, then report to a stream. Returns true if any error
// (or fatal) was emitted.
class Diagnostics {
public:
    Diagnostics(std::string_view source_name);

    void note(Span sp, std::string msg);
    void warn(Span sp, std::string msg);
    void error(Span sp, std::string msg);
    [[noreturn]] void fatal(Span sp, std::string msg);

    template <typename... Args>
    void notef(Span sp, std::string fmt, Args&&... args);
    template <typename... Args>
    void warnf(Span sp, std::string fmt, Args&&... args);
    template <typename... Args>
    void errorf(Span sp, std::string fmt, Args&&... args);

    void add(Diagnostic d);

    bool had_error() const noexcept { return had_error_; }
    bool had_fatal() const noexcept { return had_fatal_; }
    size_t count() const noexcept { return diags_.size(); }

    // Emit all diagnostics to `out` with source line snippets.
    void report(std::ostream& out) const;

    const std::string& source_name() const noexcept { return source_name_; }
    const std::vector<Diagnostic>& diagnostics() const noexcept { return diags_; }

private:
    std::string source_name_;
    std::vector<Diagnostic> diags_;
    bool had_error_ = false;
    bool had_fatal_ = false;
};
