#include "verify/Harness.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "core/Strings.h"
#include "rendering/Text.h"

namespace Verify {

namespace {

namespace fs = std::filesystem;

void Touch(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream(path).put('\0');
}

bool SamePath(const std::string& got, const fs::path& want) {
    return !got.empty() && fs::path(got) == want;
}

} // namespace

// Verifies automatic font fallback when CD decorative fonts (Lucida Blackletter,
// Lucida Bright, Lucida Calligraphy, Poor Richard, Viner Hand ITC) are absent
// while Georgia, Arial, Arial Narrow, Comic Sans and Papyrus are installed, and
// confirms all 34 font slots and Single Player translated labels are non-empty.
bool CheckFontFallback() {
    std::error_code error;
    const fs::path root = fs::temp_directory_path(error) / "openaok-fontfallback-check";
    fs::remove_all(root, error);

    const fs::path cd_full = root / "cd_full";
    const fs::path cd_partial = root / "cd_partial";
    const fs::path sys_fonts = root / "sys_fonts";
    const fs::path custom_only = root / "custom_only";

    Touch(cd_full / "LBLACK.TTF");
    Touch(cd_partial / "GEORGIA.TTF");
    Touch(cd_partial / "GEORGIAB.TTF");
    Touch(cd_partial / "GEORGIAI.TTF");
    Touch(cd_partial / "GEORGIAZ.TTF");
    Touch(cd_partial / "ARIALN.TTF");
    Touch(cd_partial / "COMIC.TTF");
    Touch(cd_partial / "PAPYRUS.TTF");
    Touch(sys_fonts / "arial.ttf");
    Touch(sys_fonts / "arialbd.ttf");
    Touch(custom_only / "CustomSerif.ttf");

    const std::vector<std::string> partial_dirs = {cd_partial.string(), sys_fonts.string()};
    const std::vector<std::string> full_dirs = {cd_full.string(), cd_partial.string(), sys_fonts.string()};
    const std::vector<std::string> custom_dirs = {custom_only.string()};

    const char* verdict = nullptr;
    const auto bl_reg = Rendering::Text::ResolveFont(partial_dirs, "Lucida Blackletter", false, false);
    const auto bl_bold = Rendering::Text::ResolveFont(partial_dirs, "  lucida blackletter ", true, false);
    const auto bl_native = Rendering::Text::ResolveFont(full_dirs, "Lucida Blackletter", false, false);
    const auto callig = Rendering::Text::ResolveFont(partial_dirs, "Lucida Calligraphy", false, false);
    const auto viner = Rendering::Text::ResolveFont(partial_dirs, "Viner Hand ITC", false, false);
    const auto poor = Rendering::Text::ResolveFont(partial_dirs, "Poor Richard", false, false);
    const auto bright = Rendering::Text::ResolveFont(partial_dirs, "Lucida Bright", true, true);
    const auto georgia = Rendering::Text::ResolveFont(partial_dirs, "GEORGIA", true, false);
    const auto narrow = Rendering::Text::ResolveFont({sys_fonts.string()}, "Arial Narrow", false, false);
    const auto last_resort = Rendering::Text::ResolveFont(custom_dirs, "Lucida Blackletter", false, false);

    if (!bl_reg.fallback || bl_reg.family != "Georgia" || !SamePath(bl_reg.path, cd_partial / "GEORGIA.TTF")) {
        verdict = "missing Lucida Blackletter regular did not fall back to Georgia";
    } else if (!bl_bold.fallback || bl_bold.family != "Georgia" ||
               !SamePath(bl_bold.path, cd_partial / "GEORGIAB.TTF") || bl_bold.embolden) {
        verdict = "missing Lucida Blackletter bold did not fall back to native Georgia Bold";
    } else if (bl_native.fallback || !SamePath(bl_native.path, cd_full / "LBLACK.TTF")) {
        verdict = "present CD Lucida Blackletter was not preferred over fallback";
    } else if (!callig.fallback || !SamePath(callig.path, cd_partial / "GEORGIAI.TTF")) {
        verdict = "missing Lucida Calligraphy did not fall back to Georgia Italic";
    } else if (!viner.fallback || !SamePath(viner.path, cd_partial / "PAPYRUS.TTF")) {
        verdict = "missing Viner Hand ITC did not fall back to Papyrus";
    } else if (!poor.fallback || !SamePath(poor.path, cd_partial / "GEORGIA.TTF")) {
        verdict = "missing Poor Richard did not fall back to Georgia";
    } else if (!bright.fallback || !SamePath(bright.path, cd_partial / "GEORGIAZ.TTF")) {
        verdict = "missing Lucida Bright bold italic did not fall back to Georgia Bold Italic";
    } else if (georgia.fallback || !SamePath(georgia.path, cd_partial / "GEORGIAB.TTF")) {
        verdict = "case-insensitive Georgia lookup failed";
    } else if (!narrow.fallback || !SamePath(narrow.path, sys_fonts / "arial.ttf")) {
        verdict = "missing Arial Narrow did not fall back to Arial";
    } else if (!last_resort.fallback || !SamePath(last_resort.path, custom_only / "CustomSerif.ttf")) {
        verdict = "last-resort TTF fallback failed";
    }

    // Check translated labels for the 7 Single Player buttons and core dialogs.
    if (verdict == nullptr) {
        static constexpr int kRequiredStrings[] = {
            9500, 9224, 9226, 9228, 9227, 9229, 9230, 9223,
            9504, 9262, 9263, 9265, 9710, 4002, 9851, 9506
        };
        for (int id : kRequiredStrings) {
            if (Core::Strings::Get(id).empty()) {
                verdict = "a required menu or submenu translated string is empty";
                break;
            }
        }
    }

    // Verify FreeType opens all 34 font slots even with an empty CD font folder
    // (using OS system fonts) and measures Spanish text with non-zero width/height.
    if (verdict == nullptr) {
        const fs::path empty_cd = root / "empty_cd";
        fs::create_directories(empty_cd, error);
        if (Rendering::Text::Init(nullptr, empty_cd.string())) {
            if (Rendering::Text::OpenCount() != Rendering::Text::kFontCount) {
                verdict = "not all 34 font table entries opened under fallback";
            } else {
                static constexpr int kTestFonts[] = {
                    Rendering::Text::kBlackletter14, Rendering::Text::kBlackletter21B,
                    Rendering::Text::kBlackletter28B, Rendering::Text::kBlackletter12B,
                    Rendering::Text::kCalligraphy14, Rendering::Text::kPoorRichard14,
                    Rendering::Text::kViner16, Rendering::Text::kBright12BI,
                    Rendering::Text::kGeorgia9B, Rendering::Text::kArial8,
                    Rendering::Text::kArialNarrow9, Rendering::Text::kPapyrus12
                };
                for (int f : kTestFonts) {
                    if (Rendering::Text::Height(f) <= 0 ||
                        Rendering::Text::Width(f, "Campañas - Escenario personalizado ¡Ñáéíóú¿") <= 0) {
                        verdict = "a fallback font measured zero width or height for Spanish text";
                        break;
                    }
                }
                if (verdict == nullptr) {
                    const int scaled = Rendering::Text::Scaled(Rendering::Text::kBlackletter14, 150);
                    const int bold = Rendering::Text::BoldOf(Rendering::Text::kBlackletter14);
                    if (Rendering::Text::Width(scaled, "Mapa aleatorio") <= 0 ||
                        Rendering::Text::Width(bold, "Partida guardada") <= 0) {
                        verdict = "derived Scaled/BoldOf failed on fallback font";
                    }
                }
            }
        }
    }

    fs::remove_all(root, error);
    std::printf("fontfallback=%s\n", verdict == nullptr ? "ok" : verdict);
    return verdict == nullptr;
}

} // namespace Verify
