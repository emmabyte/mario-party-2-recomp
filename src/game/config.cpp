// The settings: RecompFrontend's General, Controls, Graphics, Sound and Mods tabs, with its default bindings. Its own
// Graphics options carry what a recomp needs: Resolution and MS Anti-Aliasing (high resolution), Framerate
// (interpolation to the display's rate) and Aspect Ratio and HUD Placement (widescreen). The General tab ends with the
// board's options, Board Movement and Map Scrolling, which lib/mario-party-engine's src/board_options.cpp words and
// us.toml hooks, and the game's own Title Screen Background. The Graphics tab ends with the game's See-Through Models,
// whether faded models and Crane Game's beam are drawn without their seams' lines (src/game/faded_models.cpp,
// src/game/crane_game_wash.cpp).
//
// The title screen is one of the game's 2D background pictures (func_80050E00 loads one by its number) with the logo
// and the copyright line painted in: picture 0x3E. Its opening, a stage whose curtain rises on a picture the view then
// zooms into, and the wait for the logo after it, shows another, 0x3F, the scene without them, painted a little
// differently from 0x3E. The logo's entrance swaps in 0x3E with two patches over it, a picture of the logo's area without the
// logo, which it uncovers pixel by pixel, and a sprite of the copyright line's without it, which it fades out. The
// logo's patch is drawn at the window's resolution, as the picture under it is, and cut down to the logo and its cloud
// (patches/title.c), with either setting, so the scenery round the logo stays 0x3E's own as it appears. A demo that
// returns to the title loads 0x3E and the patches alone. Seamless makes the swap where the zoom has ended, so the wait
// for the logo shows what follows it, where Original's swap changes the scene faintly all over.

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

#include "recompui/config.h"
#include "util/file.h"
#include "../../lib/mario-party-engine/src/board_options.h"
#include "../../lib/mario-party-engine/src/netplay/netplay.h"
#include "marioparty2.h"

namespace {
    enum class TitleBackground {
        Original,
        Seamless,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> title_background_options = {
        {TitleBackground::Original, "Original", "Original"},
        {TitleBackground::Seamless, "Seamless", "Seamless"},
    };
    const std::string title_background_option = "title_background";

    enum class SeeThroughModels {
        Smooth,
        Original,
        OptionCount
    };
    const std::vector<recomp::config::ConfigOptionEnumOption> see_through_models_options = {
        {SeeThroughModels::Smooth, "Smooth", "Smooth"},
        {SeeThroughModels::Original, "Original", "Original"},
    };
    const std::string see_through_models_option = "see_through_models";
    // Read by the game's thread for each part it draws, so kept here rather than looked up each time. A first start has
    // no graphics.json and calls no callback: the default stands.
    std::atomic<bool> see_through_smooth{true};
    // Whether this title made the patches at its opening, so its logo's entrance doesn't make them again.
    int title_patches_early = 0;
}

// 1 when See-Through Models is Smooth (src/game/faded_models.cpp, src/game/crane_game_wash.cpp).
extern "C" int mp2_see_through_smooth(void) {
    return see_through_smooth.load(std::memory_order_relaxed);
}

// What us.toml's hooks ask, on the game's thread: 1 when Title Screen Background is Seamless.
extern "C" int mp_title_seamless(void) {
    auto value = recompui::config::get_general_config().get_option_value(title_background_option);
    return static_cast<TitleBackground>(std::get<uint32_t>(value)) == TitleBackground::Seamless;
}

extern "C" void mp_title_patches_early(int made) {
    title_patches_early = made;
}

// 1 while the patches made at the opening stand: never once the option is Original.
extern "C" int mp_title_patches_made_early(void) {
    return title_patches_early && mp_title_seamless();
}

void marioparty2::init_config() {
    std::filesystem::path app_dir = recompui::file::get_app_folder_path();
    if (!app_dir.empty()) {
        std::filesystem::create_directories(app_dir);
    }

    recompui::config::GeneralTabOptions general_options{};
    general_options.has_rumble_strength = true;
    general_options.has_gyro_sensitivity = true;
    general_options.has_mouse_sensitivity = true;
    recomp::config::Config& general = recompui::config::create_general_tab(general_options);
    mp_board_options::add(general);
    general.add_enum_option(
        title_background_option,
        "Title Screen Background",
        "The picture behind the title screen while it waits for its logo."
        "<br/>"
        "<b>Seamless:</b> the picture the title shows once its logo is up, as soon as the opening's zoom ends, so "
        "the scene doesn't change when the logo appears. "
        "<b>Original:</b> as on the console, another painting of the scene, a little different from that one, "
        "until the logo appears.",
        title_background_options,
        TitleBackground::Original
    );
    recompui::config::create_controls_tab();
    recomp::config::Config& graphics = recompui::config::create_graphics_tab();
    graphics.add_enum_option(
        see_through_models_option,
        "See-Through Models",
        "How a model the game draws see-through is drawn, such as what stands under Crane Game's beam, and the light "
        "the beam casts on the pipe."
        "<br/>"
        "<b>Smooth:</b> each pixel shows the model's nearest surface, blended once. "
        "<b>Original:</b> as on the console, where its surfaces overlap, at its seams and edges, it is blended twice, "
        "which draws light and dark lines over it, at a higher resolution as wide as at the console's.",
        see_through_models_options,
        SeeThroughModels::Smooth
    );
    // Called on load too. The Graphics tab also calls it for a change it only previews, which is left out: the setting
    // acts on load and on Apply, as the stock options do.
    graphics.add_option_change_callback(see_through_models_option,
        [](recomp::config::ConfigValueVariant cur_value, recomp::config::ConfigValueVariant,
           recomp::config::OptionChangeContext change_context) {
            if (change_context != recomp::config::OptionChangeContext::Temporary) {
                see_through_smooth.store(
                    static_cast<SeeThroughModels>(std::get<uint32_t>(cur_value)) == SeeThroughModels::Smooth,
                    std::memory_order_relaxed);
            }
        });
    recompui::config::create_sound_tab();
    recompui::config::create_mods_tab();
    mp_netplay::add_settings_tab();
    recompui::config::finalize();
}
