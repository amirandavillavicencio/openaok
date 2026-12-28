#include "Text.h"

#include "core/Strings.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace Rendering::Text {

namespace {

// The font table's first string, and how many strings each entry takes.
constexpr int kTableFirstString = 110;
constexpr int kStringsPerFont = 3;

bool VdmxMetrics(FT_Face face, int ppem, int& ascent, int& descent);

// GDI's MulDiv(points, 96, 72): rounds half away from zero.
int PixelsForPoints(int points) { return (points * 96 + 36) / 72; }

std::string Lower(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return out;
}

std::string Trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

// Canonical AoE2 font table matching LANGUAGE.DLL strings 110..211, used as
// defaults if any localized LANGUAGE.DLL slot is empty or malformed.
struct DefaultFontSpec {
    const char* family;
    int points;
    bool bold;
    bool italic;
};
constexpr DefaultFontSpec kDefaultFonts[kFontCount] = {
    {"Lucida Blackletter", 14, false, false}, // 0  kBlackletter14
    {"Lucida Blackletter", 21, true, false},  // 1  kBlackletter21B
    {"Lucida Blackletter", 12, true, false},  // 2  kBlackletter12B
    {"Georgia", 9, true, false},              // 3  kGeorgia9B
    {"Georgia", 8, true, false},              // 4  kGeorgia8B
    {"Georgia", 9, false, false},             // 5  kGeorgia9
    {"Georgia", 9, true, false},              // 6  kGeorgia9B_2
    {"Arial", 8, false, false},               // 7  kArial8
    {"Lucida Blackletter", 38, true, false},  // 8  kBlackletter38B
    {"Lucida Blackletter", 28, true, false},  // 9  kBlackletter28B
    {"Arial Narrow", 9, false, false},        // 10 kArialNarrow9
    {"Arial", 9, false, false},               // 11 kArial9
    {"Lucida Blackletter", 12, false, false}, // 12 kBlackletter12
    {"Lucida Blackletter", 12, true, false},  // 13 kBlackletter12B_2
    {"Viner Hand ITC", 16, false, false},     // 14 kViner16
    {"Georgia", 9, true, false},              // 15 kGeorgia9B_3
    {"Georgia", 9, false, true},              // 16 kGeorgia9I
    {"Georgia", 9, true, true},               // 17 kGeorgia9BI
    {"Lucida Calligraphy", 14, false, false}, // 18 kCalligraphy14
    {"Poor Richard", 14, false, false},       // 19 kPoorRichard14
    {"Georgia", 10, true, false},             // 20 kGeorgia10B
    {"Lucida Bright", 12, true, true},        // 21 kBright12BI
    {"Lucida Blackletter", 14, true, false},  // 22 kBlackletter14B
    {"Lucida Blackletter", 12, true, false},  // 23 kBlackletter12B_3
    {"Georgia", 11, false, false},            // 24 kGeorgia11
    {"Lucida Blackletter", 12, true, false},  // 25 kBlackletter12B_4
    {"Georgia", 10, true, false},             // 26 kGeorgia10B_2
    {"Georgia", 9, true, false},              // 27 kGeorgia9B_4
    {"Lucida Blackletter", 11, false, false}, // 28 kBlackletter11
    {"Papyrus", 12, false, false},            // 29 kPapyrus12
    {"Georgia", 9, true, false},              // 30 kGeorgia9B_5
    {"Georgia", 11, true, false},             // 31 kGeorgia11B
    {"Georgia", 11, false, true},             // 32 kGeorgia11I
    {"Georgia", 11, true, true},              // 33 kGeorgia11BI
};

// Known TrueType families (original CD faces + Windows/Linux/macOS standard
// serif/sans faces), with lowercase filename candidates per style.
struct FamilyFiles {
    const char* family;
    std::array<const char*, 3> regular;
    std::array<const char*, 3> bold;
    std::array<const char*, 3> italic;
    std::array<const char*, 3> bold_italic;
};
constexpr FamilyFiles kFamilyFiles[] = {
    {"Georgia", {"georgia.ttf", nullptr, nullptr}, {"georgiab.ttf", "georgia bold.ttf", nullptr},
     {"georgiai.ttf", "georgia italic.ttf", nullptr}, {"georgiaz.ttf", "georgia bold italic.ttf", nullptr}},
    {"Lucida Blackletter", {"lblack.ttf", nullptr, nullptr}, {nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}},
    {"Lucida Bright", {"lbrite.ttf", nullptr, nullptr}, {"lbrited.ttf", nullptr, nullptr},
     {"lbritei.ttf", nullptr, nullptr}, {"lbritedi.ttf", nullptr, nullptr}},
    {"Lucida Calligraphy", {"lcallig.ttf", nullptr, nullptr}, {nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}},
    {"Arial Narrow", {"arialn.ttf", nullptr, nullptr}, {"arialnb.ttf", nullptr, nullptr},
     {"arialni.ttf", nullptr, nullptr}, {"arialnbi.ttf", nullptr, nullptr}},
    {"Arial", {"arial.ttf", nullptr, nullptr}, {"arial bold.ttf", "arialbd.ttf", "arial_bold.ttf"},
     {"arial italic.ttf", "ariali.ttf", nullptr}, {"arial bold italic.ttf", "arialbi.ttf", nullptr}},
    {"Liberation Sans", {"liberationsans-regular.ttf", nullptr, nullptr}, {"liberationsans-bold.ttf", nullptr, nullptr},
     {"liberationsans-italic.ttf", nullptr, nullptr}, {"liberationsans-bolditalic.ttf", nullptr, nullptr}},
    {"Comic Sans MS", {"comic.ttf", nullptr, nullptr}, {"comicbd.ttf", nullptr, nullptr},
     {"comici.ttf", nullptr, nullptr}, {"comicz.ttf", nullptr, nullptr}},
    {"Papyrus", {"papyrus.ttf", nullptr, nullptr}, {nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}},
    {"Poor Richard", {"poorich.ttf", nullptr, nullptr}, {nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}},
    {"Viner Hand ITC", {"vineritc.ttf", nullptr, nullptr}, {nullptr, nullptr, nullptr},
     {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}},
    {"Palatino Linotype", {"pala.ttf", nullptr, nullptr}, {"palab.ttf", nullptr, nullptr},
     {"palai.ttf", nullptr, nullptr}, {"palabi.ttf", nullptr, nullptr}},
    {"Book Antiqua", {"bkant.ttf", nullptr, nullptr}, {"antquab.ttf", nullptr, nullptr},
     {"antquai.ttf", nullptr, nullptr}, {"antquabi.ttf", nullptr, nullptr}},
    {"Times New Roman", {"times.ttf", nullptr, nullptr}, {"timesbd.ttf", "times new roman bold.ttf", nullptr},
     {"timesi.ttf", "times new roman italic.ttf", nullptr}, {"timesbi.ttf", "times new roman bold italic.ttf", nullptr}},
    {"Liberation Serif", {"liberationserif-regular.ttf", nullptr, nullptr}, {"liberationserif-bold.ttf", nullptr, nullptr},
     {"liberationserif-italic.ttf", nullptr, nullptr}, {"liberationserif-bolditalic.ttf", nullptr, nullptr}},
    {"DejaVu Serif", {"dejavuserif.ttf", nullptr, nullptr}, {"dejavuserif-bold.ttf", nullptr, nullptr},
     {"dejavuserif-italic.ttf", nullptr, nullptr}, {"dejavuserif-bolditalic.ttf", nullptr, nullptr}},
    {"Tahoma", {"tahoma.ttf", nullptr, nullptr}, {"tahomabd.ttf", nullptr, nullptr},
     {nullptr, nullptr, nullptr}, {nullptr, nullptr, nullptr}},
    {"Segoe UI", {"segoeui.ttf", nullptr, nullptr}, {"segoeuib.ttf", nullptr, nullptr},
     {"segoeuii.ttf", nullptr, nullptr}, {"segoeuiz.ttf", nullptr, nullptr}},
    {"DejaVu Sans", {"dejavusans.ttf", nullptr, nullptr}, {"dejavusans-bold.ttf", nullptr, nullptr},
     {"dejavusans-oblique.ttf", nullptr, nullptr}, {"dejavusans-boldoblique.ttf", nullptr, nullptr}},
};

// Arial was a Windows system font, so it is looked for where systems keep
// their fonts (ArialFolders), and on a phone or the Switch beside the game's
// data (game/fonts). Its files go by several names, in any case: Windows'
// own, the Microsoft core fonts' on Linux, macOS's. Liberation Sans, drawn to
// Arial's metrics, stands in where there is no Arial.
struct ArialFamily {
    std::vector<const char*> regular;   // file names, lower case
    std::vector<const char*> bold;
};
const ArialFamily kArialFamilies[] = {
    {{"arial.ttf"}, {"arial bold.ttf", "arialbd.ttf", "arial_bold.ttf"}},
    {{"liberationsans-regular.ttf"}, {"liberationsans-bold.ttf"}},
};

// Case-insensitive index of all font files discovered across a priority list
// of directories (first directory wins on name collisions).
struct FontIndex {
    std::unordered_map<std::string, std::string> by_name;
    std::vector<std::string> any_font;
};

bool HasFontExt(const std::string& lower_name) {
    auto ends = [&](std::string_view ext) {
        return lower_name.size() >= ext.size() &&
               lower_name.compare(lower_name.size() - ext.size(), ext.size(), ext) == 0;
    };
    return ends(".ttf") || ends(".otf");
}

FontIndex ScanFolders(const std::vector<std::string>& folders) {
    FontIndex index;
    for (const std::string& folder : folders) {
        if (folder.empty()) continue;
        std::error_code error;
        std::filesystem::recursive_directory_iterator it(
            folder, std::filesystem::directory_options::skip_permission_denied, error);
        for (; !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
            std::error_code kind;
            if (!it->is_regular_file(kind)) continue;
            const std::string name = Lower(it->path().filename().string());
            const std::string full = it->path().string();
            if (index.by_name.emplace(name, full).second && HasFontExt(name)) {
                index.any_font.push_back(full);
            }
        }
    }
    return index;
}

const FamilyFiles* FindFamilySpec(std::string_view family) {
    const std::string want = Lower(Trim(family));
    if (want == "comic sans") return FindFamilySpec("Comic Sans MS");
    for (const FamilyFiles& f : kFamilyFiles) {
        if (Lower(f.family) == want) return &f;
    }
    return nullptr;
}

std::string LookupIn(const FontIndex& index, const std::array<const char*, 3>& names) {
    for (const char* name : names) {
        if (name == nullptr) continue;
        if (const auto it = index.by_name.find(name); it != index.by_name.end()) return it->second;
    }
    return {};
}

// Resolves a single known family from `index`, setting `embolden` when bold
// was requested but only a regular/italic file exists.
std::string PickFamilyFile(const FontIndex& index, const FamilyFiles& spec,
                           bool bold, bool italic, bool& embolden) {
    embolden = false;
    std::string path;
    if (bold && italic) {
        path = LookupIn(index, spec.bold_italic);
        if (!path.empty()) return path;
        path = LookupIn(index, spec.italic);
        if (!path.empty()) {
            embolden = true;
            return path;
        }
        path = LookupIn(index, spec.bold);
        if (!path.empty()) return path;
        path = LookupIn(index, spec.regular);
        if (!path.empty()) embolden = true;
        return path;
    }
    if (bold) {
        path = LookupIn(index, spec.bold);
        if (!path.empty()) return path;
        path = LookupIn(index, spec.regular);
        if (!path.empty()) embolden = true;
        return path;
    }
    if (italic) {
        path = LookupIn(index, spec.italic);
        if (!path.empty()) return path;
    }
    return LookupIn(index, spec.regular);
}

// Ordered list of candidate fonts (original family first, then aesthetically
// matched fallbacks, then any available TrueType/OpenType font).
std::vector<ResolvedFont> CandidatesFor(const FontIndex& index, std::string_view family_raw,
                                        bool bold, bool italic) {
    const std::string trimmed = Trim(family_raw);
    const std::string key = Lower(trimmed);
    std::vector<const char*> chain;
    bool italic_fallback = italic;

    if (key == "lucida blackletter") {
        chain = {"Lucida Blackletter", "Georgia", "Palatino Linotype", "Book Antiqua",
                 "Times New Roman", "Liberation Serif", "DejaVu Serif", "Papyrus",
                 "Arial", "Liberation Sans", "DejaVu Sans"};
    } else if (key == "lucida bright") {
        chain = {"Lucida Bright", "Georgia", "Palatino Linotype", "Book Antiqua",
                 "Times New Roman", "Liberation Serif", "DejaVu Serif", "Arial", "Liberation Sans"};
    } else if (key == "lucida calligraphy") {
        chain = {"Lucida Calligraphy", "Georgia", "Palatino Linotype", "Papyrus",
                 "Times New Roman", "Liberation Serif", "Arial", "Liberation Sans"};
        italic_fallback = true;
    } else if (key == "poor richard") {
        chain = {"Poor Richard", "Georgia", "Palatino Linotype", "Papyrus",
                 "Times New Roman", "Liberation Serif", "Arial", "Liberation Sans"};
    } else if (key == "viner hand itc") {
        chain = {"Viner Hand ITC", "Papyrus", "Georgia", "Comic Sans MS",
                 "Times New Roman", "Arial", "Liberation Sans"};
    } else if (key == "papyrus") {
        chain = {"Papyrus", "Georgia", "Palatino Linotype", "Times New Roman",
                 "Liberation Serif", "Arial", "Liberation Sans"};
    } else if (key == "georgia") {
        chain = {"Georgia", "Palatino Linotype", "Book Antiqua", "Times New Roman",
                 "Liberation Serif", "DejaVu Serif", "Arial", "Liberation Sans", "DejaVu Sans"};
    } else if (key == "arial narrow") {
        chain = {"Arial Narrow", "Arial", "Liberation Sans", "Tahoma", "Segoe UI",
                 "DejaVu Sans", "Georgia"};
    } else if (key == "arial") {
        chain = {"Arial", "Liberation Sans", "Arial Narrow", "Tahoma", "Segoe UI",
                 "DejaVu Sans", "Georgia"};
    } else if (key == "comic sans ms" || key == "comic sans") {
        chain = {"Comic Sans MS", "Georgia", "Arial", "Liberation Sans", "DejaVu Sans"};
    } else {
        chain = {"Georgia", "Arial", "Liberation Sans", "Times New Roman",
                 "Liberation Serif", "DejaVu Sans", "DejaVu Serif"};
    }

    std::vector<ResolvedFont> out;
    auto push_unique = [&](ResolvedFont candidate) {
        if (candidate.path.empty()) return;
        for (const auto& existing : out) {
            if (existing.path == candidate.path && existing.embolden == candidate.embolden) return;
        }
        out.push_back(std::move(candidate));
    };

    const FamilyFiles* primary = FindFamilySpec(trimmed);
    for (size_t i = 0; i < chain.size(); ++i) {
        const FamilyFiles* spec = FindFamilySpec(chain[i]);
        if (spec == nullptr) continue;
        const bool is_fallback = (primary == nullptr) || (spec != primary);
        const bool want_italic = is_fallback ? italic_fallback : italic;
        bool embolden = false;
        const std::string path = PickFamilyFile(index, *spec, bold, want_italic, embolden);
        if (!path.empty()) {
            push_unique(ResolvedFont{path, spec->family, embolden, is_fallback});
        }
    }

    // Last resort: any discovered TrueType/OpenType font file so text is never
    // silently invisible as long as at least one valid font exists.
    for (const std::string& path : index.any_font) {
        push_unique(ResolvedFont{path, "Fallback", bold, true});
    }
    return out;
}

struct Glyph {
    SDL_Rect rect{0, 0, 0, 0};   // in the atlas; empty for a blank glyph
    int left = 0;                // bitmap's offset from the pen
    int top = 0;                 // bitmap's top above the baseline
    int advance = 0;
    bool ready = false;
};

struct Face {
    std::string family;          // requested logical family
    std::string resolved_family; // actual family opened (same unless fallback)
    bool fallback = false;
    int points = 0;
    int percent = 100;           // of the size the points make (Scaled)
    bool bold = false;
    bool italic = false;
    FT_Face face = nullptr;
    bool embolden = false;       // bold asked for, and the file has none
    int pixels = 0;
    int ascent = 0;
    int descent = 0;
    // What GDI reports for the face at this size (tmAscent, tmDescent): the
    // font's VDMX entry for the size where it has one, as Windows takes it.
    int gdi_ascent = 0;
    int gdi_descent = 0;
    // GDI's strike-out: its height above the baseline and its thickness.
    int strike_y = 0;
    int strike_h = 1;
    std::array<Glyph, 256> latin{};
    std::unordered_map<uint32_t, Glyph> other;
};

struct GlyphFallbackKey {
    int pixels = 0;
    bool bold = false;
    bool operator==(const GlyphFallbackKey&) const = default;
};

struct GlyphFallbackEntry {
    GlyphFallbackKey key;
    FT_Face face = nullptr;
    bool embolden = false;
};

struct State {
    FT_Library library = nullptr;
    SDL_Renderer* renderer = nullptr;
    std::string font_dir;
    bool index_ready = false;
    FontIndex font_index;
    std::vector<Face> faces;     // the table first, derived styles after it
    std::vector<GlyphFallbackEntry> glyph_fallbacks;
    SDL_Texture* atlas = nullptr;
    int atlas_w = 2048;
    int atlas_h = 2048;
    int shelf_x = 0;
    int shelf_y = 0;
    int shelf_h = 0;
};

State& S() {
    static State state;
    return state;
}

// The folders system fonts are looked for in, the copy beside the game's data
// first.
std::vector<std::string> SystemFontFolders() {
    std::vector<std::string> out = {"../fonts"};
#if defined(_WIN32)
    const char* windows = std::getenv("WINDIR");
    out.push_back(std::string(windows != nullptr ? windows : "C:/Windows") + "/Fonts");
    if (const char* local = std::getenv("LOCALAPPDATA")) out.push_back(std::string(local) + "/Microsoft/Windows/Fonts");
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    out.push_back("/System/Library/Fonts/Supplemental");
    out.push_back("/Library/Fonts");
    if (home != nullptr) out.push_back(std::string(home) + "/Library/Fonts");
#else
    const char* home = std::getenv("HOME");
    out.push_back("/usr/share/fonts");
    out.push_back("/usr/local/share/fonts");
    if (const char* data = std::getenv("XDG_DATA_HOME")) out.push_back(std::string(data) + "/fonts");
    if (home != nullptr) {
        out.push_back(std::string(home) + "/.local/share/fonts");
        out.push_back(std::string(home) + "/.fonts");
    }
#endif
    return out;
}

const FontIndex& Index() {
    State& s = S();
    if (!s.index_ready) {
        std::vector<std::string> folders;
        if (!s.font_dir.empty()) folders.push_back(s.font_dir);
        for (const std::string& f : SystemFontFolders()) folders.push_back(f);
        s.font_index = ScanFolders(folders);
        s.index_ready = true;
    }
    return s.font_index;
}

void ClearFaces(State& s) {
    for (Face& f : s.faces) {
        if (f.face != nullptr) {
            FT_Done_Face(f.face);
            f.face = nullptr;
        }
    }
    s.faces.clear();
    for (GlyphFallbackEntry& fb : s.glyph_fallbacks) {
        if (fb.face != nullptr) {
            FT_Done_Face(fb.face);
            fb.face = nullptr;
        }
    }
    s.glyph_fallbacks.clear();
}

// Secondary face (Georgia or Arial at the same pixel height) used only when a
// primary face lacks a specific Unicode/Spanish glyph (e.g., ¡, ¿, Ñ, accents).
const GlyphFallbackEntry* GlyphFallback(int pixels, bool bold) {
    State& s = S();
    const GlyphFallbackKey key{pixels, bold};
    for (const auto& entry : s.glyph_fallbacks) {
        if (entry.key == key) return entry.face != nullptr ? &entry : nullptr;
    }
    GlyphFallbackEntry entry{key, nullptr, false};
    const auto candidates = CandidatesFor(Index(), "Georgia", bold, false);
    for (const ResolvedFont& c : candidates) {
        if (FT_New_Face(s.library, c.path.c_str(), 0, &entry.face) == 0) {
            FT_Set_Pixel_Sizes(entry.face, 0, static_cast<FT_UInt>(std::max(1, pixels)));
            entry.embolden = c.embolden;
            break;
        }
        entry.face = nullptr;
    }
    s.glyph_fallbacks.push_back(entry);
    return s.glyph_fallbacks.back().face != nullptr ? &s.glyph_fallbacks.back() : nullptr;
}

bool OpenFace(Face& face) {
    const auto candidates = CandidatesFor(Index(), face.family, face.bold, face.italic);
    ResolvedFont chosen;
    for (const ResolvedFont& c : candidates) {
        if (FT_New_Face(S().library, c.path.c_str(), 0, &face.face) == 0) {
            chosen = c;
            break;
        }
        face.face = nullptr;
    }
    if (face.face == nullptr) {
        std::cerr << "[Text] No face for " << face.family << " " << face.points << std::endl;
        return false;
    }
    face.resolved_family = chosen.family;
    face.fallback = chosen.fallback;
    face.embolden = chosen.embolden;
    if (face.fallback) {
        std::cout << "[Text] Fallback for \"" << face.family << "\" " << face.points
                  << "pt -> " << face.resolved_family << " (" << chosen.path << ")" << std::endl;
    }
    face.pixels = std::max(1, (PixelsForPoints(face.points) * face.percent + 50) / 100);
    FT_Set_Pixel_Sizes(face.face, 0, static_cast<FT_UInt>(face.pixels));
    // GDI's cell comes from the font's Windows metrics, rounded at this size.
    const auto* os2 = static_cast<const TT_OS2*>(FT_Get_Sfnt_Table(face.face, FT_SFNT_OS2));
    const int units = face.face->units_per_EM > 0 ? face.face->units_per_EM : 2048;
    if (os2 != nullptr) {
        face.ascent = (os2->usWinAscent * face.pixels + units / 2) / units;
        face.descent = (os2->usWinDescent * face.pixels + units / 2) / units;
        face.strike_y = (os2->yStrikeoutPosition * face.pixels + units / 2) / units;
        face.strike_h = std::max(1, (os2->yStrikeoutSize * face.pixels + units / 2) / units);
    } else {
        face.ascent = static_cast<int>(face.face->size->metrics.ascender >> 6);
        face.descent = static_cast<int>(-face.face->size->metrics.descender >> 6);
        face.strike_y = face.ascent / 3;
    }
    if (!VdmxMetrics(face.face, face.pixels, face.gdi_ascent, face.gdi_descent)) {
        face.gdi_ascent = face.ascent;
        face.gdi_descent = face.descent;
    }
    return true;
}

// The font's VDMX entry for `ppem` -- the yMax and -yMin Windows uses for
// tmAscent and tmDescent at that size -- if it has one.
bool VdmxMetrics(FT_Face face, int ppem, int& ascent, int& descent) {
    const FT_ULong tag = FT_MAKE_TAG('V', 'D', 'M', 'X');
    FT_ULong length = 0;
    if (FT_Load_Sfnt_Table(face, tag, 0, nullptr, &length) != 0 || length < 6) return false;
    std::vector<uint8_t> table(length);
    if (FT_Load_Sfnt_Table(face, tag, 0, table.data(), &length) != 0) return false;
    auto u16 = [&](size_t at) { return at + 2 <= table.size() ? static_cast<int>(table[at] << 8 | table[at + 1]) : 0; };
    auto s16 = [&](size_t at) { return static_cast<int16_t>(u16(at)); };
    const int ratios = u16(4);
    for (int r = 0; r < ratios; ++r) {
        const size_t group = static_cast<size_t>(u16(6 + 4 * static_cast<size_t>(ratios) + 2 * static_cast<size_t>(r)));
        const int records = u16(group);
        for (int i = 0; i < records; ++i) {
            const size_t rec = group + 4 + 6 * static_cast<size_t>(i);
            if (u16(rec) != ppem) continue;
            ascent = s16(rec + 2);
            descent = -s16(rec + 4);
            return true;
        }
    }
    return false;
}

// Rasterises a glyph into the shared atlas, one bit per pixel, white.
Glyph Render(Face& face, uint32_t codepoint) {
    Glyph glyph;
    glyph.ready = true;
    if (face.face == nullptr) return glyph;
    FT_Face active = face.face;
    bool active_embolden = face.embolden;
    if (codepoint >= 0x20 && FT_Get_Char_Index(active, codepoint) == 0) {
        if (const GlyphFallbackEntry* fb = GlyphFallback(face.pixels, face.bold);
            fb != nullptr && FT_Get_Char_Index(fb->face, codepoint) != 0) {
            active = fb->face;
            active_embolden = fb->embolden;
        }
    }
    if (FT_Load_Char(active, codepoint,
                     FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME) != 0) {
        return glyph;
    }
    const FT_GlyphSlot slot = active->glyph;
    const FT_Bitmap& bitmap = slot->bitmap;
    glyph.advance = static_cast<int>((slot->advance.x + 32) >> 6);
    glyph.left = slot->bitmap_left;
    glyph.top = slot->bitmap_top;
    const int extra = active_embolden ? 1 : 0;
    glyph.advance += extra;
    const int w = static_cast<int>(bitmap.width) + extra;
    const int h = static_cast<int>(bitmap.rows);
    if (w <= extra || h <= 0) return glyph;

    State& s = S();
    if (s.shelf_x + w > s.atlas_w) {
        s.shelf_x = 0;
        s.shelf_y += s.shelf_h + 1;
        s.shelf_h = 0;
    }
    if (s.shelf_y + h > s.atlas_h) return glyph;   // atlas full: a blank
    std::vector<uint32_t> pixels(static_cast<size_t>(w) * h, 0);
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = bitmap.buffer + y * bitmap.pitch;
        for (int x = 0; x < static_cast<int>(bitmap.width); ++x) {
            if (!(row[x >> 3] & (0x80 >> (x & 7)))) continue;
            pixels[static_cast<size_t>(y) * w + x] = 0xFFFFFFFFu;
            if (extra) pixels[static_cast<size_t>(y) * w + x + 1] = 0xFFFFFFFFu;
        }
    }
    glyph.rect = {s.shelf_x, s.shelf_y, w, h};
    if (s.atlas != nullptr) SDL_UpdateTexture(s.atlas, &glyph.rect, pixels.data(), w * 4);
    s.shelf_x += w + 1;
    s.shelf_h = std::max(s.shelf_h, h);
    return glyph;
}

