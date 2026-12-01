#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <optional>

// Canonical token kind for every Tanglish keyword. Both the romanized form
// and the Tamil-script form map to the same kind so the parser only ever sees
// one spelling per construct.
enum class Keyword : uint16_t {
    // Control flow
    enil,          // if        எனில்
    illayenil,     // else      இல்லையெனில்
    sutru,         // loop      சுற்று
    niruthu,       // break     நிருத்து
    thodar,        // continue  தொடர்
    thirumbu,      // return    திரும்பு
    poruthu,       // match     பொருள் (placeholder: pattern match)

    // Declarations
    seyal,         // fn        செயல்
    edu,           // let       ఎదు
    maari,         // mut       மாறி
    maradha,       // const/immutable  மரதை
    kattamaippu,   // struct    கட்டமைப்பு
    vargam,        // class     வகம்
    oppantham,     // trait     ஒப்பந்தம்
    pattiyal,      // enum/arrayபட்டியல்

    // Modules / visibility
    puguthu,       // import    புகுத்து
    veliyidu,      // export    வெளியிடு
    pothu,         // public    பொது
    thani,         // private   தனி

    // Safety / linking
    veli,          // extern    வெளி
    pinbu,         // defer     பிறகு
    apayam,        // unsafe    அபாயம்

    // Booleans
    aam,           // true      ஆம்
    illai,         // false     இல்லை

    SENTINEL,
};

// Look up a keyword by its UTF-8 spelling (NFC normalized by the caller).
// Returns nullopt if not a keyword.
std::optional<Keyword> lookup_keyword(std::string_view spelling);

// Return the canonical romanized spelling for a keyword.
std::string_view keyword_spelling(Keyword k);

// Return the Tamil-script spelling for a keyword.
std::string_view keyword_tamil(Keyword k);
