#include "tl/diag.h"

#include <iostream>
#include <string>

static const char* level_prefix(DiagLevel l) {
    switch (l) {
        case DiagLevel::Note: return "note";
        case DiagLevel::Warning: return "warning";
        case DiagLevel::Error: return "error";
        case DiagLevel::Fatal: return "fatal error";
    }
    return "error";
}

Diagnostics::Diagnostics(std::string_view source_name)
    : source_name_(source_name) {}

void Diagnostics::note(Span sp, std::string msg) {
    diags_.push_back({DiagLevel::Note, sp, std::move(msg), {}});
}
void Diagnostics::warn(Span sp, std::string msg) {
    diags_.push_back({DiagLevel::Warning, sp, std::move(msg), {}});
}
void Diagnostics::error(Span sp, std::string msg) {
    diags_.push_back({DiagLevel::Error, sp, std::move(msg), {}});
    had_error_ = true;
}
[[noreturn]] void Diagnostics::fatal(Span sp, std::string msg) {
    diags_.push_back({DiagLevel::Fatal, sp, std::move(msg), {}});
    had_fatal_ = true;
    had_error_ = true;
    report(std::cerr);
    std::exit(1);
}

void Diagnostics::add(Diagnostic d) {
    diags_.push_back(std::move(d));
    if (diags_.back().level == DiagLevel::Error ||
        diags_.back().level == DiagLevel::Fatal) {
        had_error_ = true;
        if (diags_.back().level == DiagLevel::Fatal) had_fatal_ = true;
    }
}

void Diagnostics::report(std::ostream& out) const {
    for (const auto& d : diags_) {
        out << d.span.file << ":" << d.span.line << ":" << d.span.column
            << ": " << level_prefix(d.level) << ": " << d.message << "\n";
        for (auto& [lab, labmsg] : d.labels) {
            out << "     --> " << lab.file << ":" << lab.line << ":" << lab.column
                << ": " << labmsg << "\n";
        }
    }
}