const Glyph& GlyphOf(Face& face, uint32_t codepoint) {
    if (codepoint < 256) {
        Glyph& g = face.latin[codepoint];
        if (!g.ready) g = Render(face, codepoint);
        return g;
    }
    auto it = face.other.find(codepoint);
    if (it == face.other.end()) it = face.other.emplace(codepoint, Render(face, codepoint)).first;
    return it->second;
}

// The next code point of a UTF-8 string, advancing `i`. Malformed bytes read
// as themselves, so a stray Latin-1 byte still prints.
uint32_t Next(std::string_view text, size_t& i) {
    const auto c = static_cast<uint8_t>(text[i++]);
    if (c < 0x80) return c;
    int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
    if (extra == 0 || i + extra > text.size()) return c;
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 0; k < extra; ++k) {
        const auto b = static_cast<uint8_t>(text[i]);
        if ((b & 0xC0) != 0x80) return c;
        cp = (cp << 6) | (b & 0x3F);
        ++i;
    }
    return cp;
}

Face* FaceOf(int font) {
    auto& faces = S().faces;
    if (font >= 0 && font < static_cast<int>(faces.size()) && faces[font].face != nullptr) {
        return &faces[font];
    }
    // Safety net: if a requested slot failed to open, pick the open face with
    // the closest pixel height so UI text is never silently dropped.
    const int want_px = (font >= 0 && font < kFontCount) ? PixelsForPoints(kDefaultFonts[font].points) : 12;
    Face* best = nullptr;
    int best_diff = 1 << 30;
    for (Face& f : faces) {
        if (f.face == nullptr) continue;
        const int diff = std::abs(f.pixels - want_px);
        if (diff < best_diff) {
            best_diff = diff;
            best = &f;
        }
    }
    return best;
}

