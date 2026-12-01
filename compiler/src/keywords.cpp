#include "tl/keywords.h"

#include <string_view>

namespace {

struct KeywordEntry {
    Keyword kind;
    std::string_view romanized;
    std::string_view tamil;
};

// Every keyword defined once: romanized + Tamil-script alias. The lexer maps
// both spellings to the same Keyword kind.
constexpr KeywordEntry kTable[] = {
    {Keyword::enil,       "enil",        "எனில்"},
    {Keyword::illayenil,  "illayenil",   "இல்லையெனில்"},
    {Keyword::sutru,      "sutru",       "சுற்று"},
    {Keyword::niruthu,    "niruthu",     "நிருத்து"},
    {Keyword::thodar,     "thodar",      "தொடர்"},
    {Keyword::thirumbu,   "thirumbu",    "திரும்பு"},
    {Keyword::poruthu,    "poruthu",     "பொருந்து"},

    {Keyword::seyal,      "seyal",       "செயல்"},
    {Keyword::edu,        "edu",         "எடு"},
    {Keyword::maari,      "maari",       "மாறி"},
    {Keyword::maradha,    "maradha",     "மரதை"},
    {Keyword::kattamaippu,"kattamaippu", "கட்டமைப்பு"},
    {Keyword::vargam,     "vargam",      "வகம்"},
    {Keyword::oppantham,  "oppantham",   "ஒப்பந்தம்"},
    {Keyword::pattiyal,   "pattiyal",    "பட்டியல்"},

    {Keyword::puguthu,    "puguthu",     "புகுத்து"},
    {Keyword::veliyidu,   "veliyidu",    "வெளியிடு"},
    {Keyword::pothu,      "pothu",       "பொது"},
    {Keyword::thani,      "thani",       "தனி"},

    {Keyword::veli,       "veli",        "வெளி"},
    {Keyword::pinbu,      "pinbu",       "பிறகு"},
    {Keyword::apayam,     "apayam",      "அபாயம்"},

    {Keyword::aam,        "aam",         "ஆம்"},
    {Keyword::illai,      "illai",       "இல்லை"},
};

}  // namespace

std::optional<Keyword> lookup_keyword(std::string_view spelling) {
    for (const auto& e : kTable) {
        if (spelling == e.romanized || spelling == e.tamil) {
            return e.kind;
        }
    }
    return std::nullopt;
}

std::string_view keyword_spelling(Keyword k) {
    for (const auto& e : kTable) {
        if (e.kind == k) return e.romanized;
    }
    return "";
}

std::string_view keyword_tamil(Keyword k) {
    for (const auto& e : kTable) {
        if (e.kind == k) return e.tamil;
    }
    return "";
}
