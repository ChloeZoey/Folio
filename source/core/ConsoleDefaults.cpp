#include "core/ConsoleDefaults.hpp"

namespace consoledefaults {
namespace {

// Nintendo's country codes (as listed on 3dbrew, "Country Code List"), with
// how each writes the time and dates and its currency. Countries left out
// fall back to their region below. Symbols Folio's font lacks (won, ruble,
// lira) are left as "$", Folio's old default: Expenses lets you type any.
struct Country {
    int code;
    const char* name;
    bool use24h;
    bool dayFirst;
    const char* currency;
};

const char* const kEuro = "\u20AC";
const char* const kPound = "\u00A3";
const char* const kYen = "\u00A5";

const Country kCountries[] = {
    {1, "Japan", true, false, kYen},
    // The Americas
    {10, "Argentina", true, true, "$"},
    {16, "Brazil", true, true, "R$"},
    {18, "Canada", false, false, "$"},
    {20, "Chile", true, true, "$"},
    {21, "Colombia", false, true, "$"},
    {27, "French Guiana", true, true, kEuro},
    {29, "Guadeloupe", true, true, kEuro},
    {35, "Martinique", true, true, kEuro},
    {36, "Mexico", false, true, "$"},
    {42, "Peru", false, true, "S/"},
    {49, "United States", false, false, "$"},
    {50, "Uruguay", true, true, "$"},
    {51, "US Virgin Islands", false, false, "$"},
    // Europe, Africa, Oceania
    {65, "Australia", false, true, "$"},
    {66, "Austria", true, true, kEuro},
    {67, "Belgium", true, true, kEuro},
    {71, "Croatia", true, true, kEuro},
    {72, "Cyprus", true, true, kEuro},
    {73, "Czech Republic", true, true, "K\u010D"},
    {74, "Denmark", true, true, "kr"},
    {75, "Estonia", true, true, kEuro},
    {76, "Finland", true, true, kEuro},
    {77, "France", true, true, kEuro},
    {78, "Germany", true, true, kEuro},
    {79, "Greece", true, true, kEuro},
    {80, "Hungary", true, true, "Ft"},
    {81, "Iceland", true, true, "kr"},
    {82, "Ireland", true, true, kEuro},
    {83, "Italy", true, true, kEuro},
    {84, "Latvia", true, true, kEuro},
    {86, "Liechtenstein", true, true, "CHF"},
    {87, "Lithuania", true, true, kEuro},
    {88, "Luxembourg", true, true, kEuro},
    {90, "Malta", true, true, kEuro},
    {91, "Montenegro", true, true, kEuro},
    {94, "Netherlands", true, true, kEuro},
    {95, "New Zealand", false, true, "$"},
    {96, "Norway", true, true, "kr"},
    {97, "Poland", true, true, "z\u0142"},
    {98, "Portugal", true, true, kEuro},
    {100, "Russia", true, true, "$"},
    {102, "Slovakia", true, true, kEuro},
    {103, "Slovenia", true, true, kEuro},
    {104, "South Africa", true, true, "R"},
    {105, "Spain", true, true, kEuro},
    {107, "Sweden", true, true, "kr"},
    {108, "Switzerland", true, true, "CHF"},
    {109, "Turkey", true, true, "$"},
    {110, "United Kingdom", true, true, kPound},
    // Asia
    {128, "Taiwan", false, false, "NT$"},
    {136, "South Korea", false, false, "$"},
    {144, "Hong Kong", false, true, "HK$"},
    {153, "Singapore", false, true, "S$"},
    {155, "Philippines", false, false, "$"},
    {156, "Malaysia", false, true, "RM"},
    {160, "China", true, false, kYen},
    {169, "India", false, true, "Rs"},
};

const Country* find(int code)
{
    for (const Country& c : kCountries)
        if (c.code == code) return &c;
    return nullptr;
}

} // namespace

Defaults pick(const Console& con)
{
    Defaults d;
    if (const Country* c = find(con.country)) {
        d.use24h = c->use24h;
        d.dayFirst = c->dayFirst;
        d.currency = c->currency;
        return d;
    }
    switch (con.region) {
    case 0: d = {true, false, kYen}; break;      // Japan
    case 1: d = {false, false, "$"}; break;      // the Americas
    case 2:                                      // Europe (and more)
        d = {true, true, kEuro};
        if (con.language == 1) d.currency = kPound;               // English: most likely the UK
        else if (con.language == 10) d.currency = "$";            // Russian: no symbol of our own
        break;
    case 3: d = {false, true, "$"}; break;       // Australia, New Zealand
    case 4: d = {true, false, kYen}; break;      // China
    case 5: d = {false, false, "$"}; break;      // Korea
    case 6: d = {false, false, "NT$"}; break;    // Taiwan
    default:
        // No region either: the language alone. English stays as Folio
        // always was (12-hour, "Dec 16", $).
        if (con.language == 0) d = {true, false, kYen};
        else if (con.language >= 2 && con.language <= 5) d = {true, true, kEuro};
        else if (con.language == 8 || con.language == 9) d = {true, true, kEuro};
        break;
    }
    return d;
}

const char* countryName(int country)
{
    const Country* c = find(country);
    return c ? c->name : "";
}

} // namespace consoledefaults