// The face `font` names, made bold or not and at `percent` of its points'
// size: one already open, or opened now after the table.
int Derived(int font, bool bold, bool italic, int percent) {
    auto& faces = S().faces;
    const std::string family = faces[font].family;
    const int points = faces[font].points;
    for (int i = 0; i < static_cast<int>(faces.size()); ++i) {
        if (faces[i].family == family && faces[i].points == points && faces[i].percent == percent &&
            faces[i].bold == bold && faces[i].italic == italic && faces[i].face != nullptr) {
            return i;
        }
    }
    Face derived;
    derived.family = family;
    derived.points = points;
    derived.percent = percent;
    derived.bold = bold;
    derived.italic = italic;
    if (!OpenFace(derived)) return font;
    faces.push_back(std::move(derived));
    return static_cast<int>(faces.size()) - 1;
}

} // namespace

ArialFiles FindArial(const std::vector<std::string>& folders) {
    const FontIndex index = ScanFolders(folders);
    const auto find = [&](const std::vector<const char*>& names) {
        for (const char* name : names) {
            if (const auto it = index.by_name.find(name); it != index.by_name.end()) return it->second;
        }
        return std::string();
    };
    for (const ArialFamily& family : kArialFamilies) {
        ArialFiles found{find(family.regular), find(family.bold)};
        if (!found.regular.empty()) return found;
    }
    return {};
}

ResolvedFont ResolveFont(const std::vector<std::string>& folders,
                         std::string_view family, bool bold, bool italic) {
    const FontIndex index = ScanFolders(folders);
    const auto candidates = CandidatesFor(index, family, bold, italic);
    return candidates.empty() ? ResolvedFont{} : candidates.front();
}

bool Init(SDL_Renderer* renderer, const std::string& font_dir) {
    State& s = S();
    if (s.library == nullptr && FT_Init_FreeType(&s.library) != 0) {
        std::cerr << "[Text] FreeType failed to start" << std::endl;
        return false;
    }
    if (s.renderer != renderer && s.atlas != nullptr) {
        SDL_DestroyTexture(s.atlas);
        s.atlas = nullptr;
    }
    s.renderer = renderer;
    s.font_dir = font_dir;
    s.index_ready = false;
    s.shelf_x = 0;
    s.shelf_y = 0;
    s.shelf_h = 0;
    if (renderer != nullptr && s.atlas == nullptr) {
        s.atlas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STATIC, s.atlas_w, s.atlas_h);
        if (s.atlas == nullptr) return false;
        SDL_SetTextureBlendMode(s.atlas, SDL_BLENDMODE_BLEND);
    }
    if (s.atlas != nullptr) {
        std::vector<uint32_t> clear(static_cast<size_t>(s.atlas_w) * s.atlas_h, 0);
        SDL_UpdateTexture(s.atlas, nullptr, clear.data(), s.atlas_w * 4);
    }
    ClearFaces(s);
    s.faces.resize(kFontCount);
    int opened = 0;
    int fallbacks = 0;
    for (int i = 0; i < kFontCount; ++i) {
        const int base = kTableFirstString + i * kStringsPerFont;
        Face& face = s.faces[i];
        const std::string dll_family = Trim(Core::Strings::Get(base));
        const int dll_points = std::atoi(Core::Strings::Get(base + 1).c_str());
        const std::string dll_style = Core::Strings::Get(base + 2);
        const bool have_dll = !dll_family.empty() && dll_points > 0;
        face.family = have_dll ? dll_family : kDefaultFonts[i].family;
        face.points = have_dll ? dll_points : kDefaultFonts[i].points;
        if (have_dll) {
            face.bold = dll_style.find('B') != std::string::npos || dll_style.find('b') != std::string::npos;
            face.italic = dll_style.find('I') != std::string::npos || dll_style.find('i') != std::string::npos;
        } else {
            face.bold = kDefaultFonts[i].bold;
            face.italic = kDefaultFonts[i].italic;
        }
        if (OpenFace(face)) {
            ++opened;
            if (face.fallback) ++fallbacks;
        }
    }
    std::cout << "[Text] " << opened << " of " << kFontCount << " fonts open ("
              << (opened - fallbacks) << " native, " << fallbacks << " fallback)" << std::endl;
    return opened > 0;
}

int OpenCount() {
    int n = 0;
    const auto& faces = S().faces;
    const int count = std::min<int>(kFontCount, static_cast<int>(faces.size()));
    for (int i = 0; i < count; ++i) {
        if (faces[i].face != nullptr) ++n;
    }
    return n;
}

bool IsFallback(int font) {
    const auto& faces = S().faces;
    if (font < 0 || font >= static_cast<int>(faces.size())) return false;
    return faces[font].fallback;
}

int Height(int font) {
    const Face* face = FaceOf(font);
    return face != nullptr ? face->ascent + face->descent : 0;
}

int GdiHeight(int font) {
    const Face* face = FaceOf(font);
    return face != nullptr ? face->gdi_ascent + face->gdi_descent : 0;
}

int GdiAscent(int font) {
    const Face* face = FaceOf(font);
    return face != nullptr ? face->gdi_ascent : 0;
}

int Ascent(int font) {
    const Face* face = FaceOf(font);
    return face != nullptr ? face->ascent : 0;
}

int Width(int font, std::string_view text) {
    Face* face = FaceOf(font);
    if (face == nullptr) return 0;
    int width = 0;
    for (size_t i = 0; i < text.size();) {
        const uint32_t cp = Next(text, i);
        if (cp == '\n') break;
        width += GlyphOf(*face, cp).advance;
    }
    return width;
}

namespace {

// Glyphs' quads in the atlas, each with its colour, drawn in one call in the
// order they were added.
struct Quads {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
};

Quads& Pending() {
    static Quads quads;
    return quads;
}

void AddGlyphs(Face& face, int x, int y, std::string_view text, SDL_Color colour, Quads& quads) {
    const State& s = S();
    const float aw = static_cast<float>(s.atlas_w);
    const float ah = static_cast<float>(s.atlas_h);
    const int baseline = y + face.ascent;
    int pen = x;
    for (size_t i = 0; i < text.size();) {
        const uint32_t cp = Next(text, i);
        if (cp == '\n') break;
        const Glyph& glyph = GlyphOf(face, cp);
        if (glyph.rect.w > 0) {
            const float x0 = static_cast<float>(pen + glyph.left);
            const float y0 = static_cast<float>(baseline - glyph.top);
            const float x1 = x0 + static_cast<float>(glyph.rect.w);
            const float y1 = y0 + static_cast<float>(glyph.rect.h);
            const float u0 = static_cast<float>(glyph.rect.x) / aw;
            const float v0 = static_cast<float>(glyph.rect.y) / ah;
            const float u1 = static_cast<float>(glyph.rect.x + glyph.rect.w) / aw;
            const float v1 = static_cast<float>(glyph.rect.y + glyph.rect.h) / ah;
            const int base = static_cast<int>(quads.vertices.size());
            quads.vertices.push_back({{x0, y0}, colour, {u0, v0}});
            quads.vertices.push_back({{x1, y0}, colour, {u1, v0}});
            quads.vertices.push_back({{x1, y1}, colour, {u1, v1}});
            quads.vertices.push_back({{x0, y1}, colour, {u0, v1}});
            for (int k : {0, 1, 2, 0, 2, 3}) quads.indices.push_back(base + k);
        }
        pen += glyph.advance;
    }
}

void Flush(SDL_Renderer* renderer, Quads& quads) {
    SDL_Texture* atlas = S().atlas;
    if (renderer != nullptr && atlas != nullptr && !quads.vertices.empty()) {
        SDL_SetTextureColorMod(atlas, 255, 255, 255);
        SDL_SetTextureAlphaMod(atlas, 255);
        SDL_RenderGeometry(renderer, atlas, quads.vertices.data(), static_cast<int>(quads.vertices.size()),
                           quads.indices.data(), static_cast<int>(quads.indices.size()));
    }
    quads.vertices.clear();
    quads.indices.clear();
}

} // namespace

void Draw(SDL_Renderer* renderer, int font, int x, int y, std::string_view text,
          SDL_Color colour) {
    Face* face = FaceOf(font);
    if (face == nullptr || text.empty()) return;
    Quads& quads = Pending();
    AddGlyphs(*face, x, y, text, colour, quads);
    Flush(renderer, quads);
}

void DrawShadowed(SDL_Renderer* renderer, int font, int x, int y, std::string_view text,
                  SDL_Color colour, SDL_Color shadow) {
    Face* face = FaceOf(font);
    if (face == nullptr || text.empty()) return;
    Quads& quads = Pending();
    // Down and to the left.
    AddGlyphs(*face, x - 1, y + 1, text, shadow, quads);
    AddGlyphs(*face, x, y, text, colour, quads);
    Flush(renderer, quads);
}

void DrawOutlined(SDL_Renderer* renderer, int font, int x, int y, std::string_view text,
                  SDL_Color colour, SDL_Color outline) {
    Face* face = FaceOf(font);
    if (face == nullptr || text.empty()) return;
    Quads& quads = Pending();
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx != 0 || dy != 0) AddGlyphs(*face, x + dx, y + dy, text, outline, quads);
        }
    }
    AddGlyphs(*face, x, y, text, colour, quads);
    Flush(renderer, quads);
}

void StrikeOut(SDL_Renderer* renderer, int font, int x, int y, int width, SDL_Color colour) {
    const Face* face = FaceOf(font);
    if (face == nullptr || width <= 0) return;
    SDL_SetRenderDrawColor(renderer, colour.r, colour.g, colour.b, colour.a);
    const SDL_Rect bar = {x, y + face->ascent - face->strike_y, width, face->strike_h};
    SDL_RenderFillRect(renderer, &bar);
}

int GameFont(int game_font) {
    // Each of the game's 36 fonts is a LANGUAGE.DLL font entry, string 110 +
    // 3 x the entry -- the entry is this table's index. Two are struck out.
    static constexpr int kEntry[36] = {0,  1,  8,  9,  2,  -1, 7,  3,  6,  4,  5,  6,
                                       10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21,
                                       22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33};
    return game_font >= 0 && game_font < 36 && kEntry[game_font] >= 0 ? kEntry[game_font] : kArial9;
}

bool GameFontStruck(int game_font) { return game_font == 8 || game_font == 28; }

void Wrap(int font, std::string_view text, int width, std::vector<std::string_view>& lines) {
    lines.clear();
    size_t start = 0;
    while (start <= text.size()) {
        const size_t hard = text.find('\n', start);
        const size_t stop = hard == std::string_view::npos ? text.size() : hard;
        size_t cursor = start;
        if (cursor == stop) lines.push_back(text.substr(cursor, 0));
        while (cursor < stop) {
            // The longest run of whole words that fits; a word too long for
            // the width on its own gets a line to itself.
            size_t line_end = cursor;
            size_t scan = cursor;
            while (scan < stop) {
                size_t word_end = text.find(' ', scan);
                if (word_end == std::string_view::npos || word_end > stop) word_end = stop;
                if (line_end > cursor &&
                    Width(font, text.substr(cursor, word_end - cursor)) > width) {
                    break;
                }
                line_end = word_end;
                scan = word_end + 1;
            }
            lines.push_back(text.substr(cursor, line_end - cursor));
            cursor = line_end;
            while (cursor < stop && text[cursor] == ' ') ++cursor;
        }
        if (hard == std::string_view::npos) break;
        start = hard + 1;
    }
}

int BoldOf(int font) {
    auto& faces = S().faces;
    if (font < 0 || font >= static_cast<int>(faces.size())) return font;
    if (faces[font].bold) return font;
    return Derived(font, true, faces[font].italic, faces[font].percent);
}

int ItalicOf(int font) {
    auto& faces = S().faces;
    if (font < 0 || font >= static_cast<int>(faces.size())) return font;
    if (faces[font].italic) return font;
    return Derived(font, faces[font].bold, true, faces[font].percent);
}

int Scaled(int font, int percent) {
    auto& faces = S().faces;
    if (font < 0 || font >= static_cast<int>(faces.size()) || faces[font].face == nullptr) return font;
    percent = std::clamp(percent, 25, 400);
    if (faces[font].percent == percent) return font;
    return Derived(font, faces[font].bold, faces[font].italic, percent);
}

} // namespace Rendering::Text
