// The developers' overlay (port/include/port/overlay.h): ` (the backtick) opens a menu bar and the Settings window,
// and so does F1 (Shift+F1 on the Vulkan presenter, where F1 is the player menu's: port/include/port/player_ui.h,
// which this passes events to first),
// drawn with Dear ImGui (third_party/imgui) over the game's picture, on the window's SDL_Renderer or by
// the Vulkan presenter (port/platform/present_vk.cpp, --presenter vulkan) with ImGui's Vulkan backend. The
// pages (the table `pages`): Developer, for testing, and General (the overlay's own size, the settings file). The
// settings players change are the player menu's (port/ui/), not this overlay's.
//
// While it is open the keyboard, the mouse and the controller go to it, not to the game; the game
// runs on unless the player menu's "Pause while open" is on (port/platform/kernel.c holds it).
// Settings are kept in settings.json (port/overlay/settings.c). Everything here runs on the game's
// thread, at the vblank (port_pad_poll's events, port_video_present's drawing).
//
// KF4_OVERLAY_SHOT=page@vblank,... opens the overlay on that page at that vblank, even with a pad
// script, and writes the window's whole picture a few vblanks later as overlay_<page>.png in
// --dump-dir: pictures of each page, for checking it draws, without anyone at the screen. ui-<tab>[:keys] opens the
// player menu (port/include/port/player_ui.h) on that tab instead and presses those keys once
// (ui-display:down.down.confirm), written as overlay_ui-<tab>[:keys].png.
#include <SDL3/SDL.h>

#include <atomic>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <random>
#include <array>
extern "C" {
#include "port/wall_spline.h"
}
#include <string>
#include <vector>

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#ifdef KF4_HAVE_VULKAN_PRESENTER
#include "backends/imgui_impl_vulkan.h"
#endif
#include "imgui.h"
#include "item_catalog.h"

#include "automap_view.h" // the automap mod
#include "profiler.h"     // Shift+P
#include "update_badge.h" // a new release, found by the launcher

extern "C" {
#include "port/antialias.h"
#include "port/adaptive_sync.h"
#include "port/audio.h"
#include "port/automap.h"
#include "port/character_editor.h"
#include "port/magic_editor.h"
#include "port/data_editor.h"
#include "port/hands.h"
#include "port/cheats.h"
#include "port/cinematic.h"
#include "port/controls.h"
#include "port/twin_stick.h"
#include "port/walk_keys.h"
#include "port/debug.h"
#include "port/overlay.h"
#include "port/player_ui.h"
#include "port/platform.h"
#include "port/present_vk.h"
#include "port/host.h"
#include "port/live_settings.h"
#include "port/quicksave.h"
#include "port/render.h"
#include "port/savestate.h"
#include "port/settings.h"
#include "port/stats.h"
#include "port/teleport.h"
#include "port/floor_plan.h"
#include "port/generated_geometry.h"
#include "port/generated_environment.h"
#include "port/generated_map_image.h"
#include "port/generated_model.h"
#include "port/floor_smoothing.h"
#include "port/floor_zones.h"
#include "port/generated_map_sections.h"
#include "gsn_vram.h"
const char *Automap_CreatureName(int record);
}

namespace {

const ImVec4 colour_note(0.95f, 0.8f, 0.45f, 1.0f);
const ImVec4 colour_good(0.55f, 0.85f, 0.55f, 1.0f);

SDL_Window *window;
SDL_Renderer *renderer; // NULL on the Vulkan presenter
bool ready;
bool drawn; // the Vulkan presenter: this vblank's draw lists are ImGui's draw data
bool overlay_open;
// ImGui's WantTextInput at the last frame drawn (the drawing thread), for the game's thread
std::atomic<bool> imgui_typing{false};
bool show_settings = true;
bool show_about;
int page; // an index in `pages`
float applied_scale = 1.0f; // the layout's scale: the slider's value, taken when it is let go, times the screen's
float applied_ui_scale = 1.0f; // the slider's value in applied_scale
std::string ini_path;
Uint32 toast_until;
const char *(*toast_text)(void) = port_state_message; // the message the toast shows

// the Developer page's rates, sampled once a second
struct Rates {
    double wall;
    uint64_t vblanks;
    unsigned frames;
    PortStats stats;
};
Rates last_sample;
double vblanks_per_second, frames_per_second;
double vu1_ms, gif_ms, vsync_ms, vu1_runs, vu1_insns;

// KF4_OVERLAY_SHOT
struct Shot {
    int page;
    uint64_t vblank;
    std::string ui_tab; // ui-<tab>: the player menu (port/include/port/player_ui.h) open on that tab
};
std::vector<Shot> shots;
size_t shot_next;
bool shot_mode;

// ---- Looks ---------------------------------------------------------------------------------------
void load_font() {
    ImGuiIO &io = ImGui::GetIO();
    static const char *const candidates[] = {
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
    };
    for (const char *path : candidates) {
        if (FILE *file = std::fopen(path, "rb")) {
            std::fclose(file);
            if (io.Fonts->AddFontFromFileTTF(path, 18.0f))
                return;
        }
    }
    io.Fonts->AddFontDefault();
}

// Windows' display scaling (150% is 1.5), as the window is in the screen's own pixels
// (port/platform/video.c); 1 elsewhere
float screen_scale() {
#ifdef _WIN32
    float scale = window != NULL ? SDL_GetWindowDisplayScale(window) : 0.0f;
    if (scale > 1.0f)
        return scale;
#endif
    return 1.0f;
}

void apply_style() {
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsDark();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg].w = 0.94f;
    applied_ui_scale = port_settings.ui_scale;
    applied_scale = applied_ui_scale * screen_scale();
    style.ScaleAllSizes(applied_scale);
    style.FontScaleMain = applied_scale;
}

void tooltip(const char *text) {
    ImGui::SetItemTooltip("%s", text);
}

// ---- Opening and closing -------------------------------------------------------------------------
void set_open(bool value) {
    if (overlay_open == value)
        return;
    overlay_open = value; // (the game's input and the mouse follow: port_overlay_holds_input)
    if (overlay_open) {
        port_player_ui_show(nullptr); // one menu at a time: the player menu closes under this one
    } else {
        port_controls_listen_cancel();
        port_settings_save();
    }
}

void changed() {
    port_settings_changed();
}

// The PS2 picture fixes the player menu has not (Graphics > PS2 video has the others): paraLLEl-GS's scanout's two,
// each on by default (Developer > Renderer, --renderer gs only)
void ps2_picture_section() {
    if (port_options.renderer != PORT_RENDERER_GS)
        return;
    PortSettings &s = port_settings;
    ImGui::TextUnformatted("paraLLEl-GS's scanout");
    struct Switch {
        const char *label;
        const char *tip;
        int *setting;
        int *option;
    } switches[] = {
        {"Undo the blur of blended fields (anti-blur)",
         "On: undoes the blur of a game that blends its two read circuits.\nOff: keeps it, as on a TV. "
         "(--no-anti-blur)",
         &s.anti_blur, &port_options.anti_blur},
        {"Picture width follows the game's (adapt width)",
         "On: the picture is scanned out at the game's width.\nOff: at the TV's width. (--no-adapt-width)",
         &s.adapt_width, &port_options.adapt_width},
    };
    for (Switch &item : switches) {
        bool value = *item.option != 0;
        if (ImGui::Checkbox(item.label, &value)) {
            *item.setting = *item.option = value;
            changed();
        }
        tooltip(item.tip);
        if (*item.option != *item.setting) {
            ImGui::SameLine();
            ImGui::TextColored(colour_note, "(off for this run: command line)");
        }
    }
}

void key_name(int action, char *out, size_t size) {
    port_controls_binding_label(port_controls_binding(action, 0), out, size);
}

// Save states (Developer): the whole running game, exact but for this build only
void save_states_section() {
    PortSettings &s = port_settings;
    char save_key[64], load_key[64];

    if (!ImGui::CollapsingHeader("Save states"))
        return;
    key_name(ACTION_QUICK_SAVE, save_key, sizeof(save_key));
    key_name(ACTION_QUICK_LOAD, load_key, sizeof(load_key));
    ImGui::TextWrapped("A save state is the whole running game, written to a file and read back: exact, but it "
                       "loads only in the build that made it, so an update makes it useless. %s saves to the "
                       "quick slot and %s loads it (Controls rebinds them).",
                       save_key, load_key);
    ImGui::Spacing();
    if (ImGui::BeginTable("slots", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Slot", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Saved", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableHeadersRow();
        for (int slot = 0; slot < 10; slot++) {
            char label[48];
            char when[64] = "empty";
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (slot == 0)
                std::snprintf(label, sizeof(label), "Quick slot");
            else
                std::snprintf(label, sizeof(label), "Slot %d", slot);
            if (ImGui::Selectable(label, s.save_slot == slot, ImGuiSelectableFlags_SpanAllColumns)) {
                s.save_slot = slot;
                changed();
            }
            ImGui::TableNextColumn();
            if (port_state_exists(slot)) {
                time_t time = (time_t)port_state_time(slot);
                struct tm *local = std::localtime(&time);
                if (local != nullptr)
                    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", local);
                else
                    std::snprintf(when, sizeof(when), "saved");
                ImGui::TextUnformatted(when);
            } else {
                ImGui::TextDisabled("%s", when);
            }
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    char button[48];
    std::snprintf(button, sizeof(button), "Save to %s", s.save_slot == 0 ? "the quick slot" : "the slot");
    if (ImGui::Button(button))
        port_state_request_save(s.save_slot);
    ImGui::SameLine();
    ImGui::BeginDisabled(!port_state_exists(s.save_slot));
    if (ImGui::Button("Load it"))
        port_state_request_load(s.save_slot);
    ImGui::EndDisabled();
    if (port_overlay_paused())
        ImGui::TextColored(colour_note, "The game is paused: a request is taken when the overlay closes.");
    ImGui::Spacing();
    ImGui::TextDisabled("%s", port_state_message());
}

// ---- Debug ---------------------------------------------------------------------------------------
void sample_rates() {
    double now = port_wall_seconds();
    double span = now - last_sample.wall;
    PortGameReadout game;

    if (span < 1.0)
        return;
    kf4_game_readout(&game);
    uint64_t vblanks = port_vblank_count();
    PortStats stats = port_stats;
    if (last_sample.wall > 0.0) {
        double per_second = port_ticks_per_second();
        vblanks_per_second = (double)(vblanks - last_sample.vblanks) / span;
        frames_per_second = (double)(game.frame - last_sample.frames) / span;
        vu1_ms = (double)(stats.vu1_ticks - last_sample.stats.vu1_ticks) / per_second * 1000.0 / span;
        gif_ms = (double)(stats.gif_ticks - last_sample.stats.gif_ticks) / per_second * 1000.0 / span;
        vsync_ms = (double)(stats.vsync_ticks - last_sample.stats.vsync_ticks) / per_second * 1000.0 / span;
        vu1_runs = (double)(stats.vu1_runs - last_sample.stats.vu1_runs) / span;
        vu1_insns = (double)(stats.vu1_insns - last_sample.stats.vu1_insns) / span;
    }
    last_sample.wall = now;
    last_sample.vblanks = vblanks;
    last_sample.frames = game.frame;
    last_sample.stats = stats;
}

std::string bug_report() {
    char line[512];
    std::string text = std::string(update_badge_version_line()) + " (King's Field IV PC port)\n";

    std::snprintf(line, sizeof(line), "vblank %llu, %.1f pictures/s, %.2f vblanks/s, %.1f game frames/s\n",
                  (unsigned long long)port_vblank_count(), port_video_pictures_per_second(), vblanks_per_second, frames_per_second);
    text += line;
    kf4_game_state(line, sizeof(line));
    text += line;
    text += "\n";
    std::snprintf(line, sizeof(line),
                  "options: unpaced=%d game_speed=%.2f fov=%d deinterlace=%d progressive=%d anti_blur=%d adapt_width=%d "
                  "no_audio=%d device_clock=%d\n",
                  port_options.fast, (double)port_game_speed(), port_options.fov, port_options.deinterlace,
                  port_options.progressive, port_options.anti_blur, port_options.adapt_width, port_options.no_audio,
                  port_audio_device_clock());
    text += line;
    std::snprintf(line, sizeof(line),
                  "renderer: %s scale=%d (%dx) widescreen=%d sharper_widescreen=%d native_draw=0x%x frame_rate=%d "
                  "draw_distance=%d sky=%d presenter=%d\n",
                  port_options.renderer == PORT_RENDERER_GS ? "gs" : port_options.renderer == PORT_RENDERER_PC ? "pc" : "scene",
                  port_options.native_scale,
                  port_gs_native_scale(), port_options.widescreen, port_options.native_widescreen,
                  port_options.native_draw, port_options.frame_rate, port_options.draw_distance, port_options.native_sky,
                  port_video_presenter());
    text += line;
    return text;
}

// Native draw's kinds (docs/port/NATIVE_DRAW.md): the game's 3D drawn by the PC renderer's shaders, or each kind by
// VU1 and its packets as on the PS2, one by one
void native_draw_kinds() {
    static const struct {
        const char *name;
        int bits;
        const char *what;
    } kinds[] = {{"Map", PORT_ND_MAP, "The map's own geometry (Map_DrawRecords, Map_DrawLateRecords) but the sky."},
                 {"Sky", PORT_ND_SKY, "The sky's dome (the map record with flag bit 31), drawn as Display's Sky says."},
                 {"Items", PORT_ND_ITEMS, "The items lying in the maps (MapItem_DrawAll)."},
                 {"Picked item", PORT_ND_PICKED, "The item being picked up, after its depth clear."},
                 {"Map objects", PORT_ND_OBJECTS, "Doors, chests, levers ... (Model_DrawPosedWithAlpha, MapObject_DrawAll)."},
                 {"Creatures", PORT_ND_SKINNED, "Enemies and NPCs (Entity_DrawAll, the draw list)."},
                 {"Arm", PORT_ND_ARM, "The arm, the held weapon and its trail (Player_DrawArm)."},
                 {"Gold", PORT_ND_GOLD, "The gold lying in the maps (Gold_Draw, the draw list)."},
                 {"Effects", PORT_ND_EFFECTS, "Fire, glows, magic (the draw list's effects, VU1 program 0x700)."},
                 {"Shadows", PORT_ND_SHADOWS, "The creatures' shadows (Entity_DrawPoolModels, VU1 program 0x5A0)."},
                 {"Water", PORT_ND_WATER, "The reflection's rippled water on maps 008, 009 and 014 (Wobble_DrawRippledModel)."},
                 {"Screen passes", PORT_ND_PASSES,
                  "The brightness, tints, fills and fades, the flicker filter, the frame before, haze, the wobble."}};
    const int drawable = port_gs_native_kinds();
    if (drawable == 0) {
        ImGui::TextDisabled("Native draw: needs the PC renderer.");
        return;
    }
    ImGui::TextUnformatted("Native draw: the game's 3D by the renderer's own shaders");
    tooltip("On (every kind, the default): the game's 3D is drawn by the PC renderer's vertex shaders doing VU1's\n"
            "maths; between the game's frames moving models move smoothly. A kind turned off is drawn as on the\n"
            "PS2: VU1 and its packets. All on or all off is saved; a choice of kinds is for this run.\n"
            "(--native-draw on|off|KINDS)");
    int kinds_on = port_options.native_draw;
    int shown = 0;
    ImGui::PushID("native_draw"); // (the kinds' labels, "Map" above all, also name widgets elsewhere in the window)
    for (const auto &k : kinds) {
        if ((drawable & k.bits) == 0)
            continue;
        if (shown++ % 5 != 0)
            ImGui::SameLine();
        bool on = (kinds_on & k.bits) != 0;
        if (ImGui::Checkbox(k.name, &on))
            kinds_on = on ? kinds_on | k.bits : kinds_on & ~k.bits;
        tooltip(k.what);
    }
    ImGui::PopID();
    if (ImGui::Button("All (the default)"))
        kinds_on = drawable;
    ImGui::SameLine();
    if (ImGui::Button("None (the PS2's way)"))
        kinds_on = 0;
    if (kinds_on != port_options.native_draw)
        port_live_set(PORT_LIVE_NATIVE_DRAW, kinds_on);
    ImGui::TextDisabled("Not drawn natively yet: the water's ripple and the screen passes (VU1's way).");
    if (port_options.native_draw)
        ImGui::TextDisabled("%llu draws queued, %llu lost, %llu meshes held, %llu parsed", (unsigned long long)rd_stats.draws,
                            (unsigned long long)rd_stats.lost, (unsigned long long)rd_stats.meshes_held,
                            (unsigned long long)rd_stats.meshes_parsed);
}

// The renderer, for testing (docs/port/PC_RENDERER.md): who draws this run, native draw's kinds, the presenter, and
// the settings the PC renderer does not apply yet
void renderer_section() {
    if (!ImGui::CollapsingHeader("Renderer"))
        return;
    if (port_options.renderer == PORT_RENDERER_GS)
        ImGui::TextColored(colour_note, "This run: paraLLEl-GS (--renderer gs), the exact GS, to compare pictures with.");
    else
        ImGui::TextUnformatted("This run: the PC renderer.");
    tooltip("The PC renderer is the one players get. --renderer gs runs paraLLEl-GS instead, the accurate GS\n"
            "emulator, to compare pictures against; it is never chosen here or in settings.json.");
    native_draw_kinds();
    ImGui::Spacing();
    static const char *const presenters[] = {"SDL_Renderer (sdl)", "Vulkan, on the renderer's device (vulkan, the default)"};
    int presenter = port_video_presenter();
    if (port_options.presenter == PORT_PRESENTER_VULKAN && presenter != PORT_PRESENTER_VULKAN)
        ImGui::Text("Presenter this run: %s (vulkan %s)", presenters[presenter],
                    port_options.renderer == PORT_RENDERER_GS ? "needs the PC renderer" : "did not start");
    else
        ImGui::Text("Presenter this run: %s", presenters[presenter]);
    int next_presenter = port_settings.presenter;
    if (ImGui::Combo("Presenter, from the next start", &next_presenter, presenters, 2)) {
        port_settings.presenter = next_presenter;
        port_settings_changed();
    }
    tooltip("How the picture reaches the window. SDL_Renderer copies each picture through the CPU into\n"
            "a texture. Vulkan presents on the renderer's own device: the picture goes to\n"
            "the window without leaving the GPU (faster, most of all at higher resolutions). Vulkan needs\n"
            "the PC renderer (not --renderer gs); without it, or if it fails, the window is\n"
            "SDL_Renderer's. --presenter on the command line wins over this.");
    ImGui::Spacing();
    ps2_picture_section();
}

// The debugging tools (port/include/port/debug.h): files for a bug report, in the captures folder
void debug_tools() {
    char keys[3][64];
    const int actions[3] = {ACTION_GS_CAPTURE, ACTION_STATE_DUMP, ACTION_AUDIO_TAIL};
    for (int i = 0; i < 3; i++)
        port_controls_binding_label(port_controls_binding(actions[i], 0), keys[i],
                                    sizeof(keys[i]));

    if (!ImGui::CollapsingHeader("Debugging tools"))
        return;
    ImGui::BeginDisabled(!port_gs_enabled() || port_debug_gs_capture_busy());
    if (ImGui::Button("GS frame capture"))
        port_debug_request_gs_capture();
    ImGui::EndDisabled();
    tooltip("The GS's and VU1's state and everything drawn in the next two vblanks, for kf4-gsreplay\n"
            "(docs/port/README.md, \"Debugging\"). Any build reads it.");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", keys[0]);
    ImGui::SameLine();
    if (ImGui::Button("Game state dump"))
        port_debug_write_state_dump();
    tooltip("The map, the player, the entities and map objects near, the story's flags and the last\n"
            "events, as JSON.");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", keys[1]);
    ImGui::SameLine();
    if (ImGui::Button("Last 20 s of sound"))
        port_debug_write_audio_tail();
    tooltip("The sound as the game made it (before the volume), as a WAV.");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", keys[2]);
#ifdef KF4_HAVE_VULKAN_PRESENTER
    // the flash recorder (port/include/port/present_vk.h): the last pictures shown, kept on the GPU
    {
        char key[64];
        port_controls_binding_label(port_controls_binding(ACTION_FLASH_RECORD, 0), key, sizeof(key));
        bool on = port_options.flash_seconds > 0;
        if (ImGui::Checkbox("Flash recorder", &on))
            port_options.flash_seconds = on ? 2.0f : 0.0f;
        tooltip("Keeps the last 2 seconds of pictures shown (each scaled to 540 rows) on the GPU. Its key\n"
                "writes them as numbered PNGs into a folder of their own in the captures folder, with a GS\n"
                "capture of the next vblanks, a quick save and a save state: press it right after seeing a\n"
                "picture flash wrong. tools/flash_find.py finds the pictures that differ from both\n"
                "neighbours. Costs one small copy a picture (--flash-recorder SECONDS,HEIGHT). Not saved.");
        ImGui::SameLine();
        ImGui::BeginDisabled(!on);
        if (ImGui::Button("Write the last pictures"))
            port_debug_flash_record();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", key);
        int pictures, width, height;
        double megabytes;
        bool writing = port_vk_flash_info(&pictures, &width, &height, &megabytes) != 0;
        if (on && width > 0)
            ImGui::TextDisabled("%s%d pictures of %d x %d kept (%.0f MB of GPU memory)", writing ? "writing; " : "", pictures,
                                width, height, megabytes);
    }
#endif
    ImGui::TextWrapped("Folder: %s", port_debug_folder());
    ImGui::TextWrapped("%s", port_debug_message());
}

// Teleport (port/include/port/teleport.h): any map, at a place read from its file, keeping the progress
void teleport_section() {
    static int map_index = -1;
    static int place = 0;
    static int places_for = -1; // the map `places` is of
    static int place_count = 0;
    static PortTeleportPlace places[PORT_TELEPORT_PLACES];
    int count = port_teleport_map_count();

    if (!ImGui::CollapsingHeader("Teleport"))
        return;
    if (count == 0) {
        ImGui::TextDisabled("No maps found on the disc.");
        return;
    }
    if (map_index < 0 || map_index >= count) {
        // the map the player is in, to start with
        PortGameReadout game;
        kf4_game_readout(&game);
        map_index = 0;
        for (int i = 0; i < count; i++)
            if (port_teleport_map(i) == (game.map_tag & 0xFF))
                map_index = i;
    }
    int map = port_teleport_map(map_index);
    char label[96];
    std::snprintf(label, sizeof(label), "%03d %s", map, port_teleport_map_name(map));
    if (ImGui::BeginCombo("Map", label, ImGuiComboFlags_HeightLarge)) {
        for (int i = 0; i < count; i++) {
            int m = port_teleport_map(i);
            std::snprintf(label, sizeof(label), "%03d %s", m, port_teleport_map_name(m));
            if (ImGui::Selectable(label, i == map_index)) {
                map_index = i;
                place = 0;
            }
            if (i == map_index)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    map = port_teleport_map(map_index);
    if (places_for != map) {
        place_count = port_teleport_places(map, places);
        places_for = map;
    }
    if (place >= place_count)
        place = 0;
    if (place_count > 0) {
        std::snprintf(label, sizeof(label), "%d: %s", place, places[place].label);
        if (ImGui::BeginCombo("Place", label)) {
            for (int i = 0; i < place_count; i++) {
                std::snprintf(label, sizeof(label), "%d: %s (%.0f, %.0f, %.0f)", i, places[i].label,
                              places[i].position[0], places[i].position[1], places[i].position[2]);
                if (ImGui::Selectable(label, i == place))
                    place = i;
            }
            ImGui::EndCombo();
        }
        tooltip("start: where the map puts you when you arrive without a door or stairs.\n"
                "item N: where one of the map's own items lies.\n"
                "floor N: the middle of a large floor (N is the map record it belongs to).\n"
                "You are put on the floor under the place.");
    }
    ImGui::BeginDisabled(place_count == 0);
    if (ImGui::Button("Teleport##go"))
        port_teleport_request(map, place);
    ImGui::EndDisabled();
    tooltip("Restarts the game on that map, as loading a save does, with your items, stats and the\n"
            "world's flags as they are now. Taken in play, like a quick load. A map you would not\n"
            "reach yet may not work as it does in a real playthrough.");
    ImGui::SameLine();
    ImGui::TextDisabled("--teleport %d:%d", map, place);
    if (port_overlay_paused())
        ImGui::TextColored(colour_note, "The game is paused: the teleport is taken when the overlay closes.");
    ImGui::TextDisabled("%s", port_quick_message());
}

// ---- Developer -----------------------------------------------------------------------------------
void speed_section() {
    if (!ImGui::CollapsingHeader("Speed", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    ImGui::Text("Pictures shown: %.1f a second", port_video_pictures_per_second());
    tooltip("The new pictures the window presented, whichever thread showed them (the game's, or the\n"
            "pictures between's own at --frame-rate above 60).");
    ImGui::Text("Vblanks: %.2f a second (%.0f%% of the PS2's 59.94)", vblanks_per_second,
                vblanks_per_second * 100.0 / 59.94);
    ImGui::Text("Game frames: %.1f a second", frames_per_second);
    bool stats = port_options.stats != 0;
    if (ImGui::Checkbox("Count VU1's, the GIF's and the scanout's time (--stats)", &stats))
        port_options.stats = stats;
    tooltip("Counts the time spent running VU1, handing packets to the GS and scanning out.\nIt costs a little "
            "time itself, so it is off unless asked for.");
    if (port_options.stats) {
        ImGui::Text("VU1: %.1f ms a second, %.0f runs, %.2f M instructions", vu1_ms, vu1_runs, vu1_insns / 1e6);
        ImGui::Text("GIF hand-off: %.1f ms a second    Scanout: %.1f ms a second", gif_ms, vsync_ms);
        ImGui::TextDisabled("VU1 cycles %llu, PATH1 hash %016llx", (unsigned long long)port_stats.vu1_cycles,
                            (unsigned long long)port_stats.path1_hash);
    }
}

void game_section() {
    PortGameReadout game;
    kf4_game_readout(&game);

    if (!ImGui::CollapsingHeader("Game", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    ImGui::Text("Map: %03d %s (tag %02X, slot %d)%s", game.map_tag & 0xFF, port_teleport_map_name(game.map_tag & 0xFF),
                game.map_tag & 0xFF, game.map_slot, game.map_loaded ? "" : " (not loaded)");
    ImGui::Text("Position: %.2f, %.2f, %.2f   heading %.3f", game.x, game.y, game.z, game.heading);
    ImGui::Text("HP %d / %d    MP %d / %d    Level %d    Gold %d", game.hp, game.hp_max, game.mp, game.mp_max,
                game.level, game.gold);
    ImGui::TextDisabled("Frame %u   vblank %llu   status %08X   menu %d", game.frame,
                        (unsigned long long)port_vblank_count(), game.status, game.menu);
    ImGui::Spacing();
    if (ImGui::Button("Copy for a bug report"))
        ImGui::SetClipboardText(bug_report().c_str());
    tooltip("Copies the numbers above, the map and position, and this run's options.");
}

// Changes to type records affect future calculations; live HP is edited separately below.
struct CharacterByteEdit { int original, value; };
std::map<int, CharacterByteEdit> character_edits;
const int character_offsets[PORT_CHR_FIELD_COUNT] = {0x0A, 0x0E, 0xC0, 0xD2, 0xE6, 0xE8, 0x230, 0x232, 0x236};
const int character_widths[PORT_CHR_FIELD_COUNT] = {2, 2, 4, 1, 2, 2, 2, 2, 1};

void remember_character_bytes(int record, int offset, int width) {
    for (int i = 0; i < width; ++i) {
        int value;
        if (!port_character_read_byte(record, offset + i, &value)) continue;
        int key = record * 0x450 + offset + i;
        if (character_edits.find(key) == character_edits.end())
            character_edits[key] = {value, value};
    }
}

void refresh_character_bytes(int record, int offset, int width) {
    for (int i = 0; i < width; ++i) {
        int value;
        if (port_character_read_byte(record, offset + i, &value))
            character_edits[record * 0x450 + offset + i].value = value;
    }
}

std::string preset_path(const char *editor,const char *name) {
    return (std::filesystem::path(port_data_dir()) / "editor_presets" / editor /
            (std::string(name)+".txt")).string();
}

bool valid_preset_name(const char *name) {
    if(!name[0])return false;
    for(const unsigned char *p=(const unsigned char *)name;*p;p++)
        if(!std::isalnum(*p)&&*p!=' '&&*p!='-'&&*p!='_')return false;
    return true;
}
bool contains_text_ignore_case(const std::string &value,const char *needle){
    return std::search(value.begin(),value.end(),needle,needle+std::strlen(needle),
        [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);})!=value.end();
}

void preset_name_controls(const char *editor,char *name,size_t capacity){
    ImGui::InputText("Preset name",name,capacity);
    std::filesystem::path folder=std::filesystem::path(port_data_dir())/"editor_presets"/editor;
    std::vector<std::string> names;
    std::error_code error;
    for(std::filesystem::directory_iterator it(folder,error),end;!error&&it!=end;it.increment(error)){
        if(!it->is_regular_file(error)||it->path().extension()!=".txt")continue;
        std::string stem=it->path().stem().string();
        if(valid_preset_name(stem.c_str()))names.push_back(stem);
    }
    std::sort(names.begin(),names.end());
    if(ImGui::BeginCombo("Saved presets",names.empty()?"No saved presets":name)){
        for(const auto &option:names)if(ImGui::Selectable(option.c_str(),option==name))
            std::snprintf(name,capacity,"%s",option.c_str());
        ImGui::EndCombo();
    }
}

bool ensure_preset_folder(const std::string &path) {
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    return !error;
}

int reset_character_edits(int record) {
    int restored = 0;
    for (auto it = character_edits.begin(); it != character_edits.end();) {
        if (record >= 0 && it->first / 0x450 != record) { ++it; continue; }
        if (port_character_write_byte(it->first / 0x450, it->first % 0x450, it->second.original)) {
            ++restored;
            it = character_edits.erase(it);
        } else ++it;
    }
    return restored;
}

void character_reset_controls(int record) {
    static std::string message;
    if (ImGui::Button("Reset current character"))
        message = "Restored " + std::to_string(reset_character_edits(record)) + " character bytes.";
    ImGui::SameLine();
    if (ImGui::Button("Reset all characters"))
        message = "Restored " + std::to_string(reset_character_edits(-1)) + " character bytes.";
    if (!message.empty()) ImGui::TextUnformatted(message.c_str());
}

void character_preset_controls() {
    static std::string message;
    static char name[96]="character-preset";
    preset_name_controls("character_editor",name,sizeof(name));
    const bool valid=valid_preset_name(name);
    if(!valid)ImGui::TextDisabled("Use letters, numbers, spaces, hyphens, or underscores for the preset name.");
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Save preset")) {
        std::string path = preset_path("character_editor",name);
        FILE *file = ensure_preset_folder(path) ? std::fopen(path.c_str(), "w") : nullptr;
        if (!file) message = "Could not write the preset.";
        else {
            std::fprintf(file, "KF4_CHARACTER_PRESET 1\n");
            for (const auto &entry : character_edits)
                if (entry.second.value != entry.second.original)
                    std::fprintf(file, "%d %d %d\n", entry.first / 0x450,
                                 entry.first % 0x450, entry.second.value);
            message = std::fclose(file) == 0 ? "Preset saved." : "Preset write failed.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load preset")) {
        std::string path = preset_path("character_editor",name);
        FILE *file = std::fopen(path.c_str(), "r");
        char header[80];
        if (!file) message = "No preset found.";
        else if (!std::fgets(header, sizeof(header), file) ||
                 std::strcmp(header, "KF4_CHARACTER_PRESET 1\n") != 0) message = "Invalid preset header.";
        else {
            int record, offset, value, applied = 0;
            while (std::fscanf(file, "%d %d %d", &record, &offset, &value) == 3) {
                remember_character_bytes(record, offset, 1);
                if (port_character_write_byte(record, offset, value)) {
                    refresh_character_bytes(record, offset, 1);
                    ++applied;
                }
            }
            message = "Applied " + std::to_string(applied) + " preset bytes.";
        }
        if (file) std::fclose(file);
    }
    ImGui::EndDisabled();
    if (!message.empty()) ImGui::TextUnformatted(message.c_str());
}

void character_loader_section() {
    if (!ImGui::CollapsingHeader("Character Data Transfer")) return;
    if (!port_character_ready()) {
        ImGui::TextDisabled("Load a game and a map to transfer character parameters.");
        return;
    }
    static int source = 0, destination = 1;
    static std::string message;
    auto select_record = [](const char *label, int &record) {
        char preview[96];
        std::snprintf(preview, sizeof(preview), "%d: %s", record, port_character_name(record));
        if (ImGui::BeginCombo(label, preview, ImGuiComboFlags_HeightLarge)) {
            for (int id = 0; id < PORT_CHARACTER_COUNT; ++id) {
                char option[96];
                std::snprintf(option, sizeof(option), "%d: %s", id, port_character_name(id));
                if (ImGui::Selectable(option, record == id)) record = id;
                if (record == id) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    };
    select_record("Source character", source);
    select_record("Destination character", destination);
    ImGui::TextDisabled("Transfers all 0x450 bytes, including fields without named controls.");
    ImGui::BeginDisabled(source == destination);
    if (ImGui::Button("Copy source to destination")) {
        remember_character_bytes(destination, 0, 0x450);
        if (port_character_transfer(source, destination, 0)) {
            refresh_character_bytes(destination, 0, 0x450);
            message = "Copied complete character record into destination.";
        } else message = "Could not copy character record.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Swap both characters")) {
        remember_character_bytes(source, 0, 0x450);
        remember_character_bytes(destination, 0, 0x450);
        if (port_character_transfer(source, destination, 1)) {
            refresh_character_bytes(source, 0, 0x450);
            refresh_character_bytes(destination, 0, 0x450);
            message = "Swapped both complete character records.";
        } else message = "Could not swap character records.";
    }
    ImGui::EndDisabled();
    if (source == destination) ImGui::TextDisabled("Choose two different character IDs.");
    if (!message.empty()) ImGui::TextUnformatted(message.c_str());
    ImGui::TextDisabled("Changes affect loaded parameters in memory. Existing spawns may need a map reload.");
}

/* The typed controls use the same byte access as presets and the advanced editor. */
int character_number(int record, int offset, int width, bool signed_word = false) {
    int value = 0, byte = 0;
    for (int i = 0; i < width; ++i) {
        if (!port_character_read_byte(record, offset + i, &byte)) return 0;
        value |= byte << (i * 8);
    }
    if (signed_word && width == 2 && value >= 0x8000) value -= 0x10000;
    return value;
}

void character_number_field(int record, const char *label, int offset, int width,
                            int low = 0, int high = 65535) {
    int value = character_number(record, offset, width, low < 0);
    ImGui::PushID(offset);
    if (ImGui::InputInt(label, &value) && value >= low && value <= high) {
        remember_character_bytes(record, offset, width);
        bool okay = true;
        for (int i = 0; i < width; ++i)
            okay = port_character_write_byte(record, offset + i, (value >> (8 * i)) & 255) && okay;
        if (okay) refresh_character_bytes(record, offset, width);
    }
    ImGui::PopID();
}

void character_angle_field(int record, const char *label, int offset) {
    character_number_field(record, label, offset, 2);
    ImGui::SameLine();
    ImGui::TextDisabled("%.2f deg", character_number(record, offset, 2) * (360.0 / 65535.0));
}

void character_float_field(int record, const char *label, int offset) {
    uint32_t bits = 0;
    for (int i = 0; i < 4; ++i) bits |= uint32_t(character_number(record, offset + i, 1)) << (8 * i);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    ImGui::PushID(offset);
    if (ImGui::InputFloat(label, &value, 0, 0, "%.4f") && std::isfinite(value)) {
        std::memcpy(&bits, &value, sizeof(bits));
        remember_character_bytes(record, offset, 4);
        for (int i = 0; i < 4; ++i)
            port_character_write_byte(record, offset + i, (bits >> (8 * i)) & 255);
        refresh_character_bytes(record, offset, 4);
    }
    ImGui::PopID();
}

const char *character_spell_name(int id) {
    static const char *groups[] = {
        "FireBall", "FireWall", "FlameBreath", "Immolate", "FlameStrike",
        "EarthHeal", "Upheaval", "EarthLeach", "Volcannon", "MeteorCascade",
        "WindCutter", "LifeShield", "IceClad", "Tornado", "Freeze",
        "Purity", "EndureFire", "Vortex", "Remedy", "Hydrosphere",
        "DivineLight", "Flash", "Retribution", "InvokeLightning", "Judgement",
        "ShadowSkin", "Eclipse", "RecklessStrength", "DriftingDeath", "DarkMatter"
    };
    static const char *special[] = {
        "BlackScar", "EarthQuake", "Tsunami", "CrystalineBlade", "SingleJudgment",
        "DarkDefiler", "TripleFang", "MoonLightSword", "Sparks"
    };
    static const char *enemy[] = {
        "SacrificialMaskFire", "PlayerArrow", "PlayerBolt", "PlayerWiddaArrow",
        "DarkCloud", "WebShot", "StoolPoison", "WebShotBoss", "ArrowCloseShot",
        "MinerVomit", "ReaperUpheaval", "AcidBreath", "StatueIceClad",
        "StatueUpheaval", "FireBreath", "SmallFireBall", "Arrow", "WiddaArrow",
        "DarkArrow", "LordImmolate", "QueenPoison", "SentinelSlice",
        "LavaLizardBreath", "FadinArrow", "DarkFlowerJuice1", "TrapWindCutter",
        "GoldenStatueOrb", "DarkerArrow", "BeetleBreath", "LivingArmorRepel",
        "GiantClubSmash", "GiantArmPoison", "EarthKingFrost", "EarthKingSmash",
        "MakaraBreath", "QueenOrb", "AquaLizardSpit", "KingLightning",
        "KingLightningTrap", nullptr, "MinionHellHoundFire", "MummyLightningStorm",
        "MummyTwirls", "MummyFlashShot", "MaliceDarkMark", "MaliceFireball",
        nullptr, nullptr, "FlameWave", "GenieBreath", "SorcererBurst",
        "IceGolemShard", "FireBall", "DarkPuppetOrb", "DarkBirdFireBall",
        "DarkBirdWindCutter", "SolCurseOrb", "LargeFlame", "DemonDarkMatter",
        "DemonFrost", "GiantShockwave", "FireElementalShot", "EarthElementalWave",
        "WindElementalCutter", "WindElementalTornado", "WaterElementalShot",
        "SuccubusSwipe", "SuccubusLightning", "SkullBreath", "DarkKnightLightning",
        "DarkKnightBeam", "DarkKnightEclipse", "MutantWallGas", "MutantCeilingGas",
        "LavaBirdDarkShot", "OnyxDarkFire", "BeetleCollapse", "SorcererArrowRain",
        "SpearTrap", "FadinArrow2", "ElementalDarkShot", "FadinArrow3",
        "SilenceBubbles", "WindyFaceGust", "DarkGas", "DarkFlowerJuice2"
    };
    static const char *traps[] = {"StrongSpearTrap", "ArrowTrap", "IceTrap", nullptr, nullptr,
                                  "WiddaFlameTrap", "BlueFlameLock", "LargeFlameTrap", "DarkTrap",
                                  "WeakSpearTrap", "Explosion", "FlameTrap", "PoisonTrap", "WeakArrowTrap"};
    if (id == 0) return "None";
    if (id >= 1 && id <= 90) {
        static char names[3][48];
        static int next;
        char *name = names[next++ % 3];
        std::snprintf(name, 48, "%s %d", groups[(id - 1) / 3], (id - 1) % 3 + 1);
        return name;
    }
    if (id >= 91 && id < 100) return special[id - 91];
    if (id >= 100 && id <= 110) {
        static char names[3][32]; static int next;
        char *name = names[next++ % 3];
        std::snprintf(name, 32, "GenericWeaponMagic%d", id - 99);
        return name;
    }
    if (id == 111) return "Sparks";
    if (id == 112) return "EarthHealVisual";
    if (id >= 124 && id <= 209) return enemy[id - 124];
    if (id == 222) return "PoisonGasVisual";
    if (id >= 242 && id <= 255) return traps[id - 242];
    return nullptr;
}

void character_spell_field(int record, const char *label, int offset) {
    int id = character_number(record, offset, 1);
    character_number_field(record, label, offset, 1, 0, 255);
    const char *name = character_spell_name(id);
    if (name) { ImGui::SameLine(); ImGui::TextDisabled("%s", name); }
    else if ((id >= 113 && id <= 123) || (id >= 210 && id <= 241) || id == 163 || id == 170 || id == 171 || id == 245 || id == 246) {
        ImGui::SameLine(); ImGui::TextDisabled("Unused in supplied catalog");
    }
}

void character_item_hint(int record, int offset) {
    const int id = character_number(record, offset, 2);
    if (const char *name = item_catalog_name(id)) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", name);
    }
}

static const char *const kElementNames[9] =
    {"Slash", "Hit", "Stab", "Fire", "Earth", "Wind", "Water", "Light", "Dark"};
static const char *const kStatusNames[6] =
    {"Poison", "Paralyze", "Dark", "Curse", "Slow", "Silence"};
static const char *const kEquipEffectNames[11] = {
    "None", "Unknown", "DamageHP", "IncreaseHP over time", "DecreaseHP over time", "IncreaseMP over time",
    "DecreaseMP over time", "IncreaseHP By Damage", "IncreaseMP By Damage",
    "IncreasePhysical", "IncreaseMagical"
};

void character_elements(int record, int base) {
    for (int i = 0; i < 9; ++i) character_number_field(record, kElementNames[i], base + i * 2, 2);
}

void character_statuses(int record, int base) {
    for (int i = 0; i < 6; ++i) character_number_field(record, kStatusNames[i], base + i * 2, 2);
}

void character_melee_attack(int record, int attack) {
    int base = 0x240 + attack * 0x88;
    char title[48]; std::snprintf(title, sizeof(title), "Melee attack %d", attack + 1);
    if (!ImGui::TreeNode(title)) return;
    character_number_field(record, "Probability", base, 1, 0, 100);
    character_number_field(record, "Turning speed", base + 1, 1, 0, 255);
    character_number_field(record, "Start frame", base + 2, 1, 0, 255);
    character_number_field(record, "Min start distance", base + 4, 2);
    character_number_field(record, "Max start distance", base + 6, 2);
    character_angle_field(record, "Start direction", base + 0x0A);
    for (int variant = 0; variant < 3; ++variant) {
        char variant_name[48]; std::snprintf(variant_name, sizeof(variant_name), "Damage variant %d", variant + 1);
        if (!ImGui::TreeNode(variant_name)) continue;
        int damage = base + 0x10 + variant * 0x28;
        if (ImGui::TreeNode("Element damage")) { character_elements(record, damage); ImGui::TreePop(); }
        if (ImGui::TreeNode("Status chances")) { character_statuses(record, damage + 0x12); ImGui::TreePop(); }
        character_number_field(record, "Knockback", damage + 0x1E, 2);
        character_number_field(record, "Range", damage + 0x20, 2);
        character_number_field(record, "Spread", damage + 0x22, 2);
        character_number_field(record, "Hit scan start frame", damage + 0x24, 2);
        character_number_field(record, "Hit scan end frame", damage + 0x26, 2);
        ImGui::TreePop();
    }
    ImGui::TreePop();
}

void character_projectile_attack(int record, int attack) {
    int base = 0x3D8 + attack * 0x1C;
    char title[48]; std::snprintf(title, sizeof(title), "Projectile attack %d", attack + 1);
    if (!ImGui::TreeNode(title)) return;
    character_number_field(record, "Probability", base, 1, 0, 100);
    character_number_field(record, "Aim turning speed", base + 1, 1, 0, 255);
    character_number_field(record, "Start frame", base + 2, 1, 0, 255);
    character_number_field(record, "Min start distance", base + 4, 2);
    character_number_field(record, "Max start distance", base + 6, 2);
    character_angle_field(record, "Start direction", base + 0x0A);
    static const char *parts[] = {"A", "B", "C"};
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(i);
        char label[48];
        std::snprintf(label, sizeof(label), "Projectile %s ID", parts[i]);
        character_spell_field(record, label, base + 0x10 + 4 * i);
        std::snprintf(label, sizeof(label), "Projectile %s firing mode", parts[i]);
        character_number_field(record, label, base + 0x11 + 4 * i, 1, 0, 255);
        std::snprintf(label, sizeof(label), "Projectile %s frame", parts[i]);
        character_number_field(record, label, base + 0x12 + 4 * i, 2);
        ImGui::PopID();
    }
    ImGui::TextDisabled("Firing mode: 0 head, 2 left head, 4 weapon hand, 8 offhand,");
    ImGui::TextDisabled("16 left foot stomp, 255 ground.");
    ImGui::TreePop();
}

void character_editor_section() {
    if (!ImGui::CollapsingHeader("Character Editor")) return;
    if (!port_character_ready()) {
        ImGui::TextDisabled("Load a game and a map to edit character parameters.");
        return;
    }
    static int record = 0, selected_spawn = -1;
    static char filter[96]={};
    static const char *labels[PORT_CHR_FIELD_COUNT] = {
        "Base HP", "Experience", "Movement scale", "Scale", "Physical defense",
        "Magical defense", "Maximum gold", "First drop item ID", "First drop chance (%)"
    };
    char selected_label[128];
    const char *selected_character=port_character_name(record);
    std::snprintf(selected_label,sizeof(selected_label),"%03d: %s",record,
                  selected_character?selected_character:"Unknown");
    if(ImGui::BeginCombo("chr.prm record ID",selected_label)){
        ImGui::InputTextWithHint("##character_search","Search ID or name",filter,sizeof(filter));
        for(int candidate=0;candidate<PORT_CHARACTER_COUNT;candidate++){
            char label[128];
            const char *candidate_name=port_character_name(candidate);
            std::snprintf(label,sizeof(label),"%03d: %s",candidate,
                          candidate_name?candidate_name:"Unknown");
            if(!contains_text_ignore_case(label,filter))continue;
            if(ImGui::Selectable(label,record==candidate))record=candidate;
        }
        ImGui::EndCombo();
    }
    const char *name = port_character_name(record);
    ImGui::Text("Record %d: %s", record, name ? name : "Unknown");
    ImGui::TextDisabled("Values change in memory, not on the disc.");
    character_preset_controls();
    character_reset_controls(record);
    for (int i = 0; i < PORT_CHR_FIELD_COUNT; ++i) {
        double current;
        if (!port_character_get(record, (PortCharacterField)i, &current)) continue;
        ImGui::PushID(i);
        if (i == PORT_CHR_MOVE_SPEED) {
            float value = (float)current;
            if (ImGui::InputFloat(labels[i], &value, 0, 0, "%.3f")) {
                remember_character_bytes(record, character_offsets[i], character_widths[i]);
                if (port_character_set(record, (PortCharacterField)i, value))
                    refresh_character_bytes(record, character_offsets[i], character_widths[i]);
            }
        } else {
            int value = (int)current;
            if (ImGui::InputInt(labels[i], &value)) {
                remember_character_bytes(record, character_offsets[i], character_widths[i]);
                if (port_character_set(record, (PortCharacterField)i, value))
                    refresh_character_bytes(record, character_offsets[i], character_widths[i]);
            }
        }
        ImGui::PopID();
    }
    ImGui::TextDisabled("First drop item: %s", item_catalog_name(character_number(record, 0x232, 2)) ?
                        item_catalog_name(character_number(record, 0x232, 2)) : "None / unknown ID");
    if (ImGui::TreeNode("Identity, collision and detection")) {
        character_number_field(record, "Model ID", 0x000, 2);
        character_number_field(record, "Behavior ID", 0x002, 2);
        character_number_field(record, "Collision width", 0x006, 2);
        character_number_field(record, "Collision height (world)", 0x008, 2);
        character_number_field(record, "Weight", 0x00C, 1, 0, 255);
        character_number_field(record, "Collision mode", 0x010, 1, 0, 255);
        character_number_field(record, "Special property", 0x011, 1, 0, 255);
        character_number_field(record, "Alert close contact range", 0x014, 1, 0, 255);
        character_number_field(record, "Alert rotation", 0x015, 1, 0, 255);
        character_number_field(record, "Alert distance", 0x018, 2);
        character_number_field(record, "Alert height", 0x01A, 2);
        character_angle_field(record, "Alert direction", 0x01E);
        character_number_field(record, "Collision length", 0x0CC, 2);
        character_number_field(record, "Collision height (player)", 0x0EE, 2);
        character_float_field(record, "Rotation acceleration", 0x058);
        character_float_field(record, "Rotation maximum", 0x05C);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Animations")) {
        for (int i = 0; i < 32; ++i) {
            ImGui::PushID(i);
            char label[48]; std::snprintf(label, sizeof(label), "Animation index %d", i);
            character_number_field(record, label, 0x060 + i, 1, 0, 255);
            std::snprintf(label, sizeof(label), "Animation speed %d", i);
            character_number_field(record, label, 0x080 + 2 * i, 2);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Defenses and drops")) {
        if (ImGui::TreeNode("Element defense percentages")) {
            character_elements(record, 0x0D4); ImGui::TreePop();
        }
        static const char *ailments[] = {"Poison", "Dark", "Slow", "Silence"};
        for (int i = 0; i < 4; ++i) {
            char label[48]; std::snprintf(label, sizeof(label), "%s condition defense %%", ailments[i]);
            character_number_field(record, label, 0x0EA + i, 1, 0, 100);
        }
        character_number_field(record, "Second drop item ID", 0x234, 2);
        character_item_hint(record, 0x234);
        character_number_field(record, "Second drop chance %", 0x237, 1, 0, 100);
        static const char *elements[] = {"Fire", "Earth", "Wind", "Water", "Light", "Dark"};
        for (int i = 0; i < 6; ++i) {
            char label[48]; std::snprintf(label, sizeof(label), "%s affinity", elements[i]);
            character_number_field(record, label, 0x238 + i, 1, 0, 255);
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Sounds")) {
        for (int i = 0; i < 64; ++i) {
            ImGui::PushID(i);
            char label[48]; std::snprintf(label, sizeof(label), "Sound index %d", i);
            character_number_field(record, label, 0x0F0 + i, 1, 0, 255);
            int base = 0x130 + 4 * i;
            std::snprintf(label, sizeof(label), "Audio ID %d", i);
            character_number_field(record, label, base, 2);
            if (ImGui::TreeNode("Audio setting bytes")) {
                character_number_field(record, "Byte 2 (typically four)", base + 2, 1, 0, 255);
                character_number_field(record, "Byte 3 (typically zero)", base + 3, 1, 0, 255);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Melee attacks")) {
        for (int i = 0; i < 3; ++i) character_melee_attack(record, i);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Projectile attacks")) {
        for (int i = 0; i < 3; ++i) character_projectile_attack(record, i);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Advanced: raw record byte")) {
        static int offset = 0, value = 0, shown_record = -1, shown_offset = -1;
        ImGui::InputInt("Offset (decimal)", &offset);
        if (offset < 0) offset = 0;
        if (offset > 0x44F) offset = 0x44F;
        if (shown_record != record || shown_offset != offset) {
            port_character_read_byte(record, offset, &value);
            shown_record = record; shown_offset = offset;
        }
        ImGui::InputInt("Byte value (0-255)", &value);
        if (ImGui::Button("Apply byte") && value >= 0 && value <= 255) {
            remember_character_bytes(record, offset, 1);
            if (port_character_write_byte(record, offset, value)) refresh_character_bytes(record, offset, 1);
        }
        ImGui::TreePop();
    }
    ImGui::TextDisabled("Base HP does not change the current HP of an already spawned character.");
    ImGui::SeparatorText("Characters in this map");
    PortCharacterInstance instances[128];
    int count = port_character_instances(instances, 128);
    if (ImGui::Button("Apply base HP to current characters of this type")) {
        double hp;
        if (port_character_get(record, PORT_CHR_HP, &hp))
            for (int i = 0; i < count; ++i)
                if (instances[i].record_id == record)
                    port_character_set_instance_hp(instances[i].spawn_index, (int)hp);
    }
    for (int i = 0; i < count; ++i) {
        char label[100];
        const PortCharacterInstance &e = instances[i];
        std::snprintf(label, sizeof(label), "Spawn %d / chr %d / HP %d##spawn%d",
                      e.spawn_index, e.record_id, e.hp, e.spawn_index);
        if (ImGui::Selectable(label, selected_spawn == e.spawn_index)) selected_spawn = e.spawn_index;
    }
    for (int i = 0; i < count; ++i) {
        const PortCharacterInstance &e = instances[i];
        if (selected_spawn != e.spawn_index) continue;
        ImGui::Text("Spawn %d: chr %d, base HP %d", e.spawn_index, e.record_id, e.hp_max);
        int hp = e.hp;
        if (ImGui::InputInt("Current HP", &hp)) port_character_set_instance_hp(e.spawn_index, hp);
        float position[3] = {e.x, e.y, e.z};
        if (ImGui::InputFloat3("Position", position, "%.2f"))
            port_character_move_instance(e.spawn_index, position[0], position[1], position[2]);
        break;
    }
}

std::map<int, CharacterByteEdit> magic_edits;
int magic_name_shown = -1;
void remember_magic_bytes(int id, int offset, int width) {
    for (int i = 0; i < width; ++i) {
        int value, key = id * PORT_MAGIC_RECORD_SIZE + offset + i;
        if (port_magic_read_byte(id, offset + i, &value) && magic_edits.find(key) == magic_edits.end())
            magic_edits[key] = {value, value};
    }
}
void refresh_magic_bytes(int id, int offset, int width) {
    for (int i = 0; i < width; ++i) {
        int value;
        if (port_magic_read_byte(id, offset + i, &value))
            magic_edits[id * PORT_MAGIC_RECORD_SIZE + offset + i].value = value;
    }
}
int reset_magic_edits(int record) {
    int restored = 0;
    for (auto it = magic_edits.begin(); it != magic_edits.end();) {
        if (record >= 0 && it->first / PORT_MAGIC_RECORD_SIZE != record) { ++it; continue; }
        if (port_magic_write_byte(it->first / PORT_MAGIC_RECORD_SIZE,
                                  it->first % PORT_MAGIC_RECORD_SIZE, it->second.original)) {
            ++restored;
            it = magic_edits.erase(it);
        } else ++it;
    }
    return restored;
}
void magic_reset_controls(int record) {
    static std::string message;
    if (ImGui::Button("Reset current magic")) {
        message = "Restored " + std::to_string(reset_magic_edits(record)) + " magic bytes.";
        magic_name_shown = -1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset all magic")) {
        message = "Restored " + std::to_string(reset_magic_edits(-1)) + " magic bytes.";
        magic_name_shown = -1;
    }
    if (!message.empty()) ImGui::TextUnformatted(message.c_str());
}
int magic_number(int id, int offset, int width, bool signed_value = false) {
    int result = 0;
    for (int i = 0, byte = 0; i < width; ++i) {
        port_magic_read_byte(id, offset + i, &byte);
        result |= byte << (i * 8);
    }
    if (signed_value && width == 2 && result >= 0x8000) result -= 0x10000;
    return result;
}
void magic_number_field(int id, const char *label, int offset, int width, int low, int high) {
    int value = magic_number(id, offset, width, low < 0);
    ImGui::PushID(offset);
    if (ImGui::InputInt(label, &value) && value >= low && value <= high) {
        remember_magic_bytes(id, offset, width);
        for (int i = 0; i < width; ++i)
            port_magic_write_byte(id, offset + i, (value >> (8 * i)) & 255);
        refresh_magic_bytes(id, offset, width);
    }
    ImGui::PopID();
}

void magic_preset_controls() {
    static std::string message;
    static char name[96]="magic-preset";
    preset_name_controls("magic_editor",name,sizeof(name));
    const bool valid=valid_preset_name(name);
    if(!valid)ImGui::TextDisabled("Use letters, numbers, spaces, hyphens, or underscores for the preset name.");
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Save magic preset")) {
        std::string path=preset_path("magic_editor",name);
        FILE *file = ensure_preset_folder(path) ? std::fopen(path.c_str(), "w") : nullptr;
        if (!file) message = "Could not write the magic preset.";
        else {
            std::fprintf(file, "KF4_MAGIC_PRESET 1\n");
            for (const auto &entry : magic_edits)
                if (entry.second.value != entry.second.original)
                    std::fprintf(file, "%d %d %d\n", entry.first / PORT_MAGIC_RECORD_SIZE,
                                 entry.first % PORT_MAGIC_RECORD_SIZE, entry.second.value);
            message = std::fclose(file) == 0 ? "Magic preset saved." : "Preset write failed.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load magic preset")) {
        std::string path=preset_path("magic_editor",name);
        FILE *file = std::fopen(path.c_str(), "r");
        char header[80];
        if (!file) message = "No magic preset found.";
        else if (!std::fgets(header, sizeof(header), file) ||
                 std::strcmp(header, "KF4_MAGIC_PRESET 1\n") != 0) message = "Invalid magic preset header.";
        else {
            int id, offset, value, applied = 0;
            while (std::fscanf(file, "%d %d %d", &id, &offset, &value) == 3) {
                remember_magic_bytes(id, offset, 1);
                if (port_magic_write_byte(id, offset, value)) {
                    refresh_magic_bytes(id, offset, 1); ++applied;
                }
            }
            message = "Applied " + std::to_string(applied) + " magic preset bytes.";
        }
        if (file) std::fclose(file);
    }
    ImGui::EndDisabled();
    if (!message.empty()) ImGui::TextUnformatted(message.c_str());
}

void magic_editor_section() {
    if (!ImGui::CollapsingHeader("Magic Editor")) return;
    if (!port_magic_ready()) {
        ImGui::TextDisabled("Load a game and a map to edit magic parameters."); return;
    }
    static int id = 1;
    static char filter[96]={};
    char selected_label[128];
    const char *selected_name=character_spell_name(id);
    std::snprintf(selected_label,sizeof(selected_label),"%03d: %s",id,
                  selected_name?selected_name:"Unused / unnamed spell ID");
    if(ImGui::BeginCombo("Spell/effect ID",selected_label)){
        ImGui::InputTextWithHint("##magic_search","Search ID or name",filter,sizeof(filter));
        for(int candidate=0;candidate<256;candidate++){
            const char *catalog=character_spell_name(candidate);
            char loaded[64],label[160];
            port_magic_name(candidate,loaded,sizeof(loaded));
            std::snprintf(label,sizeof(label),"%03d: %s",candidate,
                          catalog?catalog:"Unused / unnamed spell ID");
            if(!contains_text_ignore_case(label,filter)&&
               !contains_text_ignore_case(loaded,filter))continue;
            if(ImGui::Selectable(label,id==candidate)){id=candidate;magic_name_shown=-1;}
        }
        ImGui::EndCombo();
    }
    char name[64];
    port_magic_name(id, name, sizeof(name));
    const char *catalog_name = character_spell_name(id);
    if (catalog_name) ImGui::Text("%03d: %s", id, catalog_name);
    else ImGui::Text("%03d: Unused / unnamed spell ID", id);
    ImGui::TextDisabled("Name in loaded magic.prm: %s", name);
    magic_preset_controls();
    magic_reset_controls(id);
    if (ImGui::TreeNode("Name")) {
        static char edited[64] = {};
        if (magic_name_shown != id) {
            std::snprintf(edited, sizeof(edited), "%s", name);
            magic_name_shown = id;
        }
        ImGui::InputText("Name (23 ASCII characters max)", edited, sizeof(edited));
        if (ImGui::Button("Apply name")) {
            remember_magic_bytes(id, 0, 0x30);
            if (port_magic_set_name(id, edited)) refresh_magic_bytes(id, 0, 0x30);
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Casting and enchantments")) {
        magic_number_field(id, "MP cost", 0xFC, 2, 0, 65535);
        magic_number_field(id, "Gauge charge divisor", 0xFE, 2, 0, 65535);
        magic_number_field(id, "Effect ID", 0x100, 2, 0, 65535);
        magic_number_field(id, "Item menu magic", 0x102, 1, 0, 255);
        magic_number_field(id, "Gauge refill delay", 0x104, 2, 0, 65535);
        magic_number_field(id, "Duration", 0xF4, 2, 0, 65535);
        magic_number_field(id, "Healing total", 0xF6, 2, -32768, 32767);
        magic_number_field(id, "Heal at once", 0xF8, 2, -32768, 32767);
        magic_number_field(id, "Heal step period", 0xFA, 2, -32768, 32767);
        static const char *elements[] = {"Slash", "Hit", "Stab", "Fire", "Earth", "Wind", "Water", "Light", "Dark"};
        for (int i = 0; i < 9; ++i) {
            char label[80];
            std::snprintf(label, sizeof(label), "%s attack enchant", elements[i]);
            magic_number_field(id, label, 0xC4 + 2*i, 2, -32768, 32767);
            std::snprintf(label, sizeof(label), "%s defense enchant", elements[i]);
            magic_number_field(id, label, 0xE2 + 2*i, 2, -32768, 32767);
        }
        static const char *statuses[] = {"Poison", "Paralyze", "Dark", "Curse", "Slow", "Silence"};
        for (int i = 0; i < 6; ++i) {
            char label[80];
            std::snprintf(label, sizeof(label), "%s recovery", statuses[i]);
            magic_number_field(id, label, 0xAC + 2*i, 2, 0, 65535);
            std::snprintf(label, sizeof(label), "%s attack bonus", statuses[i]);
            magic_number_field(id, label, 0xB8 + 2*i, 2, 0, 65535);
            std::snprintf(label, sizeof(label), "%s defense bonus", statuses[i]);
            magic_number_field(id, label, 0xD6 + 2*i, 2, 0, 65535);
        }
        ImGui::TreePop();
    }
    static const char *elements[] = {"Slash", "Hit", "Stab", "Fire", "Earth", "Wind", "Water", "Light", "Dark"};
    static const char *statuses[] = {"Poison", "Paralyze", "Dark", "Curse", "Slow", "Silence"};
    for (int variant = 0; variant < 3; ++variant) {
        char title[50];
        std::snprintf(title, sizeof(title), "Damage variant %d", variant);
        if (!ImGui::TreeNode(title)) continue;
        int base = 0x34 + variant * 0x28;
        for (int i = 0; i < 9; ++i)
            magic_number_field(id, elements[i], base + 2*i, 2, 0, 65535);
        for (int i = 0; i < 6; ++i)
            magic_number_field(id, statuses[i], base + 0x12 + 2*i, 2, 0, 65535);
        magic_number_field(id, "Hit radius", base + 0x1E, 2, -32768, 32767);
        magic_number_field(id, "Hit height", base + 0x20, 2, -32768, 32767);
        magic_number_field(id, "Hit shape", base + 0x22, 1, 0, 255);
        magic_number_field(id, "Target mask", base + 0x23, 1, 0, 255);
        magic_number_field(id, "Frames left on hit", base + 0x24, 1, 0, 255);
        magic_number_field(id, "Stun frames", base + 0x25, 1, 0, 255);
        magic_number_field(id, "Knockback", base + 0x26, 1, 0, 255);
        magic_number_field(id, "Instant kill chance (%)", base + 0x27, 1, 0, 100);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Advanced: raw record byte")) {
        static int offset = 0, value = 0, shown_id = -1, shown_offset = -1;
        ImGui::InputInt("Offset (decimal)##magic", &offset);
        if (offset < 0) offset = 0;
        if (offset >= PORT_MAGIC_RECORD_SIZE) offset = PORT_MAGIC_RECORD_SIZE - 1;
        if (shown_id != id || shown_offset != offset) {
            port_magic_read_byte(id, offset, &value); shown_id = id; shown_offset = offset;
        }
        ImGui::InputInt("Byte value (0-255)##magic", &value);
        if (ImGui::Button("Apply byte##magic") && value >= 0 && value <= 255) {
            remember_magic_bytes(id, offset, 1);
            if (port_magic_write_byte(id, offset, value)) refresh_magic_bytes(id, offset, 1);
        }
        ImGui::TreePop();
    }
}

int data_editor_number(int kind, int record, int offset, int width, bool signed_value = false) {
    int result = 0, byte = 0;
    for (int i = 0; i < width; ++i) {
        if (!port_data_read(kind, record, offset + i, &byte)) return 0;
        result |= byte << (8 * i);
    }
    if (signed_value && width == 1 && result >= 128) result -= 256;
    if (signed_value && width == 2 && result >= 32768) result -= 65536;
    return result;
}
void data_editor_field(int kind, int record, const char *name, int offset, int width,
                       int low = 0, int high = 65535) {
    if (offset + width > port_data_size(kind)) return;
    ImGui::PushID(offset);
    int value = data_editor_number(kind, record, offset, width, low < 0);
    if (ImGui::InputInt(name, &value) && value >= low && value <= high)
        for (int i = 0; i < width; ++i)
            port_data_write(kind, record, offset + i, (value >> (8 * i)) & 255);
    ImGui::PopID();
}
void data_editor_float_field(int kind, int record, const char *name, int offset) {
    uint32_t bits = (uint32_t)data_editor_number(kind, record, offset, 4);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    ImGui::PushID(offset);
    if (ImGui::InputFloat(name, &value, 0, 0, "%.4f") && std::isfinite(value)) {
        std::memcpy(&bits, &value, sizeof(bits));
        for (int i = 0; i < 4; ++i)
            port_data_write(kind, record, offset + i, (bits >> (8 * i)) & 255);
    }
    ImGui::PopID();
}
void data_editor_effect_field(int kind, int record, const char *name, int offset) {
    data_editor_field(kind, record, name, offset, 1, 0, 255);
    int effect = data_editor_number(kind, record, offset, 1);
    ImGui::SameLine();
    if (effect <= 10) ImGui::TextDisabled("%s", kEquipEffectNames[effect]);
    else ImGui::TextDisabled("Uncatalogued (%d)", effect);
}
void data_editor_spell_field(int kind, int record, const char *name, int offset) {
    data_editor_field(kind, record, name, offset, 2);
    const int id = data_editor_number(kind, record, offset, 2);
    ImGui::SameLine();
    if (id == 0xFFFF) ImGui::TextDisabled("None (0xFFFF)");
    else if (const char *spell = character_spell_name(id)) ImGui::TextDisabled("%s", spell);
    else ImGui::TextDisabled("Uncatalogued spell ID");
}
void data_editor_section(int kind, const char *title) {
    if (!ImGui::CollapsingHeader(title)) return;
    if (!port_data_ready()) { ImGui::TextDisabled("Load a game and map first."); return; }
    static int selected[6] = {};
    ImGui::PushID(kind);
    int &id = selected[kind];
    if (kind == PORT_DATA_MERCHANT) {
        int vendor = id / 380 + 1, item = id % 380;
        ImGui::InputInt("Merchant table (1-6)", &vendor);
        ImGui::InputInt("Item ID (0-379)", &item);
        if (vendor < 1) vendor = 1;
        if (vendor > 6) vendor = 6;
        if (item < 0) item = 0;
        if (item > 379) item = 379;
        id = (vendor - 1) * 380 + item;
    } else {
        ImGui::InputInt(kind == PORT_DATA_LEVEL ? "Level (0-99)" : "Record ID", &id);
        if (id < 0) id = 0;
        if (id >= port_data_count(kind)) id = port_data_count(kind) - 1;
    }
    int item_id = kind == PORT_DATA_WEAPON ? 150 + id :
                  kind == PORT_DATA_WORN ? 220 + id :
                  kind == PORT_DATA_EQUIPMENT_STATUS ? (id < 70 ? 150 + id : 220 + id - 70) :
                  kind == PORT_DATA_ITEM ? id :
                  kind == PORT_DATA_MERCHANT ? id % 380 : -1;
    if (const char *item_name = item_catalog_name(item_id))
        ImGui::Text("Item %03d: %s", item_id, item_name);
    static std::string reset_message[6];
    if (ImGui::Button("Reset current record")) {
        int count = port_data_reset(kind, id);
        reset_message[kind] = count ? "Restored the selected record." : "No editor changes to restore.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset all records")) {
        int count = port_data_reset_all(kind);
        reset_message[kind] = "Restored " + std::to_string(count) + " records.";
    }
    if (!reset_message[kind].empty()) ImGui::TextUnformatted(reset_message[kind].c_str());
    switch (kind) {
    case PORT_DATA_LEVEL:
        data_editor_field(kind,id,"Required total XP",0,4,0,999999);
        data_editor_field(kind,id,"HP gain",4,1,0,255);
        data_editor_field(kind,id,"MP gain",5,1,0,255);
        data_editor_field(kind,id,"Power gain",6,1,0,255);
        data_editor_field(kind,id,"Magic gain",7,1,0,255);
        ImGui::TextDisabled("Changes apply on future level ups; earned bonuses remain."); break;
    case PORT_DATA_WEAPON:
        for (int level=0;level<3;++level) {
            char title[40]; std::snprintf(title,sizeof(title),"Level %d damage",level+1);
            if (ImGui::TreeNode(title)) {
                for (int i=0;i<9;++i)
                    data_editor_field(kind,id,kElementNames[i],level*0x12+i*2,2,-32768,32767);
                ImGui::TreePop();
            }
        }
        if (ImGui::TreeNode("Ailment effect chances")) {
            for (int i=0;i<6;++i) {
                char label[64]; std::snprintf(label,sizeof(label),"%s chance (%%)",kStatusNames[i]);
                data_editor_field(kind,id,label,0x36+i*2,2,0,65535);
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Weapon magic")) {
            data_editor_spell_field(kind,id,"Level 1 magic projectile",0x42);
            data_editor_field(kind,id,"Level 1 magic delay",0x44,2);
            data_editor_field(kind,id,"Level 1 start frame",0x4A,2);
            data_editor_field(kind,id,"Level 1 end frame",0x4C,2);
            data_editor_spell_field(kind,id,"Level 3 magic projectile",0x52);
            data_editor_field(kind,id,"Level 3 magic delay",0x54,2);
            data_editor_field(kind,id,"Level 3 start frame",0x5A,2);
            data_editor_field(kind,id,"Level 3 end frame",0x5C,2);
            data_editor_field(kind,id,"Weapon magic physical requirement",0x8A,2);
            data_editor_field(kind,id,"Weapon magic magical requirement",0x8C,2);
            ImGui::TreePop();
        }
        data_editor_field(kind,id,"Cost item ID",0x62,1,0,255);
        if (const char *ammo_name = item_catalog_name(data_editor_number(kind,id,0x62,1)))
            ImGui::TextDisabled("Cost item: %s", ammo_name);
        data_editor_field(kind,id,"Attack format",0x63,1,0,255);
        ImGui::TextDisabled("Format 0/1: swing; 2: shoot.");
        for (int i=0;i<2;++i) { char label[48];
            std::snprintf(label,sizeof(label),"Equip effect type %d",i);
            data_editor_effect_field(kind,id,label,0x64+i);
            std::snprintf(label,sizeof(label),"Equip effect value %d",i);
            data_editor_field(kind,id,label,0x66+i,1,0,255);
        }
        data_editor_field(kind,id,"Length (cm)",0x68,2);
        for (int i=0;i<3;++i) {
            char label[48]; std::snprintf(label,sizeof(label),"Weapon collision %d",i);
            data_editor_float_field(kind,id,label,0x6C+i*4);
        }
        data_editor_field(kind,id,"Hit scan start frame",0x78,2);
        data_editor_field(kind,id,"Hit scan end frame",0x7A,2);
        data_editor_field(kind,id,"Paper doll weapon pose",0x7C,1,0,255);
        data_editor_field(kind,id,"Paper doll draw index",0x7D,1,0,255);
        data_editor_field(kind,id,"Physical meter delay",0x7E,1,0,255);
        data_editor_field(kind,id,"Map object damage multiplier",0x7F,1,0,255);
        data_editor_field(kind,id,"Draw sound ID",0x80,2);
        data_editor_field(kind,id,"Sound start frame",0x82,2);
        data_editor_field(kind,id,"Double hit chance (%)",0x86,1,0,100);
        for (int i=0;i<3;++i) {
            static const char *const axis[] = {"X","Y","Z"};
            char label[48]; std::snprintf(label,sizeof(label),"Arm position %s",axis[i]);
            data_editor_field(kind,id,label,0x87+i,1,-128,127);
        }
        break;
    case PORT_DATA_WORN:
        for (int i=0;i<9;++i) { char label[40]; std::snprintf(label,sizeof(label),"%s base",kElementNames[i]);
            data_editor_field(kind,id,label,2*i,2,-32768,32767); }
        for (int i=0;i<6;++i) { char label[48]; std::snprintf(label,sizeof(label),"%s defense",kStatusNames[i]);
            data_editor_field(kind,id,label,0x12+2*i,2); }
        for (int i=0;i<2;++i) { char label[48]; std::snprintf(label,sizeof(label),"Equip effect type %d",i);
            data_editor_effect_field(kind,id,label,0x1F+i);
            std::snprintf(label,sizeof(label),"Equip effect value %d",i);
            data_editor_field(kind,id,label,0x21+i,1,0,255); } break;
    case PORT_DATA_EQUIPMENT_STATUS:
        ImGui::TextDisabled("Records 0-69: weapons; 70-229: armor and accessories.");
        for (int i=0;i<9;++i) { char label[48]; std::snprintf(label,sizeof(label),"%s gained",kElementNames[i]);
            data_editor_field(kind,id,label,2*i,2,-32768,32767); }
        data_editor_field(kind,id,"Durability percent",0x12,1,0,255);
        data_editor_field(kind,id,"Durability unit damage",0x13,1,0,255);
        data_editor_field(kind,id,"Level index (0-2)",0x14,1,0,2);
        data_editor_field(kind,id,"Weapon XP (level thresholds 180/480)",0x16,2,0,65535);
        data_editor_field(kind,id,"At blacksmith",0x18,1,0,255);
        {
            uint64_t stamp = 0;
            for (int i = 0; i < 8; ++i) stamp |= uint64_t(data_editor_number(kind,id,0x19+i,1)) << (8*i);
            if (ImGui::InputScalar("Last upgraded (raw clock hex)", ImGuiDataType_U64, &stamp,
                                   nullptr, nullptr, "%016llX", ImGuiInputTextFlags_CharsHexadecimal)) {
                for (int i = 0; i < 8; ++i)
                    port_data_write(kind, id, 0x19 + i, (int)((stamp >> (8*i)) & 255));
            }
            ImGui::TextDisabled("Clock bytes: unknown, seconds, minutes, hours, unknown, day, month, year since 2000.");
        }
        break;
    case PORT_DATA_ITEM:
        data_editor_field(kind,id,"Usage type",0,1,0,255);
        {
            int flags = data_editor_number(kind,id,1,1);
            int mode = (flags >> 4) & 15;
            if (ImGui::InputInt("Consumption mode (0 consume; 2 exchange)", &mode) && mode >= 0 && mode <= 15)
                port_data_write(kind,id,1,(flags & 15) | (mode << 4));
        }
        data_editor_field(kind,id,"Given item ID",2,2);
        if (const char *given_name = item_catalog_name(data_editor_number(kind,id,2,2)))
            ImGui::TextDisabled("Given item: %s", given_name);
        data_editor_field(kind,id,"HP restored",4,2);
        data_editor_field(kind,id,"MP restored",6,2);
        data_editor_field(kind,id,"Timed effect flags",8,2);
        data_editor_field(kind,id,"Menu flags",0x0E,2);
        ImGui::TextDisabled("Some effects also depend on the item's ID and game code."); break;
    case PORT_DATA_MERCHANT:
        data_editor_field(kind,id,"Buy price",0,2);
        data_editor_field(kind,id,"Sell price",2,2);
        if (id / 380 < 5) {
            int stock = 0;
            if (port_data_merchant_stock(id / 380, id % 380, &stock, 0) &&
                ImGui::InputInt("Available stock", &stock))
                port_data_merchant_stock(id / 380, id % 380, &stock, 1);
        } else ImGui::TextDisabled("Merchant table 6 has no stock array.");
        break;
    }
    if (ImGui::TreeNode("Advanced: raw record byte")) {
        static int offsets[6] = {}, values[6] = {}, shown_id[6] = {-1,-1,-1,-1,-1,-1}, shown_offset[6] = {-1,-1,-1,-1,-1,-1};
        int &offset = offsets[kind], &value = values[kind];
        ImGui::InputInt("Offset (decimal)", &offset);
        if (offset < 0) offset = 0;
        if (offset >= port_data_size(kind)) offset = port_data_size(kind)-1;
        if (shown_id[kind] != id || shown_offset[kind] != offset) {
            port_data_read(kind,id,offset,&value); shown_id[kind]=id; shown_offset[kind]=offset;
        }
        ImGui::InputInt("Byte value", &value);
        if (ImGui::Button("Apply byte") && value >= 0 && value <= 255)
            port_data_write(kind,id,offset,value);
        ImGui::TreePop();
    }
    if (kind == PORT_DATA_WEAPON || kind == PORT_DATA_WORN || kind == PORT_DATA_EQUIPMENT_STATUS)
        if (ImGui::Button("Recalculate current equipment stats")) port_data_recompute_equipment();
    ImGui::TextDisabled("Edits are in memory; reloading parameter data resets them.");
    ImGui::PopID();
}

void spell_status_editor_section() {
    if (!ImGui::CollapsingHeader("Spell Status Editor")) return;
    if (!port_data_ready()) { ImGui::TextDisabled("Load a game and map first."); return; }
    static const char *const spell_names[30] = {
        "FireBall", "FireWall", "FlameBreath", "Immolate", "FlameStrike",
        "EarthHeal", "Upheaval", "EarthLeach", "Volcannon", "MeteorCascade",
        "WindCutter", "LifeShield", "IceClad", "Tornado", "Freeze",
        "Purity", "EndureFire", "Vortex", "Remedy", "HydroSphere",
        "DivineLight", "Flash", "Retribution", "InvokeLightning", "Judgement",
        "ShadowSkin", "Eclipse", "RecklessStrength", "DriftingDeath", "DarkMatter"
    };
    static int selected = 0;
    static std::string message;
    if (ImGui::BeginCombo("Player spell", spell_names[selected])) {
        for (int i = 0; i < 30; ++i) {
            char label[72]; std::snprintf(label, sizeof(label), "%02d: %s", i, spell_names[i]);
            if (ImGui::Selectable(label, i == selected)) selected = i;
            if (i == selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    int level = 0, xp = 0;
    if (!port_spell_status_get(selected, &level, &xp)) return;
    int next_level = level;
    if (ImGui::InputInt("Spell level (0-3)", &next_level) && next_level >= 0 && next_level <= 3)
        port_spell_status_set(selected, next_level, xp);
    int next_xp = xp;
    if (ImGui::InputInt("Spell XP (level thresholds 50/150)", &next_xp) && next_xp >= 0 && next_xp <= 65535)
        port_spell_status_set(selected, next_level >= 0 && next_level <= 3 ? next_level : level, next_xp);
    if (ImGui::Button("Reset current spell"))
        message = port_spell_status_reset(selected) ? "Restored selected spell progress." : "No editor changes to restore.";
    ImGui::SameLine();
    if (ImGui::Button("Reset all spells"))
        message = "Restored " + std::to_string(port_spell_status_reset_all()) + " spells.";
    if (!message.empty()) ImGui::TextUnformatted(message.c_str());
    ImGui::TextDisabled("Live player progress; spell XP and levels are saved with the game.");
}

struct ViewedMapTexture {
    int width = 0, height = 0;
    std::vector<ImU32> pixels;
};

static unsigned texture_u16(const uint8_t *p) { return unsigned(p[0]) | unsigned(p[1]) << 8; }
static uint32_t texture_u32(const uint8_t *p) {
    return uint32_t(texture_u16(p)) | uint32_t(texture_u16(p+2)) << 16;
}
static uint64_t texture_u64(const uint8_t *p) {
    return uint64_t(texture_u32(p)) | uint64_t(texture_u32(p+4)) << 32;
}
struct ViewedObjectInfo {
    int count=0, main_index=-1, model_index=-1, model_count=0, skinned=0,texture_count=0;
    float position[3]{},rotation[3]{},scale[3]{};
    unsigned native_flags=0,kind=0,collision_mesh=0,motion=0,definition_model=0,definition_collision=0;
    unsigned use_script=0,break_script=0,item_use_script=0,appear_effect=0,break_effect=0,closed_animation=0;
    unsigned effect_point=0,touch_status=0,linked_object=0,definition_flags=0;
    int params[8]{};
    float collision_radius=0,interact_radius=0,facing_angle=0,sound_range=0;
    unsigned toughness=0;bool breakable=false;
};
static bool texture_disc_bytes(uint32_t sector,uint32_t file_size,uint32_t offset,
                               void *output,size_t length){
    if(offset>file_size||length>file_size-offset)return false;
    uint8_t *dst=static_cast<uint8_t *>(output);
    while(length){
        uint8_t page[DISC_SECTOR_SIZE];
        size_t start=offset%DISC_SECTOR_SIZE;
        size_t n=std::min(length,size_t(DISC_SECTOR_SIZE)-start);
        if(!port_disc_read(sector+offset/DISC_SECTOR_SIZE,1,page))return false;
        std::memcpy(dst,page+start,n);
        dst+=n;offset+=uint32_t(n);length-=n;
    }
    return true;
}
static bool read_object_info(int map,int index,ViewedObjectInfo &info,
                             uint32_t &sector,uint32_t &size,uint8_t header[0x80]){
    char name[16];std::snprintf(name,sizeof(name),"%03d.map",map);
    if(!port_disc_find_member(name,&sector,&size)||
       !texture_disc_bytes(sector,size,0,header,0x80))return false;
    info={};info.count=int(texture_u16(header+0x40));
    if(index<0||index>=info.count)return true;
    uint64_t at=0x17c0ull+uint64_t(texture_u16(header+0x3c))*0x80+
                uint64_t(texture_u16(header+0x3e))*0x40+0x200+uint64_t(index)*0x80;
    uint8_t placement[0x80];
    if(at>UINT32_MAX||!texture_disc_bytes(sector,size,uint32_t(at),placement,sizeof(placement)))return false;
    info.main_index=int(texture_u16(placement+0x30));
    info.model_index=int(texture_u16(placement+0x32));
    for(int i=0;i<3;i++){
        std::memcpy(&info.position[i],placement+i*4,4);
        std::memcpy(&info.rotation[i],placement+0x10+i*4,4);
        std::memcpy(&info.scale[i],placement+0x20+i*4,4);
    }
    info.collision_mesh=texture_u16(placement+0x34);
    info.motion=texture_u16(placement+0x36);
    info.linked_object=placement[0x3b];
    info.use_script=texture_u16(placement+0x40);
    info.break_script=texture_u16(placement+0x42);
    info.touch_status=texture_u16(placement+0x52);
    info.appear_effect=texture_u16(placement+0x54);
    info.effect_point=placement[0x56];
    info.item_use_script=texture_u16(placement+0x58);
    for(int i=0;i<8;i++)info.params[i]=int(int16_t(texture_u16(placement+0x44+i*2)));
    if(info.main_index>=0x280)return false; /* obj.prm has 640 rows of 0x80 bytes. */
    uint32_t prm_sector,prm_size;
    if(!port_disc_find_member("param/obj.prm",&prm_sector,&prm_size))return false;
    uint8_t definition[0x80];
    if(!texture_disc_bytes(prm_sector,prm_size,uint32_t(info.main_index)*0x80,definition,sizeof(definition)))return false;
    info.native_flags=texture_u32(definition);
    info.skinned=(info.native_flags&0x100)!=0;
    info.kind=definition[0];info.toughness=texture_u16(definition+2);
    info.breakable=(texture_u32(definition)&0x800)!=0;
    info.definition_model=texture_u16(definition+4);
    info.definition_collision=texture_u16(definition+6);
    info.break_effect=texture_u16(definition+0x50);
    info.definition_flags=texture_u32(definition+0x68);
    info.closed_animation=texture_u16(definition+0x30);
    std::memcpy(&info.facing_angle,definition+0x64,4);
    std::memcpy(&info.collision_radius,definition+0x0c,4);
    std::memcpy(&info.interact_radius,definition+0x6c,4);
    std::memcpy(&info.sound_range,definition+0x70,4);
    info.model_count=int(texture_u16(header+(info.skinned?0x32:0x30)));
    if(texture_u16(definition+4)==0xffff)info.model_index=-1;
    if(info.model_index>=0&&info.model_index<info.model_count){
        uint32_t cursor=texture_u32(header+(info.skinned?0x10:0x0c));
        for(int i=0;i<=info.model_index;i++){
            uint8_t word[8];
            if(!texture_disc_bytes(sector,size,cursor,word,4))break;
            uint32_t model_bytes=texture_u32(word);
            if(model_bytes<0x40||model_bytes>size-cursor||
               !texture_disc_bytes(sector,size,cursor+model_bytes,word,8))break;
            uint32_t table_bytes=texture_u32(word),entries=texture_u32(word+4);
            if(table_bytes<16||table_bytes>size-cursor-model_bytes||entries>256||
               16ull+uint64_t(entries)*16>table_bytes)break;
            if(i==info.model_index)info.texture_count=int(entries);
            cursor+=model_bytes+table_bytes;
        }
    }
    return true;
}
static bool read_object_texture(int map,int index,int texture_index,
    uint64_t &tex0,std::vector<uint8_t> &vram,ViewedObjectInfo &info,std::string &error){
    uint32_t sector=0,size=0;uint8_t header[0x80];
    if(!read_object_info(map,index,info,sector,size,header)){
        error="Could not read this map's object placement or obj.prm definition.";return false;
    }
    if(info.model_index<0||info.model_index>=info.model_count){
        error="This object has no usable map-local model.";return false;
    }
    uint32_t at=texture_u32(header+(info.skinned?0x10:0x0c));
    for(int i=0;i<=info.model_index;i++){
        uint8_t prefix[4];
        if(!texture_disc_bytes(sector,size,at,prefix,4)){
            error="Could not read the object model.";return false;
        }
        uint32_t bytes=texture_u32(prefix);
        if(bytes<0x40||bytes>size-at){error="Invalid object model size.";return false;}
        uint8_t table[16];
        if(!texture_disc_bytes(sector,size,at+bytes,table,16))return false;
        uint32_t table_bytes=texture_u32(table),entries=texture_u32(table+4);
        if(table_bytes<16||table_bytes>size-at-bytes||entries>256||
           16ull+uint64_t(entries)*16>table_bytes)return false;
        if(i!=info.model_index){at+=bytes+table_bytes;continue;}
        if(!entries||texture_index<0||uint32_t(texture_index)>=entries){
            error="Object texture entry is outside this model's texture table.";return false;
        }
        uint8_t e[16],packet_header[0x90];
        if(!texture_disc_bytes(sector,size,at+bytes+16+texture_index*16,e,16))return false;
        uint32_t off=texture_u32(e);
        if(off>table_bytes||table_bytes-off<0x90||
           !texture_disc_bytes(sector,size,at+bytes+off,packet_header,sizeof(packet_header)))return false;
        uint32_t qwc=texture_u32(packet_header)&0xffff;
        size_t packet_bytes=(size_t(qwc)+1)*16;
        if(packet_bytes>table_bytes-off||packet_bytes<0x90)return false;
        std::vector<uint8_t> packet(packet_bytes);
        if(!texture_disc_bytes(sector,size,at+bytes+off,packet.data(),packet.size()))return false;
        uint64_t bitblt=texture_u64(packet.data()+0x40),rect=texture_u64(packet.data()+0x60);
        unsigned w=unsigned(rect&0xffffffff),h=unsigned(rect>>32);
        unsigned psm=unsigned(bitblt>>56&63),tbw=unsigned(bitblt>>48&63),tbp=unsigned(bitblt>>32&0x3fff);
        unsigned iqwc=texture_u16(packet.data()+0x80)&0x7fff;
        if(!w||!h||w>1024||h>1024||!tbw||!gsn_psm_bits(psm)||
           iqwc>(packet_bytes-0x90)/16)return false;
        /* An object's own texture packet, rather than the six map uploads,
           supplies its image and optional palette. */
        GsnUpload upload{};
        gsn_upload_begin(&upload,bitblt,texture_u64(packet.data()+0x50),rect);
        gsn_upload_data(&upload,vram.data(),packet.data()+0x90,size_t(iqwc)*16,nullptr,nullptr);
        unsigned cbp=0,cpsm=0;
        if(psm==GSN_PSMT4||psm==GSN_PSMT8){
            size_t clut_at=0x90+size_t(iqwc)*16;
            if(clut_at>packet_bytes||packet_bytes-clut_at<0x70)return false;
            uint64_t clutbuf=texture_u64(packet.data()+clut_at+0x20);
            uint64_t clutrect=texture_u64(packet.data()+clut_at+0x40);
            unsigned cqwc=texture_u16(packet.data()+clut_at+0x60)&0x7fff;
            if(cqwc>(packet_bytes-clut_at-0x70)/16)return false;
            cbp=unsigned(clutbuf>>32&0x3fff);cpsm=unsigned(clutbuf>>56&15);
            gsn_upload_begin(&upload,clutbuf,texture_u64(packet.data()+clut_at+0x30),clutrect);
            gsn_upload_data(&upload,vram.data(),packet.data()+clut_at+0x70,size_t(cqwc)*16,nullptr,nullptr);
        }
        /* TEX0 from the image transfer; the object's palette uses CSM1. */
        unsigned wl=0,hl=0;while((1u<<wl)<w)wl++;while((1u<<hl)<h)hl++;
        tex0=uint64_t(tbp)|(uint64_t(tbw)<<14)|(uint64_t(psm)<<20)|
             (uint64_t(wl)<<26)|(uint64_t(hl)<<30)|(uint64_t(cbp)<<37)|
             (uint64_t(cpsm)<<51);
        return true;
    }
    return false;
}

struct ViewedCharacterInfo {
    float position[3]{},rotation[3]{},scale[3]{};
    unsigned type=0,model=0,pool=0,barrier=0,death_script=0,mode=0,variant=0;
    unsigned map_object=0,second_object=0,anim_frame=0,vertical_despawn=0,wander=0;
    unsigned talk_script=0,respawn_distance=0,respawn_chance=0,wake=0,wander_height=0;
    unsigned item_script=0,despawn=0,spawn_id=0,death_limit=0,drop_item=0;
    unsigned shared_drop=0,shared_drop2=0,shared_chance=0,shared_chance2=0,shared_gold=0;
    uint64_t flags=0;
};
static bool read_character_info(int map,int index,ViewedCharacterInfo &info){
    char name[16];std::snprintf(name,sizeof(name),"%03d.map",map);
    uint32_t sector=0,size=0;uint8_t header[0x80];
    if(!port_disc_find_member(name,&sector,&size)||
       !texture_disc_bytes(sector,size,0,header,sizeof(header))||
       index<0||index>=texture_u16(header+0x42))return false;
    uint64_t at=0x17c0ull+uint64_t(texture_u16(header+0x3c))*0x80+
                uint64_t(texture_u16(header+0x3e))*0x40+0x200+
                uint64_t(texture_u16(header+0x40))*0x80+uint64_t(index)*0x60;
    uint8_t p[0x60];
    if(at>UINT32_MAX||!texture_disc_bytes(sector,size,uint32_t(at),p,sizeof(p)))return false;
    info={};
    for(int i=0;i<3;i++){
        std::memcpy(&info.position[i],p+i*4,4);
        std::memcpy(&info.rotation[i],p+0x10+i*4,4);
        std::memcpy(&info.scale[i],p+0x20+i*4,4);
    }
    info.type=texture_u16(p+0x30);info.pool=p[0x34];info.barrier=p[0x35];
    info.death_script=texture_u16(p+0x36);info.flags=texture_u64(p+0x38);
    info.drop_item=texture_u16(p+0x38);info.spawn_id=p[0x3c];info.death_limit=p[0x3d];
    info.mode=p[0x40];info.variant=p[0x41];info.map_object=p[0x42];
    info.second_object=p[0x43];info.anim_frame=p[0x44];
    info.vertical_despawn=texture_u16(p+0x48);info.wander=texture_u16(p+0x4c);
    info.talk_script=texture_u16(p+0x4e);info.respawn_distance=texture_u16(p+0x50);
    info.respawn_chance=p[0x52];info.wake=texture_u16(p+0x54);
    info.wander_height=texture_u16(p+0x56);info.item_script=texture_u16(p+0x58);
    info.despawn=texture_u16(p+0x5a);
    uint32_t prm_sector=0,prm_size=0;uint8_t def[0x238];
    if(!port_disc_find_member("param/chr.prm",&prm_sector,&prm_size)||
       !texture_disc_bytes(prm_sector,prm_size,info.type*0x450,def,sizeof(def)))return false;
    info.model=texture_u16(def);info.shared_gold=texture_u16(def+0x230);
    info.shared_drop=texture_u16(def+0x232);info.shared_drop2=texture_u16(def+0x234);
    info.shared_chance=def[0x236];info.shared_chance2=def[0x237];
    return true;
}
static bool read_texture_table(uint32_t sector,uint32_t size,uint32_t at,int entry,
                               uint64_t &tex0,std::vector<uint8_t> &vram,std::string &error){
    uint8_t table[16];
    if(!texture_disc_bytes(sector,size,at,table,sizeof(table)))return false;
    uint32_t length=texture_u32(table),count=texture_u32(table+4);
    if(length<16||length>size-at||count>256||16ull+uint64_t(count)*16>length||
       entry<0||unsigned(entry)>=count){
        error="Texture entry is outside this model's texture table.";return false;
    }
    uint8_t e[16];
    if(!texture_disc_bytes(sector,size,at+16+unsigned(entry)*16,e,16))return false;
    uint32_t off=texture_u32(e);
    uint8_t packet_head[0x90];
    if(off>length||length-off<sizeof(packet_head)||
       !texture_disc_bytes(sector,size,at+off,packet_head,sizeof(packet_head)))return false;
    size_t packet_bytes=(size_t(texture_u16(packet_head))+1)*16;
    if(packet_bytes<0x90||packet_bytes>length-off)return false;
    std::vector<uint8_t> p(packet_bytes);
    if(!texture_disc_bytes(sector,size,at+off,p.data(),p.size()))return false;
    uint64_t bitblt=texture_u64(p.data()+0x40),rect=texture_u64(p.data()+0x60);
    unsigned w=unsigned(rect&0xffffffff),h=unsigned(rect>>32),psm=unsigned(bitblt>>56&63);
    unsigned tbw=unsigned(bitblt>>48&63),tbp=unsigned(bitblt>>32&0x3fff);
    unsigned iqwc=texture_u16(p.data()+0x80)&0x7fff;
    if(!w||!h||w>1024||h>1024||!tbw||!gsn_psm_bits(psm)||
       iqwc>(packet_bytes-0x90)/16)return false;
    GsnUpload upload{};
    gsn_upload_begin(&upload,bitblt,texture_u64(p.data()+0x50),rect);
    gsn_upload_data(&upload,vram.data(),p.data()+0x90,size_t(iqwc)*16,nullptr,nullptr);
    unsigned cbp=0,cpsm=0;
    if(psm==GSN_PSMT4||psm==GSN_PSMT8){
        size_t clut_at=0x90+size_t(iqwc)*16;
        if(clut_at>packet_bytes||packet_bytes-clut_at<0x70)return false;
        uint64_t clutbuf=texture_u64(p.data()+clut_at+0x20);
        unsigned cqwc=texture_u16(p.data()+clut_at+0x60)&0x7fff;
        if(cqwc>(packet_bytes-clut_at-0x70)/16)return false;
        cbp=unsigned(clutbuf>>32&0x3fff);cpsm=unsigned(clutbuf>>56&15);
        gsn_upload_begin(&upload,clutbuf,texture_u64(p.data()+clut_at+0x30),
                         texture_u64(p.data()+clut_at+0x40));
        gsn_upload_data(&upload,vram.data(),p.data()+clut_at+0x70,size_t(cqwc)*16,nullptr,nullptr);
    }
    unsigned wl=0,hl=0;while((1u<<wl)<w)wl++;while((1u<<hl)<h)hl++;
    tex0=uint64_t(tbp)|(uint64_t(tbw)<<14)|(uint64_t(psm)<<20)|
         (uint64_t(wl)<<26)|(uint64_t(hl)<<30)|(uint64_t(cbp)<<37)|(uint64_t(cpsm)<<51);
    return true;
}
static bool read_character_texture(const ViewedCharacterInfo &info,int entry,
                                   uint64_t &tex0,std::vector<uint8_t> &vram,std::string &error){
    char name[32];std::snprintf(name,sizeof(name),"chr/c%04u.chr",info.model);
    uint32_t sector=0,size=0;
    if(!port_disc_find_member(name,&sector,&size)){
        error="Character model file is unavailable.";return false;
    }
    uint8_t head[0x14];
    if(!texture_disc_bytes(sector,size,0,head,sizeof(head)))return false;
    return read_texture_table(sector,size,texture_u32(head+0x0c),entry,tex0,vram,error);
}
struct ViewedItemInfo {
    float position[3]{},rotation[3]{},scale[3]{};
    unsigned item=0,model_kind=0,script=0,required_flag=0,chance=0,group=0,slot=0;
    int texture_count=0;uint32_t texture_offset=0,sector=0,size=0;
};
static bool read_item_info(int map,int index,ViewedItemInfo &info){
    char name[16];std::snprintf(name,sizeof(name),"%03d.map",map);
    uint8_t header[0x80];uint32_t sector=0,size=0;
    if(!port_disc_find_member(name,&sector,&size)||
       !texture_disc_bytes(sector,size,0,header,sizeof(header))||
       index<0||index>=texture_u16(header+0x44))return false;
    uint64_t at=0x17c0ull+uint64_t(texture_u16(header+0x3c))*0x80+
                uint64_t(texture_u16(header+0x3e))*0x40+0x200+
                uint64_t(texture_u16(header+0x40))*0x80+
                uint64_t(texture_u16(header+0x42))*0x60+uint64_t(index)*0x40;
    uint8_t p[0x40];
    if(at>UINT32_MAX||!texture_disc_bytes(sector,size,uint32_t(at),p,sizeof(p)))return false;
    info={};info.sector=sector;info.size=size;
    for(int i=0;i<3;i++){
        std::memcpy(&info.position[i],p+i*4,4);
        std::memcpy(&info.rotation[i],p+0x10+i*4,4);
        std::memcpy(&info.scale[i],p+0x20+i*4,4);
    }
    info.item=texture_u16(p+0x30);info.script=texture_u16(p+0x34);
    info.required_flag=p[0x36];info.chance=p[0x37];info.group=p[0x38];info.slot=p[0x3f];
    uint32_t prm_sector=0,prm_size=0;uint8_t def[0x40];
    if(!port_disc_find_member("param/item_nam.prm",&prm_sector,&prm_size)||
       !texture_disc_bytes(prm_sector,prm_size,info.item*0x40,def,sizeof(def)))return false;
    info.model_kind=texture_u16(def+0x30);
    uint64_t kinds_at=at-uint64_t(index)*0x40+
                      uint64_t(texture_u16(header+0x44))*0x40;
    if(kinds_at>UINT32_MAX)return false;
    uint8_t kinds[0x40];
    if(!texture_disc_bytes(sector,size,uint32_t(kinds_at),kinds,sizeof(kinds)))return false;
    uint32_t cursor=texture_u32(header+0x20);
    for(int i=0;i<32;i++){
        int kind=int(int16_t(texture_u16(kinds+i*2)));
        if(kind<0)break;
        uint8_t word[8];
        if(!texture_disc_bytes(sector,size,cursor,word,4))break;
        uint32_t model_bytes=texture_u32(word);
        if(model_bytes<4||model_bytes>size-cursor||
           !texture_disc_bytes(sector,size,cursor+model_bytes,word,8))break;
        uint32_t texture_bytes=texture_u32(word),entries=texture_u32(word+4);
        if(texture_bytes<16||texture_bytes>size-cursor-model_bytes||entries>256||
           16ull+uint64_t(entries)*16>texture_bytes)break;
        if(unsigned(kind)==info.model_kind){
            info.texture_offset=cursor+model_bytes;info.texture_count=int(entries);break;
        }
        cursor+=model_bytes+texture_bytes;
    }
    return true;
}

bool load_map_texture_preview(int map, int index, bool object_mode,int object_texture,
                              ViewedMapTexture &preview, ViewedObjectInfo &info,std::string &error,
                              const ViewedCharacterInfo *character=nullptr,const ViewedItemInfo *item=nullptr) {
    uint8_t block[0x90];
    if (!object_mode && !character && !item && (index < 0 || !port_generated_model_donor_read(map, static_cast<unsigned>(index),
                                                       static_cast<unsigned>(index), block, block))) {
        error = "This index has no usable textured record model.";
        return false;
    }
    const auto u64le = [](const uint8_t *p) {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= uint64_t(p[i]) << (8 * i);
        return v;
    };
    uint64_t tex0 = object_mode||character||item?0:u64le(block + 0x40);
    std::vector<uint8_t> vram(GSN_VRAM_BYTES);
    if(object_mode){
        if(!read_object_texture(map,index,object_texture,tex0,vram,info,error))return false;
    }else if(character){
        if(!read_character_texture(*character,object_texture,tex0,vram,error))return false;
    }else if(item){
        if(!item->texture_count){error="This item's model has no usable map-local texture.";return false;}
        if(!read_texture_table(item->sector,item->size,item->texture_offset,object_texture,tex0,vram,error))return false;
    }
    const unsigned psm = unsigned(tex0 >> 20 & 63), width = 1u << (tex0 >> 26 & 15),
                   height = 1u << (tex0 >> 30 & 15), tbp = unsigned(tex0 & 0x3fff),
                   tbw = unsigned(tex0 >> 14 & 63), cbp = unsigned(tex0 >> 37 & 0x3fff),
                   cpsm = unsigned(tex0 >> 51 & 15), csm = unsigned(tex0 >> 55 & 1),
                   csa = unsigned(tex0 >> 56 & 31);
    if (width > 1024 || height > 1024 || !tbw ||
        (psm != GSN_PSMT4 && psm != GSN_PSMT8 && psm != GSN_PSMCT32 &&
         psm != GSN_PSMCT24 && psm != GSN_PSMCT16) ||
        ((psm == GSN_PSMT4 || psm == GSN_PSMT8) && (cpsm != 0 || csm != 0))) {
        error = "This model uses a texture format the viewer cannot decode.";
        return false;
    }
    if(!object_mode&&!character&&!item){
    uint8_t *packets = nullptr;
    size_t packet_bytes = 0;
    if (!port_generated_packets_from_disc(map, &packets, &packet_bytes)) {
        error = "Could not read the donor map's texture uploads.";
        return false;
    }
    size_t at = 0;
    bool valid = true;
    for (int i = 0; i < 6; ++i) {
        if (at > packet_bytes || packet_bytes - at < 16) { valid = false; break; }
        const uint8_t *p = packets + at;
        unsigned qwc = unsigned(p[0]) | unsigned(p[1]) << 8 | unsigned(p[2]) << 16 | unsigned(p[3]) << 24;
        size_t packet_size = (size_t(qwc) + 1) * 16;
        if (qwc == 0) { at += 16; continue; }
        if (packet_bytes - at < 0x80) { valid = false; break; }
        unsigned image_qwc = unsigned(p[0x70]) | unsigned(p[0x71] & 0x7f) << 8;
        if (packet_size > packet_bytes - at || packet_size < 0x80 ||
            image_qwc > (packet_size - 0x80) / 16 ||
            (u64le(p + 0x38) & 0xff) != 0x50 ||
            (u64le(p + 0x48) & 0xff) != 0x51 ||
            (u64le(p + 0x58) & 0xff) != 0x52 ||
            (u64le(p + 0x68) & 0xff) != 0x53) { valid = false; break; }
        if ((u64le(p + 0x60) & 3) == 0) {
            GsnUpload upload{};
            gsn_upload_begin(&upload, u64le(p + 0x30), u64le(p + 0x40), u64le(p + 0x50));
            gsn_upload_data(&upload, vram.data(), p + 0x80, size_t(image_qwc) * 16, nullptr, nullptr);
        }
        at += packet_size;
    }
    free(packets);
    if (!valid) {
        error = "This map uses an unsupported texture upload packet layout.";
        return false;
    }
    }
    preview.width = int(width);
    preview.height = int(height);
    preview.pixels.resize(size_t(width) * height);
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        uint32_t raw = gsn_vram_read(vram.data(), psm, tbp, tbw, x, y);
        if (psm == GSN_PSMT4 || psm == GSN_PSMT8) {
            unsigned slot = psm == GSN_PSMT8 ? (raw & 0xe7) | ((raw & 8) << 1) | ((raw & 16) >> 1)
                                               : ((csa & 15) * 16 + raw) & 255;
            /* CSM1 4-bit palettes are 8 x 2; 8-bit palettes are 16 x 16.
               A 16 x 1 read picked colours from the wrong swizzled positions. */
            const unsigned palette_width = psm == GSN_PSMT4 ? 8 : 16;
            raw = gsn_vram_read(vram.data(), GSN_PSMCT32, cbp, 1,
                                slot % palette_width, slot / palette_width);
        } else if (psm == GSN_PSMCT16) {
            raw = ((raw & 31) << 3) | (((raw >> 5) & 31) << 11) |
                  (((raw >> 10) & 31) << 19) | ((raw & 0x8000) ? 0xff000000u : 0);
        } else if (psm == GSN_PSMCT24) raw |= 0xff000000u;
        if (psm == GSN_PSMT4 || psm == GSN_PSMT8)
            raw = (raw & 0x00ffffffu) | (std::min(255u, (raw >> 24) * 2u) << 24);
        preview.pixels[size_t(y) * width + x] = IM_COL32(raw & 255, (raw >> 8) & 255,
                                                          (raw >> 16) & 255, (raw >> 24) & 255);
    }
    return true;
}

struct CatalogueTexture {
    uint64_t id;
    int model;
    std::string label;
};
struct TextureCatalogue {
    int map=-1, next=0;
    std::vector<CatalogueTexture> entries;
    std::map<uint64_t,int> material_models;
    std::map<int,int> aliases;
};
static std::map<int,TextureCatalogue> texture_catalogues;

static TextureCatalogue &texture_catalogue(int map,int count){
    auto &catalogue=texture_catalogues[map];
    catalogue.map=map;
    // Bound disc scanning per frame so opening the generator stays responsive.
    for(int scanned=0;catalogue.next<count && scanned<2;scanned++){
        int model=catalogue.next++;
        uint8_t block[0x90];
        if(!port_generated_model_donor_read(map,model,model,block,block))continue;
        uint64_t material=14695981039346656037ull;
        for(int b=0x40;b<0x60;b++){material^=block[b];material*=1099511628211ull;}
        auto known=catalogue.material_models.find(material);
        if(known!=catalogue.material_models.end()){catalogue.aliases[model]=known->second;continue;}
        ViewedMapTexture pixels;ViewedObjectInfo info{};std::string error;
        if(!load_map_texture_preview(map,model,false,0,pixels,info,error))continue;
        uint64_t id=14695981039346656037ull;
        // Hash decoded colours and dimensions so matching addresses in different maps cannot alias.
        for(uint32_t pixel:pixels.pixels){id^=pixel;id*=1099511628211ull;}
        id^=uint64_t(pixels.width)<<32|unsigned(pixels.height);
        auto existing=std::find_if(catalogue.entries.begin(),catalogue.entries.end(),
            [&](const CatalogueTexture &entry){return entry.id==id;});
        if(existing!=catalogue.entries.end()){
            catalogue.material_models[material]=existing->model;
            catalogue.aliases[model]=existing->model;
            continue;
        }
        catalogue.material_models[material]=model;
        char label[160];
        std::snprintf(label,sizeof(label),"%03d %s / %016llX",map,port_teleport_map_name(map),
                      static_cast<unsigned long long>(id));
        catalogue.entries.push_back({id,model,label});
    }
    return catalogue;
}

static void catalogue_texture_select(const char *label,int map,int count,int &model){
    static int scan_map=0;
    static int scan_frame=-1;
    if(scan_map<128 && scan_frame!=ImGui::GetFrameCount()){
        scan_frame=ImGui::GetFrameCount();
        PortGeneratedEnvironment env{};
        if(!port_generated_environment_read(scan_map,&env))++scan_map;
        else{
            auto &next=texture_catalogue(scan_map,int(texture_u16(env.header+0x2c)));
            if(next.next>=int(texture_u16(env.header+0x2c)))++scan_map;
        }
    }
    int chosen_map=model>=65536?(model>>16)-1:map;
    int chosen_model=model&65535;
    auto &catalogue=texture_catalogue(chosen_map,chosen_map==map?count:0);
    auto alias=catalogue.aliases.find(chosen_model);
    if(alias!=catalogue.aliases.end())chosen_model=alias->second;
    auto current=std::find_if(catalogue.entries.begin(),catalogue.entries.end(),
                              [&](const CatalogueTexture &entry){return entry.model==chosen_model;});
    if(current==catalogue.entries.end()){
        ViewedMapTexture preview;ViewedObjectInfo info{};std::string error;
        if(load_map_texture_preview(chosen_map,chosen_model,false,0,preview,info,error)){
            uint64_t id=14695981039346656037ull;
            for(uint32_t pixel:preview.pixels){id^=pixel;id*=1099511628211ull;}
            id^=uint64_t(preview.width)<<32|unsigned(preview.height);
            current=std::find_if(catalogue.entries.begin(),catalogue.entries.end(),
                                [&](const CatalogueTexture &entry){return entry.id==id;});
        }
    }
    std::string selected=current==catalogue.entries.end()?"Choose texture":current->label;
    if(ImGui::BeginCombo(label,selected.c_str())){
        static char search[128]={};
        if(ImGui::IsWindowAppearing())search[0]=0;
        ImGui::InputTextWithHint("##search","Search texture ID or source",search,sizeof(search));
        ImGui::TextDisabled("%zu unique textures, %d/%d models scanned",
                            catalogue.entries.size(),catalogue.next,count);
        ImGui::TextDisabled("Disc map scan %d/128",scan_map);
        static int browse_map=0;
        if(ImGui::BeginCombo("Browse map",port_teleport_map_name(browse_map))){
            for(int candidate=0;candidate<128;candidate++){
                char name[16];uint32_t sector,size;
                std::snprintf(name,sizeof(name),"%03d.map",candidate);
                if(!port_disc_find_member(name,&sector,&size))continue;
                char label[128];std::snprintf(label,sizeof(label),"%03d %s",candidate,port_teleport_map_name(candidate));
                if(ImGui::Selectable(label,browse_map==candidate))browse_map=candidate;
            }
            ImGui::EndCombo();
        }
        PortGeneratedEnvironment browse{};
        if(port_generated_environment_read(browse_map,&browse))
            texture_catalogue(browse_map,int(texture_u16(browse.header+0x2c)));
        for(const auto &source:texture_catalogues)for(const auto &entry:source.second.entries){
            int entry_map=source.first;
            if(!contains_text_ignore_case(entry.label.c_str(),search))continue;
            if(ImGui::Selectable(entry.label.c_str(),chosen_map==entry_map&&chosen_model==entry.model))model=((entry_map+1)<<16)|entry.model;
            if(ImGui::IsItemHovered()){
                static int preview_map=-1,preview_model=-1;
                static ViewedMapTexture preview;
                static std::string error;
                if(preview_map!=entry_map||preview_model!=entry.model){
                    preview_map=entry_map;preview_model=entry.model;
                    preview={};ViewedObjectInfo info{};error.clear();
                    load_map_texture_preview(entry_map,entry.model,false,0,preview,info,error);
                }
                ImGui::BeginTooltip();
                if(!preview.pixels.empty()){
                    float scale=std::min(1.0f,192.0f/std::max(preview.width,preview.height));
                    ImVec2 origin=ImGui::GetCursorScreenPos();
                    ImGui::Dummy(ImVec2(preview.width*scale,preview.height*scale));
                    auto *draw=ImGui::GetWindowDrawList();
                    int step=std::max(1,(std::max(preview.width,preview.height)+95)/96);
                    for(int y=0;y<preview.height;y+=step)for(int x=0;x<preview.width;x+=step)
                        draw->AddRectFilled(ImVec2(origin.x+x*scale,origin.y+y*scale),
                            ImVec2(origin.x+std::min(x+step,preview.width)*scale,
                                   origin.y+std::min(y+step,preview.height)*scale),
                            preview.pixels[size_t(y)*preview.width+x]);
                    ImGui::Text("%d x %d",preview.width,preview.height);
                }else ImGui::TextWrapped("%s",error.c_str());
                ImGui::EndTooltip();
            }
        }
        ImGui::EndCombo();
    }
}


/* Repack chosen materials into the map texture arena, retaining the donor sky
   and the separate object/animated texture arenas. */
struct PackedCatalogueMaterials {
    uint8_t primary[13][0x90]{},blend[13][0x90]{};
    std::vector<uint8_t> packets;
};
static bool pack_catalogue_materials(int donor,const int primary[13],const int blend[13],
    const PortSurfaceNoise &noise,PackedCatalogueMaterials &result,std::string &error){
    auto put64=[](uint8_t *p,uint64_t v){for(int i=0;i<8;i++)p[i]=uint8_t(v>>(i*8));};
    auto get64=[](const uint8_t *p){uint64_t v=0;for(int i=0;i<8;i++)v|=uint64_t(p[i])<<(i*8);return v;};
    uint8_t *raw=nullptr;size_t length=0;
    if(!port_generated_packets_from_disc(donor,&raw,&length)){error="Cannot read map texture uploads.";return false;}
    std::vector<uint8_t> original(raw,raw+length),vram(GSN_VRAM_BYTES);
    free(raw);
    size_t offsets[7]={};
    for(int i=0;i<6;i++){
        size_t at=offsets[i];
        if(at+16>original.size()){error="Invalid texture upload.";return false;}
        size_t bytes=(size_t(texture_u32(original.data()+at))+1)*16;
        if(bytes>original.size()-at){error="Invalid texture upload size.";return false;}
        offsets[i+1]=at+bytes;
        if(bytes<128)continue;
        const uint8_t *p=original.data()+at;
        size_t image=(get64(p+0x70)&0x7fff)*16;
        if(image>bytes-128){error="Unsupported texture upload.";return false;}
        if((get64(p+0x60)&3)==0){
            GsnUpload upload{};
            gsn_upload_begin(&upload,get64(p+0x30),get64(p+0x40),get64(p+0x50));
            gsn_upload_data(&upload,vram.data(),p+128,image,nullptr,nullptr);
        }
    }
    constexpr unsigned first=0x2e40,last=0x3bc0;
    std::vector<bool> occupied(0x4000);
    auto protect=[&](uint64_t tex){
        unsigned width=1u<<((tex>>26)&15),height=1u<<((tex>>30)&15);
        unsigned psm=(tex>>20)&63,bp=tex&0x3fff,bw=(tex>>14)&63;
        if(width>1024||height>1024||!bw)return;
        for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
            int nibble;
            unsigned address=gsn_vram_offset(psm,bp,bw,x,y,&nibble);
            if(address<GSN_VRAM_BYTES)occupied[address/256]=true;
        }
        if(psm==GSN_PSMT4||psm==GSN_PSMT8){
            unsigned palette=(tex>>37)&0x3fff;
            for(unsigned i=palette;i<std::min(0x4000u,palette+32);i++)occupied[i]=true;
        }
    };
    uint8_t sky_record[128],*sky=nullptr;size_t sky_size=0;
    if(port_generated_sky_from_disc(donor,sky_record,&sky,&sky_size)){
        // Check model blocks for TEX0 register writes so every sky material is protected.
        for(size_t at=0;at+16<=sky_size;at+=8)
            if((get64(sky+at+8)&255)==6)protect(get64(sky+at));
        free(sky);
    }
    // Texture scroll sources must survive repacking as well.
    PortGeneratedEnvironment env{};
    if(port_generated_environment_read(donor,&env)){
        for(size_t at=0;at+16<=sizeof(env.scroll_copy_textures);at+=16){
            uint64_t tex=get64(env.scroll_copy_textures+at);
            if(tex)protect(tex);
        }
    }
    auto allocate=[&](unsigned blocks)->int{
        for(unsigned at=first;at+blocks<=last;at+=32){
            bool free=true;for(unsigned j=0;j<blocks;j++)if(occupied[at+j]){free=false;break;}
            if(!free)continue;
            for(unsigned j=0;j<blocks;j++)occupied[at+j]=true;
            return int(at);
        }
        return -1;
    };
    std::map<uint64_t,uint64_t> loaded;
    for(int pass=0;pass<2;pass++)for(int i=0;i<13;i++){
        int ref=pass?blend[i]:primary[i];
        int map=ref>=65536?(ref>>16)-1:donor,index=ref&65535;
        uint8_t *header=pass?result.blend[i]:result.primary[i];
        if(pass&&!noise.blend_enabled[i]){std::memcpy(header,result.primary[i],0x90);continue;}
        if(!port_generated_model_donor_read(map,index,index,header,header)){
            error="A selected catalogue material is unavailable.";return false;
        }
        ViewedMapTexture preview;ViewedObjectInfo info{};std::string why;
        if(!load_map_texture_preview(map,index,false,0,preview,info,why)){error=why;return false;}
        uint64_t id=14695981039346656037ull;
        for(uint32_t pixel:preview.pixels){id^=pixel;id*=1099511628211ull;}
        id^=uint64_t(preview.width)<<32|unsigned(preview.height);
        auto found=loaded.find(id);uint64_t tex=0;
        if(found!=loaded.end())tex=found->second;
        else{
            std::map<uint32_t,unsigned> palette;
            for(uint32_t pixel:preview.pixels)palette.emplace(pixel,unsigned(palette.size()));
            bool indexed=palette.size()<=256;
            unsigned bw=unsigned((preview.width+63)/64);
            if(indexed)bw=(bw+1)&~1u;
            unsigned page_height=indexed?64:32;
            unsigned blocks=bw*64*((preview.height+page_height-1)/page_height)*page_height*(indexed?1:4)/256;
            int bp=allocate((blocks+31)&~31u),cbp=indexed?allocate(32):0;
            if(bp<0||cbp<0){error="Selected textures exceed the map texture arena. Choose fewer unique or smaller textures.";return false;}
            unsigned psm=indexed?GSN_PSMT8:GSN_PSMCT32;
            for(unsigned y=0;y<unsigned(preview.height);y++)for(unsigned x=0;x<unsigned(preview.width);x++){
                uint32_t pixel=preview.pixels[size_t(y)*preview.width+x];
                uint32_t value=indexed?palette[pixel]:(pixel&0xffffff)|((pixel>>25)<<24);
                gsn_vram_write(vram.data(),psm,bp,bw,x,y,value);
            }
            if(indexed)for(const auto &colour:palette){
                unsigned slot=colour.second;
                slot=(slot&0xe7)|((slot&8)<<1)|((slot&16)>>1);
                uint32_t pixel=colour.first;
                gsn_vram_write(vram.data(),GSN_PSMCT32,cbp,1,slot%16,slot/16,
                               (pixel&0xffffff)|((pixel>>25)<<24));
            }
            unsigned tw=0,th=0;while((1u<<tw)<unsigned(preview.width))tw++;while((1u<<th)<unsigned(preview.height))th++;
            tex=uint64_t(bp)|(uint64_t(bw)<<14)|(uint64_t(psm)<<20)|(uint64_t(tw)<<26)|
                (uint64_t(th)<<30)|(1ull<<34)|(uint64_t(cbp)<<37)|(1ull<<61);
            loaded[id]=tex;
        }
        put64(header+0x40,tex);
    }
    std::vector<uint8_t> upload(16);
    for(unsigned bp=first;bp<last;){
        unsigned blocks=std::min(1024u,last-bp),height=blocks;
        size_t bytes=size_t(64)*height*4,at=upload.size();
        upload.resize(at+112+bytes);
        uint8_t *p=upload.data()+at;
        // One VIF DIRECT contains the GIF register packet and its IMAGE data.
        put64(p,0);put64(p+8,uint64_t(0x51000000u|unsigned((96+bytes)/16))<<32);
        put64(p+16,4ull|(1ull<<60));put64(p+24,14);
        put64(p+32,uint64_t(bp)<<32|1ull<<48);put64(p+40,0x50);
        put64(p+48,0);put64(p+56,0x51);
        put64(p+64,64ull|uint64_t(height)<<32);put64(p+72,0x52);
        put64(p+80,0);put64(p+88,0x53);
        put64(p+96,bytes/16|(1ull<<15)|(2ull<<58));put64(p+104,0);
        for(unsigned y=0;y<height;y++)for(unsigned x=0;x<64;x++){
            uint32_t pixel=gsn_vram_read(vram.data(),GSN_PSMCT32,bp,1,x,y);
            std::memcpy(p+112+(size_t(y)*64+x)*4,&pixel,4);
        }
        bp+=blocks;
    }
    unsigned qwc=unsigned(upload.size()/16-1);std::memcpy(upload.data(),&qwc,4);
    // Packet 5 is submitted after donor uploads in both the main and late
    // surface passes. Install the atlas there before either pass samples it.
    size_t at=offsets[5],end=offsets[6];
    if(size_t(texture_u32(original.data()+at))+qwc>65535){
        error="Packed texture upload exceeds the DMA packet limit.";return false;
    }
    result.packets.insert(result.packets.end(),original.begin(),original.begin()+end);
    result.packets.insert(result.packets.end(),upload.begin()+16,upload.end());
    unsigned combined=texture_u32(original.data()+at)+qwc;
    std::memcpy(result.packets.data()+at,&combined,4);
    unsigned model_qwc=texture_u32(original.data()+at),marker=0x43415435;
    std::memcpy(result.packets.data()+at+4,&model_qwc,4);
    std::memcpy(result.packets.data()+at+8,&marker,4);
    result.packets.insert(result.packets.end(),original.begin()+end,original.end());
    unsigned shared_offset=unsigned(result.packets.size()-at);
    std::memcpy(result.packets.data()+at+12,&shared_offset,4);
    result.packets.insert(result.packets.end(),original.begin()+at,original.begin()+end);
    return true;
}


struct PrefabSpawnChoice { int map=0,index=0,count=1,zone=1,door_index=-1; };
struct PrefabCatalogueEntry { int map,index;ViewedObjectInfo info;std::string label; };
static std::vector<PrefabCatalogueEntry> prefab_catalogue;
static void scan_prefab_catalogue(){
    static int map=0,index=0,frame=-1;
    if(frame==ImGui::GetFrameCount()||map>=128)return;
    frame=ImGui::GetFrameCount();
    for(int step=0;step<8&&map<128;step++){
        ViewedObjectInfo info;uint32_t sector,size;uint8_t header[128];
        if(!read_object_info(map,index,info,sector,size,header)||index>=info.count){map++;index=0;continue;}
        if(info.model_index>=0&&info.texture_count){
            const char *kind=info.kind==4?"Chest":info.kind==21?"Container":
                (info.kind==1||info.kind==2||info.kind==6||info.kind==17)?"Door":"Object";
            char label[192];std::snprintf(label,sizeof(label),"%s %03d / %03d %s / prefab %d",
                kind,info.main_index,map,port_teleport_map_name(map),index);
            prefab_catalogue.push_back({map,index,info,label});
        }
        index++;
    }
}
struct DoorPrefabChoice { int map=-1,index=-1,object_id=26; };
struct DoorPlacementOptions {
    bool enabled=true;int small_max_width=1;
    DoorPrefabChoice big{},small{-1,-1,55};
};
struct GeneratedDoorPlacement {
    float x,z,yaw,width,height;bool small;std::vector<int> cells;
};
static std::vector<GeneratedDoorPlacement> plan_doors(const FloorPlan &p,const std::vector<uint8_t> &zones,
    const DoorPlacementOptions &o,const GeneratedWallTrimmings &trim,float chamber_height,float corridor_height){
    std::vector<GeneratedDoorPlacement> out;
    float depth=std::max({trim.wall_depth,trim.corridor_wall_depth,trim.cave_beam_depth});
    for(int t=0;t<3;t++){
        if(trim.trim[t].enabled)depth=std::max(depth,float(trim.trim[t].depth));
        if(trim.corridor_trim[t].enabled)depth=std::max(depth,float(trim.corridor_trim[t].depth));
    }
    if(!o.enabled||!trim.beam_enabled||depth<=0||chamber_height==corridor_height||zones.size()!=size_t(p.width*p.height))return out;
    auto side=[&](int axis,int line,int at){
        int a=axis?((line-1)*p.width+at):(at*p.width+line-1);
        int b=axis?(line*p.width+at):(at*p.width+line);
        if(!p.cells[a]||!p.cells[b]||zones[a]<1||zones[a]>2||zones[b]<1||zones[b]>2||zones[a]==zones[b])return 0;
        return zones[a]==1?1:-1;
    };
    for(int axis=0;axis<2;axis++)for(int line=1;line<(axis?p.height:p.width);line++){
        for(int at=0;at<(axis?p.width:p.height);){
            int orientation=side(axis,line,at);if(!orientation){at++;continue;}
            int begin=at;while(at<(axis?p.width:p.height)&&side(axis,line,at)==orientation)at++;
            int span=at-begin;GeneratedDoorPlacement d{};
            /* Vertical beams sit outside the run endpoints, leaving its full width clear.
               Both beams project toward the Corridor side of the transition wall. */
            float normal_offset=orientation*depth*0.5f;
            d.x=axis?(begin+span*0.5f)*256:line*256+normal_offset;
            d.z=axis?line*256+normal_offset:(begin+span*0.5f)*256;
            d.yaw=axis?0:1.57079632679f;d.width=span*256;
            d.height=std::min(chamber_height,corridor_height)-(trim.sill_enabled?trim.sill_height:0)-(trim.transom_enabled?trim.transom_height:0);
            d.small=span<=o.small_max_width;
            for(int k=begin;k<at;k++){
                d.cells.push_back(axis?(line-1)*p.width+k:k*p.width+line-1);
                d.cells.push_back(axis?line*p.width+k:k*p.width+line);
            }
            if(d.height>0)out.push_back(std::move(d));
        }
    }
    return out;
}
static bool resolve_door_prefab(const DoorPrefabChoice &choice,int &map,int &index){
    if(choice.map>=0){map=choice.map;index=choice.index;return true;}
    static std::vector<std::array<int,3>> cache;
    for(const auto &entry:cache)if(entry[0]==choice.object_id){map=entry[1];index=entry[2];return true;}
    for(int m=0;m<128;m++){
        ViewedObjectInfo info;uint32_t sector,size;uint8_t header[128];
        for(int i=0;read_object_info(m,i,info,sector,size,header)&&i<info.count;i++)
            if(info.main_index==choice.object_id&&info.model_index>=0){map=m;index=i;cache.push_back({choice.object_id,m,i});return true;}
    }
    return false;
}
/* Measure the closed pose, including the leaf joint offsets. Native door files
   use wide vertices and first-key poses; fitting the record also scales interaction points. */
static bool door_closed_bounds(const ViewedObjectInfo &info,const std::vector<uint8_t> &model,
    const std::vector<uint8_t> &motion,float low[3],float high[3]){
    if(!info.skinned||model.size()<0x210||motion.size()<16)return false;
    unsigned parts=texture_u16(model.data()+4),count=texture_u32(motion.data()+4);
    if(!parts||parts>64||0x210+parts*16>model.size()||info.closed_animation>=count)return false;
    size_t md=16+size_t(count)*16;
    for(unsigned i=0;i<info.closed_animation;i++){
        if(md+16>motion.size())return false;md+=texture_u32(motion.data()+md);
    }
    if(md+16+parts*16>motion.size())return false;
    size_t vectors=md+texture_u32(motion.data()+md+4);
    struct Pose { float pos[3],rot[3],scale[3]; };std::vector<Pose> poses(parts);
    for(unsigned part=0;part<parts;part++){
        size_t key=md+texture_u32(motion.data()+md+16+part*16+8);
        if(key+18>motion.size())return false;
        for(int group=0;group<3;group++){
            size_t v=vectors+size_t(texture_u16(motion.data()+key+(group==0?4:group==1?10:16)))*12;
            if(v+12>motion.size())return false;
            std::memcpy(group==0?poses[part].pos:group==1?poses[part].rot:poses[part].scale,motion.data()+v,12);
        }
    }
    for(int a=0;a<3;a++){low[a]=1e30f;high[a]=-1e30f;}
    bool found=false;
    for(unsigned part=0;part<parts;part++){
        size_t table=0x210+part*16,block=texture_u32(model.data()+table);
        unsigned blocks=texture_u16(model.data()+table+4);
        for(unsigned b=0;b<blocks;b++){
            if(block+0xb0>model.size())return false;
            unsigned vertices=texture_u16(model.data()+block+0x90)&32767;
            size_t next=block+(size_t(texture_u16(model.data()+block))+1)*16;
            if(next>model.size()||block+0xb0+size_t(vertices)*64>next)return false;
            for(unsigned v=0;v<vertices;v++){
                float p[3];std::memcpy(p,model.data()+block+0xb0+v*64,12);
                int joint=int(part);
                for(unsigned level=0;joint>=0&&level<parts;level++){
                    const auto &pose=poses[joint];for(int a=0;a<3;a++)p[a]*=pose.scale[a];
                    for(int a=0;a<3;a++){
                        int u=(a+1)%3,w=(a+2)%3;float c=std::cos(pose.rot[a]),sn=std::sin(pose.rot[a]);
                        float pu=p[u]*c-p[w]*sn,pw=p[u]*sn+p[w]*c;p[u]=pu;p[w]=pw;
                    }
                    for(int a=0;a<3;a++)p[a]+=pose.pos[a];
                    joint=int(int8_t(model[0x210+joint*16+7]));
                }
                for(int a=0;a<3;a++){if(!std::isfinite(p[a]))return false;low[a]=std::min(low[a],p[a]);high[a]=std::max(high[a],p[a]);}found=true;
            }
            block=next;
        }
    }
    return found&&high[0]-low[0]>1&&high[1]-low[1]>1;
}
struct PackedPrefabs {
    int skipped=0;
    std::vector<uint8_t> reserved;
    std::vector<ImVec2> positions;
    PortPrefabImage image{};
    std::vector<uint8_t> records,plain,skinned,collisions,motions;
};
static bool pack_prefabs(const FloorPlan &plan,const std::vector<uint8_t> &zones,
    int entrance,int trader,const std::vector<PrefabSpawnChoice> &choices,
    const std::vector<PortEnemyPlacement> &enemies,const std::vector<PortItemPlacement> &items,
    int seed,PackedPrefabs &out,std::string &error,const std::vector<int> &priority_cells={},int stool_cell=0,float stool_y_adjust=0,const uint8_t *cuts=nullptr,const DoorPlacementOptions *door_options=nullptr,
    const GeneratedWallTrimmings *door_trim=nullptr,float chamber_height=512,float corridor_height=384){
    std::vector<uint8_t> occupied(size_t(plan.width)*plan.height);
    out.reserved.assign(occupied.size(),0);
    for(int cell:priority_cells)if(cell>0)occupied[cell-1]=out.reserved[cell-1]=1;
    occupied[entrance]=out.reserved[entrance]=1;
    if(trader)occupied[trader-1]=out.reserved[trader-1]=1;
    for(const auto &enemy:enemies)occupied[enemy.y*plan.width+enemy.x]=1;
    for(const auto &item:items)occupied[item.y*plan.width+item.x]=1;
    std::mt19937 rng(unsigned(seed)^0x73bc91u);
    auto put16=[](uint8_t *p,unsigned v){p[0]=uint8_t(v);p[1]=uint8_t(v>>8);};
    std::vector<PrefabSpawnChoice> placed_choices;
    auto doors=door_options&&door_trim?plan_doors(plan,zones,*door_options,*door_trim,chamber_height,corridor_height):std::vector<GeneratedDoorPlacement>{};
    for(size_t i=0;i<doors.size();i++){
        int map,index;const auto &pick=doors[i].small?door_options->small:door_options->big;
        if(!resolve_door_prefab(pick,map,index)){error="A selected door prefab is unavailable.";return false;}
        placed_choices.push_back({map,index,1,-2,int(i)});
    }
    placed_choices.insert(placed_choices.end(),choices.begin(),choices.end());
    struct Resource { int map,index;bool portal;unsigned model,mesh,motion; };
    std::vector<Resource> resources;
    int symbol_map=-1,symbol_index=-1;
    if(trader){
        static int cached_map=-1,cached_index=-1;
        if(cached_map<0)for(int map=0;map<128&&cached_map<0;map++){
            ViewedObjectInfo info;uint32_t sector,size;uint8_t header[128];
            for(int index=0;read_object_info(map,index,info,sector,size,header)&&index<info.count;index++)
                if(info.main_index==253&&info.model_index>=0){cached_map=map;cached_index=index;break;}
        }
        symbol_map=cached_map;symbol_index=cached_index;
        if(symbol_map<0){error="Symbol of Passage (object 253) is unavailable on the disc.";return false;}
        placed_choices.push_back({symbol_map,symbol_index,1,0});
    }
    int stool_map=-1,stool_index=-1;
    if(stool_cell){
        static int cached_map=-1,cached_index=-1;
        if(cached_map<0)for(int map=0;map<128&&cached_map<0;map++){
            ViewedObjectInfo info;uint32_t sector,size;uint8_t header[128];
            for(int index=0;read_object_info(map,index,info,sector,size,header)&&index<info.count;index++)
                if(info.main_index==59&&info.model_index>=0){cached_map=map;cached_index=index;break;}
        }
        stool_map=cached_map;stool_index=cached_index;
        if(stool_map<0){error="Stool (object 059) is unavailable on the disc.";return false;}
        placed_choices.push_back({stool_map,stool_index,1,-1});
    }
    for(const auto &choice:placed_choices){
        bool door=choice.door_index>=0;
        bool stool=choice.zone==-1&&choice.map==stool_map&&choice.index==stool_index;
        bool portal=choice.zone==0&&choice.map==symbol_map&&choice.index==symbol_index;
        if(!choice.count)continue;
        if(door&&std::any_of(doors[choice.door_index].cells.begin(),doors[choice.door_index].cells.end(),[&](int cell){return occupied[cell]!=0;})){
            out.skipped++;continue;
        }
        ViewedObjectInfo info;uint32_t sector,size;uint8_t header[128];
        if(!read_object_info(choice.map,choice.index,info,sector,size,header)||info.model_index<0){
            error="A selected prefab is unavailable.";return false;
        }
        std::vector<uint8_t> source(size);
        if(!texture_disc_bytes(sector,size,0,source.data(),size))return false;
        auto model_file=[&](unsigned offset,int index,std::vector<uint8_t> &blob){
            for(int n=0;n<=index;n++){
                if(offset+64>size)return false;
                unsigned model=texture_u32(source.data()+offset);
                if(model<64||model>size-offset||size-offset-model<16)return false;
                unsigned textures=texture_u32(source.data()+offset+model);
                if(textures<16||textures>size-offset-model)return false;
                if(n==index){blob.assign(source.begin()+offset,source.begin()+offset+model+textures);return true;}
                offset+=model+textures;
            }
            return false;
        };
        auto mesh_file=[&](unsigned offset,int index,std::vector<uint8_t> &blob){
            for(int n=0;n<=index;n++){
                if(offset+0x50>size)return false;
                unsigned bytes=texture_u32(source.data()+offset+0x14);
                if(bytes<0x50||bytes>size-offset)return false;
                if(n==index){blob.assign(source.begin()+offset,source.begin()+offset+bytes);return true;}
                offset+=bytes;
            }
            return false;
        };
        auto motion_file=[&](unsigned offset,int index,std::vector<uint8_t> &blob){
            for(int n=0;n<=index;n++){
                if(offset+16>size)return false;
                unsigned count=texture_u32(source.data()+offset+4);
                size_t end=offset+16ull+count*16ull;
                if(count>1024||end>size)return false;
                for(unsigned m=0;m<count;m++){
                    if(end+16>size)return false;
                    unsigned bytes=texture_u32(source.data()+end);
                    if(bytes<16||bytes>size-end)return false;
                    end+=bytes;
                }
                if(n==index){blob.assign(source.begin()+offset,source.begin()+end);return true;}
                offset=unsigned(end);
            }
            return false;
        };
        std::vector<uint8_t> model,mesh,motion;
        if(!model_file(texture_u32(header+(info.skinned?0x10:0x0c)),info.model_index,model)||
           (info.definition_collision!=65535&&info.collision_mesh!=65535&&
             !mesh_file(texture_u32(header+0x14),info.collision_mesh,mesh))||
           ((info.native_flags&0x200)&&info.motion!=65535&&
             !motion_file(texture_u32(header+0x18),info.motion,motion))){
            error="Could not load a prefab model, collision or animation.";return false;
        }
        float door_low[3]={},door_high[3]={};
        if(door&&(!(info.kind==1||info.kind==2||info.kind==6||info.kind==17)||
            !door_closed_bounds(info,model,motion,door_low,door_high))){error="Selected door prefab has no supported native door pose.";return false;}
        size_t record_at=0x17c0+size_t(texture_u16(header+0x3c))*128+
            size_t(texture_u16(header+0x3e))*64+512+size_t(choice.index)*128;
        if(record_at+128>size)return false;
        float scale=std::max(std::abs(info.scale[0]),std::abs(info.scale[2]));
        float radius=info.collision_radius;
        if(mesh.size()>=0x14){float mesh_radius;std::memcpy(&mesh_radius,mesh.data()+0x10,4);radius=std::max(radius,mesh_radius);}
        if(!std::isfinite(radius)||!std::isfinite(scale)||radius<0||scale<=0){
            error="Prefab has invalid dimensions.";return false;
        }
        // A centred object can use the half-cell between its origin and a wall.
        // Small props therefore fit a one-cell-wide corridor.
        int clearance=std::max(0,int(std::ceil((radius*scale-128.0f)/256.0f)));
        if(portal||stool||door)clearance=0;
        if(clearance>std::max(plan.width,plan.height)){out.skipped+=choice.count;continue;}
        for(int n=0;n<choice.count;n++){
            std::vector<int> cells;
            for(int cell=0;!portal&&!stool&&!door&&cell<plan.width*plan.height;cell++){
                if(plan.cells[cell]!=1||occupied[cell]||(!zones.empty()&&zones[cell]!=(choice.zone==1?1:2)))continue;
                // Leave neighbouring cells free for the player's approach and object footprint.
                int x=cell%plan.width,y=cell/plan.width;
                bool clear=true;
                for(int dy=-clearance;dy<=clearance;dy++)for(int dx=-clearance;dx<=clearance;dx++){
                    int nx=x+dx,ny=y+dy;
                    if(nx<0||ny<0||nx>=plan.width||ny>=plan.height||
                       plan.cells[ny*plan.width+nx]!=1||occupied[ny*plan.width+nx])clear=false;
                }
                if(clear&&port_generated_obstruction_safe(&plan,out.reserved.data(),cell,clearance))cells.push_back(cell);
            }
            if(portal)cells={trader-1};
            if(stool)cells={stool_cell-1};
            if(door)cells={doors[choice.door_index].cells[0]};
            if(cells.empty()){out.skipped+=choice.count-n;break;}
            if(out.image.count>=unsigned(portal||stool?66:64)){out.skipped+=choice.count-n;break;}
            int cell=cells[rng()%cells.size()],x=cell%plan.width,y=cell/plan.width;
            if(door)for(int c:doors[choice.door_index].cells)occupied[c]=out.reserved[c]=1;
            if(!portal&&!stool&&!door)for(int dy=-clearance;dy<=clearance;dy++)for(int dx=-clearance;dx<=clearance;dx++)occupied[(y+dy)*plan.width+x+dx]=out.reserved[(y+dy)*plan.width+x+dx]=1;
            size_t at=out.records.size();out.records.insert(out.records.end(),source.begin()+record_at,source.begin()+record_at+128);
            uint8_t *record=out.records.data()+at;
            float position[3]={(x+0.5f)*256,GENERATED_FLOOR_Y,(y+0.5f)*256};
            if(portal){
                // Object 253's posed mesh spans -200..200 in X and Z.
                // Fit the visual to one 256-unit tile; the separate center trigger remains 64x64.
                const float tile_scale=256.0f/400.0f;
                for(int axis=0;axis<3;axis++)std::memcpy(record+0x20+axis*4,&tile_scale,4);
                mesh.clear();motion.clear();
                std::memset(record+0x38,0,0x28);
            }
            float stool_yaw=0;
            if(stool){
                if(!port_generated_npc_position(&plan,cuts,stool_cell,0,position,&stool_yaw)){
                    error="Invalid Story NPC stool placement.";return false;
                }
                position[1]=GENERATED_FLOOR_Y+stool_y_adjust;
            }
            if(door){
                const auto &d=doors[choice.door_index];
                float scales[3]={d.width/(door_high[0]-door_low[0]),d.height/(door_high[1]-door_low[1]),1};
                float center_x=(door_low[0]+door_high[0])*0.5f*scales[0];
                float center_z=(door_low[2]+door_high[2])*0.5f;
                position[0]=d.x-center_x*std::cos(d.yaw)-center_z*std::sin(d.yaw);
                position[2]=d.z+center_x*std::sin(d.yaw)-center_z*std::cos(d.yaw);
                position[1]=GENERATED_FLOOR_Y-(door_trim->sill_enabled?door_trim->sill_height:0)-door_high[1]*scales[1];
                std::memcpy(record+0x20,scales,12);
            }
            std::memcpy(record,position,12);
            float zero=0;std::memcpy(record+0x10,&zero,4);std::memcpy(record+0x14,&zero,4);std::memcpy(record+0x18,&zero,4);
            if(stool)std::memcpy(record+0x14,&stool_yaw,4);
            if(door)std::memcpy(record+0x14,&doors[choice.door_index].yaw,4);
            // A generated placement gets its own identity and native interaction, without donor event links.
            std::memset(record+0x38,0,8);record[0x3a]=uint8_t(out.image.count+1);record[0x3b]=255;
            record[0x3c]=record[0x3d]=255;
            put16(record+0x40,0);put16(record+0x42,0);put16(record+0x58,0);
            auto resource=std::find_if(resources.begin(),resources.end(),[&](const Resource &r){return r.map==choice.map&&r.index==choice.index&&r.portal==portal;});
            if(resource==resources.end()){
                Resource r{choice.map,choice.index,portal,info.skinned?out.image.skinned_count++:out.image.plain_count++,65535,65535};
                auto &models=info.skinned?out.skinned:out.plain;models.insert(models.end(),model.begin(),model.end());
                if(!mesh.empty()){r.mesh=out.image.collision_count++;out.collisions.insert(out.collisions.end(),mesh.begin(),mesh.end());}
                if(!motion.empty()){r.motion=out.image.motion_count++;out.motions.insert(out.motions.end(),motion.begin(),motion.end());}
                resources.push_back(r);resource=resources.end()-1;
            }
            put16(record+0x32,resource->model);put16(record+0x34,resource->mesh);put16(record+0x36,resource->motion);
            if(door){
                /* Generated doors start closed, unlocked, and without donor event links. */
                std::memset(record+0x44,0,16);
                out.positions.emplace_back(doors[choice.door_index].x/256,doors[choice.door_index].z/256);
            }else if(!portal&&!stool)out.positions.emplace_back(x+0.5f,y+0.5f);
            out.image.count++;
        }
    }
    out.image.placements=out.records.data();
    out.image.plain_models=out.plain.data();out.image.plain_bytes=out.plain.size();
    out.image.skinned_models=out.skinned.data();out.image.skinned_bytes=out.skinned.size();
    out.image.collisions=out.collisions.data();out.image.collision_bytes=out.collisions.size();
    out.image.motions=out.motions.data();out.image.motion_bytes=out.motions.size();
    return true;
}

void texture_viewer_section() {
    if (!ImGui::CollapsingHeader("Texture Viewer")) return;
    static int map = 0, record_index = 0, object_index = 0, character_index=0,item_index=0;
    static int object_texture = 0,character_texture=0,item_texture=0;
    static int viewer_mode=0;static bool load_on_change=false;
    static ViewedMapTexture preview;
    static std::string message;
    static int shown_map = -1, shown_index = -1, shown_object_texture=-1;
    static int shown_mode=0;
    static int count_map = -1, model_count = 0, object_count = 0,character_count=0,item_count=0;
    static ViewedObjectInfo selected_info,shown_info;
    static ViewedCharacterInfo character_info;
    static ViewedItemInfo item_info;
    static int item_info_map=-1,item_info_index=-1;static bool item_info_valid=false;
    static int character_info_map=-1,character_info_index=-1;
    static bool character_info_valid=false;
    static int info_map=-1,info_index=-1;
    static bool info_valid=false;
    int previous_map=map;
    char label[96];
    std::snprintf(label, sizeof(label), "%03d %s", map, port_teleport_map_name(map));
    if (ImGui::BeginCombo("Disc map##texture_viewer", label)) {
        for (int i = 0; i < port_teleport_map_count(); ++i) {
            int candidate = port_teleport_map(i);
            std::snprintf(label, sizeof(label), "%03d %s", candidate, port_teleport_map_name(candidate));
            if (ImGui::Selectable(label, candidate == map)) map = candidate;
        }
        ImGui::EndCombo();
    }
    if (count_map != map) {
        PortGeneratedEnvironment donor{};
        bool loaded=port_generated_environment_read(map,&donor)!=0;
        model_count=loaded?int(texture_u16(donor.header+0x2c)):0;
        object_count=loaded?int(texture_u16(donor.header+0x40)):0;
        character_count=loaded?int(texture_u16(donor.header+0x42)):0;
        item_count=loaded?int(texture_u16(donor.header+0x44)):0;
        count_map = map;
    }
    int previous_mode=viewer_mode;
    ImGui::Combo("Texture Viewer mode",&viewer_mode,"Map textures\0Object textures\0Character textures\0Item textures\0");
    bool object_mode=viewer_mode==1,character_mode=viewer_mode==2,item_mode=viewer_mode==3;
    ImGui::Checkbox("Load texture on index change", &load_on_change);
    int &index=object_mode?object_index:(character_mode?character_index:(item_mode?item_index:record_index));
    bool changed=ImGui::InputInt(object_mode?"Map object index":(character_mode?"Map character spawn index":(item_mode?"Map fixed item index":"Texture index (record model)")), &index);
    index = std::clamp(index, 0, std::max(0, (object_mode?object_count:(character_mode?character_count:(item_mode?item_count:model_count)))-1));
    if(object_mode){
        ImGui::TextDisabled("Map object indices: 0 to %d",std::max(0,object_count-1));
        uint32_t sector=0,size=0;uint8_t header[0x80];
        if(info_map!=map||info_index!=index){
            info_map=map;info_index=index;
            info_valid=object_count&&read_object_info(map,index,selected_info,sector,size,header);
        }
        if(info_valid){
            ImGui::Text("Main index (param/obj.prm): %d",selected_info.main_index);
            if(selected_info.model_index>=0)
                ImGui::Text("Map-local %s model index: %d",selected_info.skinned?"skinned":"plain",
                            selected_info.model_index);
            else ImGui::TextDisabled("This object has no model.");
            if(ImGui::TreeNode("Object placement and definition")){
                const auto &o=selected_info;
                ImGui::Text("Kind: %u | Breakable: %s | Toughness: %u",o.kind,o.breakable?"yes":"no",o.toughness);
                ImGui::Text("Position: %.2f, %.2f, %.2f",o.position[0],o.position[1],o.position[2]);
                ImGui::Text("Rotation (raw): %.3f, %.3f, %.3f",o.rotation[0],o.rotation[1],o.rotation[2]);
                ImGui::Text("Scale: %.3f, %.3f, %.3f",o.scale[0],o.scale[1],o.scale[2]);
                ImGui::Text("Collision mesh: %u | Motion: %u",o.collision_mesh,o.motion);
                ImGui::Text("Definition model: %u | Collision: %u",o.definition_model,o.definition_collision);
                ImGui::Text("Collision radius: %.2f | Interaction radius: %.2f",o.collision_radius,o.interact_radius);
                ImGui::Text("Facing angle: %.2f | Sound range: %.2f",o.facing_angle,o.sound_range);
                ImGui::Text("Use script: %u | Break script: %u | Item-use script: %u",o.use_script,o.break_script,o.item_use_script);
                ImGui::Text("Appear effect: %u (model point %u) | Break effect: %u",o.appear_effect,o.effect_point,o.break_effect);
                ImGui::Text("Touch status: %u | Linked object ID: %u | Definition flags: 0x%08X",o.touch_status,o.linked_object,o.definition_flags);
                if(o.kind==9){
                    ImGui::Text("Light RGB: %d, %d, %d | Owner: %d",o.params[0],o.params[1],o.params[2],o.params[3]);
                    ImGui::Text("Light flag: %d | Linked owner: %d | Sort: %d | Model point: %d",o.params[4],o.params[5],o.params[6],o.params[7]);
                    ImGui::TextDisabled("Light is emitted by its kind and parameters; it has no required visual-effect ID.");
                }else if(o.kind==3||o.kind==4){
                    ImGui::Text("Held item ID: %d",o.params[0]);
                    if(o.kind==4)ImGui::Text("Chest key item ID: %d | Gold: %d",o.params[1],o.params[2]);
                }else ImGui::TextDisabled("Kind parameters have object-specific meanings; no universal item drop.");
                ImGui::Text("Kind parameters (raw): %d, %d, %d, %d, %d, %d, %d, %d",
                            o.params[0],o.params[1],o.params[2],o.params[3],o.params[4],o.params[5],o.params[6],o.params[7]);
                ImGui::TreePop();
            }
        }else ImGui::TextDisabled("Object definition unavailable.");
        changed |= ImGui::InputInt("Object texture entry",&object_texture);
        object_texture=std::clamp(object_texture,0,std::max(0,selected_info.texture_count-1));
        if(info_valid)ImGui::TextDisabled("Available object textures: %d (entries 0 to %d)",
                                          selected_info.texture_count,std::max(0,selected_info.texture_count-1));
    }else if(character_mode){
        ImGui::TextDisabled("Character spawn indices: 0 to %d",std::max(0,character_count-1));
        if(character_info_map!=map||character_info_index!=index){
            character_info_map=map;character_info_index=index;
            character_info_valid=character_count&&read_character_info(map,index,character_info);
        }
        if(character_info_valid){
            const auto &c=character_info;
            ImGui::Text("Character type (chr.prm): %u | Model file: c%04u.chr",c.type,c.model);
            if(ImGui::TreeNode("Character placement")){
                ImGui::Text("Position: %.2f, %.2f, %.2f",c.position[0],c.position[1],c.position[2]);
                ImGui::Text("Rotation (raw): %.3f, %.3f, %.3f",c.rotation[0],c.rotation[1],c.rotation[2]);
                ImGui::Text("Scale: %.3f, %.3f, %.3f",c.scale[0],c.scale[1],c.scale[2]);
                ImGui::Text("Spawn ID: %u | Flags: 0x%016llX",c.spawn_id,(unsigned long long)c.flags);
                ImGui::Text("Respawn death limit: %u | Distance: %u | Chance: %u%%",c.death_limit,c.respawn_distance?c.respawn_distance:1800,c.respawn_chance?c.respawn_chance:100);
                ImGui::Text("Spawn mode: %u | Variant: %u | Pool size: %u | Barrier level: %u",c.mode,c.variant,c.pool,c.barrier);
                ImGui::Text("Wander radius: %u | Wander height: %u | Wake distance: %u",c.wander?c.wander:1500,c.wander_height?c.wander_height:500,c.wake?c.wake:800);
                ImGui::Text("Despawn range: %u | Vertical despawn range: %u",c.despawn?c.despawn:2000,c.vertical_despawn);
                ImGui::Text("Death script: %u | Talk script: %u | Item-use script: %u",c.death_script,c.talk_script,c.item_script);
                ImGui::Text("Linked map objects: %u, %u | Script animation frame: %u",c.map_object,c.second_object,c.anim_frame);
                if(c.flags&(uint64_t(1)<<62)){
                    if(c.drop_item==0xffff)ImGui::Text("Placement drop override: none");
                    else ImGui::Text("Placement drop override: item %u",c.drop_item);
                }
                else ImGui::Text("Shared drops: %u (%u%%), then %u (%u%%); gold: %u",c.shared_drop,c.shared_chance,c.shared_drop2,c.shared_chance2,c.shared_gold);
                ImGui::TextDisabled("Respawn eligibility also depends on spawn flags and saved death count.");
                ImGui::TreePop();
            }
        }else ImGui::TextDisabled("Character placement or chr.prm definition unavailable.");
        changed |= ImGui::InputInt("Character texture entry",&character_texture);
        character_texture=std::max(0,character_texture);
    }else if(item_mode){
        ImGui::TextDisabled("Fixed item indices: 0 to %d",std::max(0,item_count-1));
        if(item_info_map!=map||item_info_index!=index){
            item_info_map=map;item_info_index=index;
            item_info_valid=item_count&&read_item_info(map,index,item_info);
        }
        if(item_info_valid){
            const auto &it=item_info;
            ImGui::Text("Item: %u %s | Map model kind: %u | Textures: %d",it.item,
                        item_catalog_name(it.item)?item_catalog_name(it.item):"Unknown",
                        it.model_kind,it.texture_count);
            if(ImGui::TreeNode("Fixed item placement")){
                ImGui::Text("Position: %.2f, %.2f, %.2f",it.position[0],it.position[1],it.position[2]);
                ImGui::Text("Rotation (raw): %.3f, %.3f, %.3f",it.rotation[0],it.rotation[1],it.rotation[2]);
                ImGui::Text("Scale: %.3f, %.3f, %.3f",it.scale[0],it.scale[1],it.scale[2]);
                ImGui::Text("Pickup script: %u | Required flag: %u",it.script,it.required_flag);
                ImGui::Text("Appearance chance: %u%% | Group: %u | Slot ID: %u",it.chance,it.group,it.slot);
                ImGui::TreePop();
            }
        }else ImGui::TextDisabled("Fixed item placement unavailable.");
        changed |= ImGui::InputInt("Item texture entry",&item_texture);
        item_texture=std::clamp(item_texture,0,std::max(0,item_info.texture_count-1));
    }else if(model_count)ImGui::TextDisabled("Record model indices: 0 to %d",model_count-1);
    else ImGui::TextDisabled("No record models available from this disc map.");
    if(ImGui::Button("View texture at index") ||
       (load_on_change&&(changed||previous_map!=map||previous_mode!=viewer_mode))){
        preview = {};
        message.clear();
        shown_map = map;
        shown_index = index;
        shown_mode=viewer_mode;
        shown_object_texture=character_mode?character_texture:(item_mode?item_texture:object_texture);
        shown_info={};
        if (character_mode&&!character_info_valid)message="Character placement unavailable.";
        else if(item_mode&&!item_info_valid)message="Fixed item placement unavailable.";
        else if (load_map_texture_preview(map,index,object_mode,shown_object_texture,preview,shown_info,message,
                                          character_mode?&character_info:nullptr,item_mode?&item_info:nullptr))
            message = "Texture loaded from disc map.";
    }
    if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
    if (preview.pixels.empty()) return;
    if(shown_mode==3)
        ImGui::Text("Map %03d, fixed item %d, texture %d: %d x %d",shown_map,shown_index,shown_object_texture,preview.width,preview.height);
    else if(shown_mode==2)
        ImGui::Text("Map %03d, character spawn %d, texture %d: %d x %d",shown_map,shown_index,shown_object_texture,preview.width,preview.height);
    else if(shown_mode==1)
        ImGui::Text("Map %03d, object %d, main index %d, texture %d: %d x %d",
                    shown_map,shown_index,shown_info.main_index,shown_object_texture,preview.width,preview.height);
    else ImGui::Text("Map %03d, model index %d: %d x %d", shown_map, shown_index, preview.width, preview.height);
    /* Draw sampled pixels directly in ImGui so the preview works with both
       the SDL and Vulkan presenters without backend-specific texture handles. */
    const int sample = std::max(1, (std::max(preview.width, preview.height) + 127) / 128);
    const float scale = std::min(3.f, 384.f / std::max(preview.width, preview.height));
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    ImGui::Dummy(ImVec2(preview.width * scale, preview.height * scale));
    draw->PushClipRect(origin, ImVec2(origin.x + preview.width * scale, origin.y + preview.height * scale), true);
    draw->AddRectFilled(origin, ImVec2(origin.x + preview.width * scale,
                                      origin.y + preview.height * scale), IM_COL32(48, 48, 48, 255));
    for (int y = 0; y < preview.height; y += sample)
        for (int x = 0; x < preview.width; x += sample)
            draw->AddRectFilled(ImVec2(origin.x + x * scale, origin.y + y * scale),
                                ImVec2(origin.x + std::min(x + sample, preview.width) * scale,
                                       origin.y + std::min(y + sample, preview.height) * scale),
                                preview.pixels[size_t(y) * preview.width + x]);
    draw->PopClipRect();
}

// Generated IDs have their own namespace. They are deliberately not passed to the disc-map
// teleport function, which would resolve 0 to the original Village Ruins instead.
static int active_generated_id=-1;
static std::string generated_portal_message;
static const char *portal_message(){return generated_portal_message.c_str();}
void map_generator_section(bool background=false) {
    struct GeneratedMap {
        int id;
        int seed;
        int source_map;
        int wall_height;
        int corridor_height;
        FloorZoneOptions zone_options;
        int floor_texture_index, wall_texture_index;
        int ceiling_enabled, ceiling_texture_index;
        GeneratedWallTrimmings trimmings;
        int trimming_texture_index[4];
        int texture_primary[13];
        PortSurfaceNoise surface_noise;
        int texture_set_b[13];
        bool environment_loaded;
        int spawn_x, spawn_y,exit_x,exit_y;
        bool random_portals;
        FloorPlanOptions generation_options;
        FloorSmoothingOptions generation_smoothing;
        GeneratedWallTrimmings generation_trimmings;
        PortSurfaceNoise generation_noise;
        int styles[2],starts[2],ranges[2];
        PortNpcChance npc_chances[5];float npc_y_adjust[5];
        PortLynnTerms npc_terms[5];std::vector<PortItemWeight> npc_gifts[5];
        FloorPlan plan;
        std::vector<uint8_t> cuts;
        std::vector<uint8_t> zones;
        PortGeneratedEnvironment environment;
        PortAtmosphereOverride atmosphere;
        int enemy_radius, enemy_min, enemy_max, prize_item;
        std::vector<PortEnemyWeight> chamber_enemies, corridor_enemies;
        std::vector<PortEnemyPlacement> enemy_placements;
        PortItemSpawnOptions item_options{};
        std::vector<PrefabSpawnChoice> prefabs;
        DoorPlacementOptions doors;
        int story_selection,story_vial_minimum;float story_y_adjust;
        bool story_provide_stool;float story_stool_y_adjust;
        std::shared_ptr<PortLynnTrade> story_npc;
        int npc_slots[4]={-1,-1,-1,-1};
        std::shared_ptr<PortLynnTrade> npc_trades[4];
        int exp_multiplier, max_mp_multiplier, durability_multiplier, durability_reduction_multiplier, destructible_equipment;
        int durability_decay_step;bool abrasive_wear,adjusted_wear_thresholds;
        int recovery_step, ancient_water, ancient_base_hp, ancient_base_mp;
        int ancient_bonus_hp, ancient_bonus_mp, prevent_regen;
        int reduced_weapon_thresholds, reduced_magic_thresholds;
        int earth_stone_repair_mode;
        std::vector<PortItemWeight> rare_items,chamber_items,corridor_items;
        std::vector<PortItemPlacement> item_placements;
        std::vector<ImVec2> prefab_positions;
        std::vector<std::array<ImVec2,4>> spline_preview;std::vector<int> spline_preview_zones;
        std::vector<uint8_t> spawn_reservations;
    };
    static std::vector<GeneratedMap> maps;
    // Regenerating an ID can replace its menu entry while the previous map is still being played.
    static std::shared_ptr<PortLynnTrade> installed_npc_trades[4],installed_story_npc;
    static int story_selection=0,story_vial_minimum=2;
    static float story_y_adjust=0;
    static bool story_provide_stool=false;
    static float story_stool_y_adjust=0;
    static FloorPlanOptions options = floor_plan_village_ruins_options(123456);
    static int width_input = 40, height_input = 24;
    static int wall_height_input = 600, corridor_height_input = 400;
    static FloorZoneOptions zone_options = {2,8,64};
    static int enemy_radius=6, enemy_min=8, enemy_max=12, prize_item=114;
    static std::vector<PortEnemyWeight> chamber_enemies={{0,9},{85,1}};
    static std::vector<PortEnemyWeight> corridor_enemies={{11,9},{54,1}};
    static std::vector<PortItemWeight> rare_items={{151,5},{223,1},{251,1},{276,1},{301,1},{328,1}};
    static std::vector<PortItemWeight> chamber_items={{6,24},{7,4},{8,1}};
    static std::vector<PortItemWeight> corridor_items={{9,12},{10,4},{11,1}};
    static std::vector<PrefabSpawnChoice> prefab_spawns;
    static DoorPlacementOptions door_options;
    static PortNpcChance npc_chances[5]={{1,0.7071},{1,0.7071},{1,0.7071},{1,0.7071},{1,0.7071}};
    static float npc_y_adjust[5]={};
    static const int npc_characters[5]={104,113,109,128,136};
    static const char *npc_names[5]={"LynnGenne (104)","ChadBreshers (113)",
        "HarmurahForgefistFreed (109)","Paul Hutchinson (128)","KyleCampbell (136)"};
    static PortLynnTerms extra_terms[4]={
        []{auto t=port_generated_default_lynn_terms();t.trade_system=0;
           std::snprintf(t.lines[PORT_LYNN_OFFER],256,"Would you give me {offer} in exchange for {gift}?");return t;}(),
        []{auto t=port_generated_default_lynn_terms();t.trade_system=0;
           std::snprintf(t.lines[PORT_LYNN_OFFER],256,"Would you give me {offer} in exchange for {gift}?");return t;}(),
        []{auto t=port_generated_default_lynn_terms();t.trade_system=2;t.payment=18;
           std::snprintf(t.lines[PORT_LYNN_OFFER],256,"Would you give me {offer} in exchange for {gift}?");
           std::snprintf(t.lines[PORT_LYNN_EMPTY],256,"I have nothing to give.");return t;}(),
        []{auto t=port_generated_default_lynn_terms();t.trade_system=3;t.original_item=14;t.replacement_item=18;
           std::snprintf(t.lines[PORT_LYNN_OFFER],256,"Give me {offer} and I will convert all your {original} into {gift}.");
           std::snprintf(t.lines[PORT_LYNN_SUCCESS],256,"All your {original} have been refilled with {gift}.");
           std::snprintf(t.lines[PORT_LYNN_EMPTY],256,"You have no {original} for me to refill.");return t;}()
    };
    static std::vector<PortItemWeight> extra_gifts[4]={{{14,1}},{{34,1}},
        {{184,1},{185,1},{186,1},{187,1},{188,1},{189,1},{190,1},{191,1},{192,1},{193,1},{194,1}}};
    static PortLynnTerms lynn_terms=port_generated_default_lynn_terms();
    static std::vector<PortItemWeight> lynn_gifts={{71,1}};
    static double rare_probability=0.6457226925224604;
    static double chamber_probability=0.8033560132193135;
    static double corridor_probability=0.8488816908190903;
    static double rare_drop_probability=0.50;
    static bool exp_multiplier_enabled=false, max_mp_multiplier_enabled=false;
    static int exp_multiplier=2, max_mp_multiplier=5;
    static bool durability_multiplier_enabled=false, destructible_equipment_enabled=false;
    static int durability_multiplier=3;
    static bool durability_reduction_enabled=false;
    static int durability_reduction_multiplier=2;
    static bool durability_decay_enabled=false;
    static int durability_decay_step=4;
    static bool abrasive_wear_enabled=false;
    static bool adjusted_wear_thresholds_enabled=false;
    static bool reduced_weapon_thresholds=false,reduced_magic_thresholds=false;
    static bool earth_stone_repair_mode=false;
    static bool reduced_recovery_enabled=false,ancient_water_enabled=false,prevent_regen_enabled=false;
    static int recovery_step=4,ancient_base_hp=50,ancient_base_mp=30;
    static int ancient_bonus_hp=5,ancient_bonus_mp=3;
    static int generated_id = 0;
    static int selected_id = -1;
    static int source_map = 0;
    static bool ceiling_enabled = false;
    static GeneratedWallTrimmings trimmings = {0,{{0,128,0,0},{0,32,0,0},{0,16,0,0}},0,1,16,0,
        {{0,128,0,0},{0,32,0,0},{0,16,0,0}},0,0,0,4,0,4,16};
    static PortSurfaceNoise surface_noise = [] {
        PortSurfaceNoise result = {123456,4,0.5f,2.0f,{0,0,0,0,0,0},
                                              654321,4,0.5f,2.0f,{0,0,0,0,0,0},
                                              90123,4,0.5f,2.0f,24.0f,64.0f,
                                              {0,0,0,0,0,0},{0,0,0,0,0,0}};
        for (auto &set : result.baseline) for (int &value : set) value = 128;
        result.color_range = 32;
        result.ceiling_height[0]=result.ceiling_height[1]=200;
        for(int z=0;z<2;z++){result.spline_min_pull[z]=25;result.spline_max_pull[z]=50;result.spline_resolution[z]=1;}
        return result;
    }();
    static int texture_primary[13] = {0,10,0,10,10,10,10,0,10,0,10,10,10};
    static int texture_set_b[13] = {0,10,0,10,10,10,10,0,10,0,10,10,10};
    static FloorSmoothingOptions smoothing = {0,1,2,1};
    static int texture_source_cached = -1, texture_model_count = 0;
    static PortAtmosphereOverride atmosphere = [] {
        PortAtmosphereOverride value{};
        for (auto &light : value.light_rgb) for (float &channel : light) channel = 1.f;
        for (auto &fluid : value.fluid) {
            for (uint8_t &channel : fluid.rgb) channel = 128;
            fluid.alpha = 128;
        }
        value.draw_distance_cells = 16;
        value.fog_distance_cells = 16;
        return value;
    }();
    static int config_index = -1;
    static bool randomize_seed_on_generation = false;
    static bool randomize_configuration_on_generation = false;
    static std::string status;
    const auto bound = [](int value, int low, int high) { return std::max(low, std::min(value, high)); };

    static int wall_style[2]={0,0},cave_start[2]={60,60},cave_range[2]={60,60};
    static bool random_portals=false;
    bool generate_floor_plan=background,generated_for_transition=false;
    if(background){
        GeneratedMap *target=nullptr,*first=nullptr;
        for(auto &map:maps){
            if(!first||map.id<first->id)first=&map;
            if(map.id>active_generated_id&&(!target||map.id<target->id))target=&map;
        }
        if(!target)target=first;
        if(!target)return;
        auto &m=*target;generated_id=m.id;selected_id=m.id;
        options=m.generation_options;config_index=-1;width_input=options.width;height_input=options.height;
        smoothing=m.generation_smoothing;trimmings=m.generation_trimmings;surface_noise=m.generation_noise;
        story_selection=m.story_selection;story_vial_minimum=m.story_vial_minimum;story_y_adjust=m.story_y_adjust;
        story_provide_stool=m.story_provide_stool;story_stool_y_adjust=m.story_stool_y_adjust;
        random_portals=m.random_portals;source_map=m.source_map;wall_height_input=m.wall_height;
        corridor_height_input=m.corridor_height;zone_options=m.zone_options;ceiling_enabled=m.ceiling_enabled;
        atmosphere=m.atmosphere;enemy_radius=m.enemy_radius;enemy_min=m.enemy_min;enemy_max=m.enemy_max;prize_item=m.prize_item;
        chamber_enemies=m.chamber_enemies;corridor_enemies=m.corridor_enemies;
        rare_items=m.rare_items;chamber_items=m.chamber_items;corridor_items=m.corridor_items;prefab_spawns=m.prefabs;door_options=m.doors;
        rare_probability=m.item_options.rare_probability;chamber_probability=m.item_options.chamber_probability;
        corridor_probability=m.item_options.corridor_probability;rare_drop_probability=m.item_options.rare_drop_probability;
        for(int i=0;i<13;i++){texture_primary[i]=m.texture_primary[i];texture_set_b[i]=m.texture_set_b[i];}
        for(int i=0;i<2;i++){wall_style[i]=m.styles[i];cave_start[i]=m.starts[i];cave_range[i]=m.ranges[i];}
        for(int i=0;i<5;i++){
            npc_chances[i]=m.npc_chances[i];npc_y_adjust[i]=m.npc_y_adjust[i];
            if(i==0){lynn_terms=m.npc_terms[i];lynn_gifts=m.npc_gifts[i];}
            else{extra_terms[i-1]=m.npc_terms[i];extra_gifts[i-1]=m.npc_gifts[i];}
        }
        exp_multiplier_enabled=m.exp_multiplier>=0;exp_multiplier=m.exp_multiplier;
        max_mp_multiplier_enabled=m.max_mp_multiplier>0;max_mp_multiplier=m.max_mp_multiplier;
        durability_multiplier_enabled=m.durability_multiplier>=0;durability_multiplier=m.durability_multiplier;
        durability_reduction_enabled=m.durability_reduction_multiplier>0;durability_reduction_multiplier=m.durability_reduction_multiplier;
        durability_decay_enabled=m.durability_decay_step>=0;durability_decay_step=durability_decay_enabled?m.durability_decay_step:4;
        abrasive_wear_enabled=m.abrasive_wear;adjusted_wear_thresholds_enabled=m.adjusted_wear_thresholds;
        destructible_equipment_enabled=m.destructible_equipment;reduced_weapon_thresholds=m.reduced_weapon_thresholds;
        reduced_magic_thresholds=m.reduced_magic_thresholds;earth_stone_repair_mode=m.earth_stone_repair_mode;
        reduced_recovery_enabled=m.recovery_step>=0;recovery_step=m.recovery_step;ancient_water_enabled=m.ancient_water;
        ancient_base_hp=m.ancient_base_hp;ancient_base_mp=m.ancient_base_mp;
        ancient_bonus_hp=m.ancient_bonus_hp;ancient_bonus_mp=m.ancient_bonus_mp;prevent_regen_enabled=m.prevent_regen;
    }
    if(!background){
    if (!ImGui::CollapsingHeader("Map Generator"))
        return;
    if (config_index < 0) {
        for (size_t i = 0; i < floor_plan_configuration_count(); ++i)
            if (std::strcmp(floor_plan_configuration_name(i), options.configuration) == 0)
                config_index = static_cast<int>(i);
    }
    ImGui::TextWrapped("Generate a 2D floor plan. Each cell occupies 256 x 256 world units when built as a map.");
    ImGui::InputInt("Generated map ID", &generated_id);
    generated_id = bound(generated_id, 0, 65535);
    char source_label[96];
    std::snprintf(source_label, sizeof(source_label), "%03d %s", source_map, port_teleport_map_name(source_map));
    if (ImGui::BeginCombo("Disc environment source", source_label)) {
        for (int i = 0; i < port_teleport_map_count(); i++) {
            int map = port_teleport_map(i);
            std::snprintf(source_label, sizeof(source_label), "%03d %s", map, port_teleport_map_name(map));
            if (ImGui::Selectable(source_label, source_map == map)) source_map = map;
        }
        ImGui::EndCombo();
    }
    ImGui::InputInt("Draw distance (room cells)", &atmosphere.draw_distance_cells);
    atmosphere.draw_distance_cells = bound(atmosphere.draw_distance_cells, 1, 512);
    if (texture_source_cached != source_map) {
        if(texture_source_cached>=0)for(int i=0;i<13;i++){
            if(texture_primary[i]<65536)texture_primary[i]=((texture_source_cached+1)<<16)|texture_primary[i];
            if(texture_set_b[i]<65536)texture_set_b[i]=((texture_source_cached+1)<<16)|texture_set_b[i];
        }
        PortGeneratedEnvironment donor{};
        texture_model_count = port_generated_environment_read(source_map, &donor)
                            ? donor.header[0x2c] | (donor.header[0x2d] << 8) : 0;
        texture_source_cached = source_map;
    }
    ImGui::InputInt("Seed", &options.seed);
    options.seed = bound(options.seed, 1, 999999999);
    ImGui::InputInt("Width (room units)", &width_input, 4, 16);
    if (ImGui::IsItemDeactivatedAfterEdit()) width_input = floor_plan_normalize_dimension(width_input);
    ImGui::InputInt("Length (room units)", &height_input, 4, 16);
    if (ImGui::IsItemDeactivatedAfterEdit()) height_input = floor_plan_normalize_dimension(height_input);
    if (ImGui::TreeNode("Zoning Dimensions")) {
        ImGui::InputInt("Chamber Height (world units)", &wall_height_input, 128, 256);
        wall_height_input = bound(wall_height_input, 256, 8192);
        ImGui::InputInt("Corridor Height (world units)", &corridor_height_input, 128, 256);
        corridor_height_input = bound(corridor_height_input, 256, 8192);
        ImGui::InputInt("Corridor Point Threshold", &zone_options.point_threshold);
        zone_options.point_threshold = bound(zone_options.point_threshold, 1, 512);
        ImGui::InputInt("Corridor Zone Size Min", &zone_options.size_min);
        zone_options.size_min = bound(zone_options.size_min, 1, 512*512);
        ImGui::InputInt("Corridor Zone Size Max", &zone_options.size_max);
        zone_options.size_max = bound(zone_options.size_max, zone_options.size_min, 512*512);
        ImGui::TreePop();
    }
    if(ImGui::TreeNode("Ceiling Design")){
        ImGui::Checkbox("Complete Ceiling", &ceiling_enabled);
        for(int zone=0;zone<2;zone++){
            ImGui::PushID(zone);
            if(ImGui::TreeNode(zone==0?"Chamber Ceilings":"Corridor Ceilings")){
                ImGui::Combo("Ceiling Type",&surface_noise.ceiling_style[zone],"Standard\0Dome\0Cave\0");
                ImGui::InputInt("Ceiling Height (world units)",&surface_noise.ceiling_height[zone],64,256);
                surface_noise.ceiling_height[zone]=bound(surface_noise.ceiling_height[zone],0,8192);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }

    const auto cave_input=[&](int zone){
        if(ImGui::TreeNode("Cave Formation")){
            const char *depths[]={"10","20","30","40","50","60"};
            int start=cave_start[zone]/10-1,range=cave_range[zone]/10-1;
            if(ImGui::Combo("Cave Starting Depth",&start,depths,6))cave_start[zone]=(start+1)*10;
            if(ImGui::Combo("Depth Range",&range,depths,6))cave_range[zone]=(range+1)*10;
            bool spline=surface_noise.spline_enabled[zone]!=0;
            if(ImGui::Checkbox("Spline Cave Walls",&spline))surface_noise.spline_enabled[zone]=spline;
            if(spline){
                ImGui::SliderInt("Minimum Pull",&surface_noise.spline_min_pull[zone],0,100,"%d%%");
                ImGui::SliderInt("Maximum Pull",&surface_noise.spline_max_pull[zone],surface_noise.spline_min_pull[zone],100,"%d%%");
                surface_noise.spline_max_pull[zone]=std::max(surface_noise.spline_min_pull[zone],surface_noise.spline_max_pull[zone]);
                ImGui::SliderInt("Spline Resolution",&surface_noise.spline_resolution[zone],1,12);
            }
            ImGui::TreePop();
        }
    };
    if(ImGui::TreeNode("Wall Trimmings")){
        bool complex_collisions=trimmings.complex_collisions!=0;
        if(ImGui::Checkbox("Complex Trimming Collisions",&complex_collisions))
            trimmings.complex_collisions=complex_collisions;
        const auto trim_input = [&](const char *label, int zone, int kind) {
            ImGui::PushID(zone*3+kind);
            auto &part=zone==2?trimmings.corridor_trim[kind]:trimmings.trim[kind];
            int &mode=zone==2?trimmings.corridor_rail_mode:trimmings.rail_mode;
            const bool dado=zone==2?trimmings.corridor_trim[0].enabled:trimmings.trim[0].enabled;
            const bool cornice=zone==2?trimmings.corridor_trim[2].enabled:trimmings.trim[2].enabled;
            bool enabled=part.enabled!=0;
            if(ImGui::Checkbox(label,&enabled))part.enabled=enabled;
            if(part.enabled){
                ImGui::InputInt("Height (world units)",&part.height,4);
                part.height=bound(part.height,1,zone==2?corridor_height_input:wall_height_input);
                if(kind==1){
                    ImGui::Combo("Rail placement",&mode,"Center rail\0Dado Lip\0Cornice Lip\0");
                    if(mode==1&&!dado)ImGui::TextDisabled("Dado Lip requires Dado.");
                    if(mode==2&&!cornice)ImGui::TextDisabled("Cornice Lip requires Cornice.");
                    if(mode==0||(mode==1&&!dado)||(mode==2&&!cornice))
                        ImGui::InputInt("Vertical offset from center",&part.position,4);
                }
                ImGui::SliderInt("Depth (world units)",&part.depth,0,64,"%d",ImGuiSliderFlags_AlwaysClamp);
                part.depth=bound(part.depth/4*4,0,64);
            }
            ImGui::PopID();
        };
        if(ImGui::TreeNode("Chamber Walls")){
            ImGui::Combo("Wall Style",&wall_style[0],"Standard Walls\0Cave Walls\0");
            if(wall_style[0])cave_input(0);
            else{
                ImGui::SliderInt("Chamber Wall Depth (world units)",&trimmings.wall_depth,0,64);
                trimmings.wall_depth=trimmings.wall_depth/4*4;
        trim_input("Chamber Cornice",1,2);
        trim_input("Chamber Rail",1,1);
        trim_input("Chamber Dado",1,0);
            }
            ImGui::TreePop();
        }
        if(ImGui::TreeNode("Beam")){
        bool beam_enabled=trimmings.beam_enabled!=0;
        if(ImGui::Checkbox("Beam", &beam_enabled))trimmings.beam_enabled=beam_enabled;
        if(trimmings.beam_enabled){
            ImGui::TextDisabled("Beam width and depth follow the greater wall depth (%d).",
                                std::max({trimmings.wall_depth,trimmings.corridor_wall_depth,wall_style[0]?cave_start[0]+cave_range[0]:0,wall_style[1]?cave_start[1]+cave_range[1]:0}));
            if(trimmings.wall_depth==0&&trimmings.corridor_wall_depth==0)
                ImGui::TextDisabled("Increase a wall depth to give Beams, Sill, and Transom thickness.");
            bool low=trimmings.beam_to_low_ceiling!=0;
            if(ImGui::Checkbox("Vertical Beams stop at lower ceiling",&low))trimmings.beam_to_low_ceiling=low;
            bool sill=trimmings.sill_enabled!=0;
            if(ImGui::Checkbox("Sill",&sill))trimmings.sill_enabled=sill;
            if(sill){
                ImGui::SliderInt("Sill height (world units)",&trimmings.sill_height,0,64,"%d",ImGuiSliderFlags_AlwaysClamp);
                trimmings.sill_height=bound(trimmings.sill_height/4*4,0,64);
            }
            bool transom=trimmings.transom_enabled!=0;
            if(ImGui::Checkbox("Transom",&transom))trimmings.transom_enabled=transom;
            if(transom){
                ImGui::SliderInt("Transom height (world units)",&trimmings.transom_height,0,64,"%d",ImGuiSliderFlags_AlwaysClamp);
                trimmings.transom_height=bound(trimmings.transom_height/4*4,0,64);
            }
        }
        ImGui::TreePop();
        }
        if(ImGui::TreeNode("Corridor Walls")){
            ImGui::Combo("Wall Style",&wall_style[1],"Standard Walls\0Cave Walls\0");
            if(wall_style[1])cave_input(1);
            else{
        ImGui::SliderInt("Corridor Wall Depth (world units)",&trimmings.corridor_wall_depth,0,64,"%d",ImGuiSliderFlags_AlwaysClamp);
        trimmings.corridor_wall_depth=bound(trimmings.corridor_wall_depth/4*4,0,64);
        trim_input("Corridor Cornice",2,2);
        trim_input("Corridor Rail",2,1);
        trim_input("Corridor Dado",2,0);
            }
            ImGui::TreePop();
        }
        ImGui::TreePop();
    }
    const auto checkbox = [](const char *label, int &value) {
        bool checked = value != 0;
        if (ImGui::Checkbox(label, &checked)) value = checked;
    };
    if (ImGui::TreeNode("Procedural Configuration Data")) {
        static ImGuiTextFilter config_filter;
        if (ImGui::BeginCombo("Configuration", options.configuration)) {
            config_filter.Draw("Search configurations");
            ImGui::Separator();
            for (size_t i = 0; i < floor_plan_configuration_count(); ++i) {
                const char *name = floor_plan_configuration_name(i);
                if (!config_filter.PassFilter(name)) continue;
                if (ImGui::Selectable(name, config_index == static_cast<int>(i))) {
                    options.configuration = name;
                    config_index = static_cast<int>(i);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::RadioButton("150R foundation", &options.rule, 150);
        ImGui::SameLine();
        ImGui::RadioButton("90R foundation", &options.rule, 90);
        ImGui::SliderInt("Initial density", &options.density, 0, 100, "%d%%");
        checkbox("Mirror foundation horizontally", options.mirror);
        checkbox("Run Finisher", options.finisher);
        ImGui::Combo("Finisher configuration", &options.finisher_type, "Finisher\0Finisher2\0");
        checkbox("Run Aftermath", options.aftermath);
        checkbox("Terminus", options.terminus);
        ImGui::SliderInt("Enclose thickness", &options.enclosure, 1, 8);
        ImGui::InputInt("Flood regions below this area", &options.flood_below);
        options.flood_below = bound(options.flood_below, 0, 262144);
        checkbox("Connect remaining regions", options.connect);
        checkbox("Respect detected symmetries", options.respect_symmetry);
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("Diagonal Wall Smoothing")) {
        checkbox("Enable 45 degree wall smoothing", smoothing.enabled);
        ImGui::RadioButton("Convex first", &smoothing.convex_first, 1);
        ImGui::SameLine();
        ImGui::RadioButton("Concave first", &smoothing.convex_first, 0);
        ImGui::InputInt("Minimum convex diagonal run", &smoothing.convex_min);
        ImGui::InputInt("Minimum concave diagonal run", &smoothing.concave_min);
        smoothing.convex_min = bound(smoothing.convex_min, 1, 512);
        smoothing.concave_min = bound(smoothing.concave_min, 1, 512);
        ImGui::TextWrapped("Cuts remove half a wall cell along a 45 degree diagonal. Concave cuts require walls at both diagonally adjacent cells in the run. The original floor plan remains unchanged.");
        ImGui::TreePop();
    }

    if(ImGui::TreeNode("Enemy Spawn")){
        ImGui::InputInt("Entrance exclusion (room cells)",&enemy_radius);
        enemy_radius=bound(enemy_radius,0,512);
        ImGui::InputInt("Total Enemy Spawn Count Min",&enemy_min);
        enemy_min=bound(enemy_min,0,128);
        ImGui::InputInt("Total Enemy Spawn Count Max",&enemy_max);
        enemy_max=bound(enemy_max,enemy_min,128);
        const auto edit_enemy_list=[](const char *label,std::vector<PortEnemyWeight> &list){
            static char filter[96]={};
            if(!ImGui::TreeNode(label))return;
            for(size_t i=0;i<list.size();){
                ImGui::PushID(static_cast<int>(i));
                ImGui::SetNextItemWidth(230);
                int selected=std::clamp(list[i].character_id,0,PORT_CHARACTER_COUNT-1);
                const char *selected_name=port_character_name(selected);
                char preview[128];
                std::snprintf(preview,sizeof(preview),"%03d: %s",selected,
                              selected_name?selected_name:"Unknown");
                if(ImGui::BeginCombo("Character ID",preview)){
                    if(ImGui::IsWindowAppearing())filter[0]=0;
                    ImGui::InputTextWithHint("##enemy_character_search","Search ID or name",filter,sizeof(filter));
                    for(int id=0;id<PORT_CHARACTER_COUNT;id++){
                        const char *name=port_character_name(id);
                        char option[128];
                        std::snprintf(option,sizeof(option),"%03d: %s",id,name?name:"Unknown");
                        if(!contains_text_ignore_case(option,filter))continue;
                        if(ImGui::Selectable(option,id==selected))list[i].character_id=id;
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();ImGui::SetNextItemWidth(90);
                ImGui::InputInt("Weight",&list[i].weight);
                list[i].weight=std::clamp(list[i].weight,0,100000);
                bool cannot_drop=list[i].cannot_drop_items!=0;
                if(ImGui::Checkbox("Cannot Drop Items",&cannot_drop))list[i].cannot_drop_items=cannot_drop;
                ImGui::InputFloat("Y-axis adjuster",&list[i].y_adjust,1.0f,16.0f,"%.1f");
                if(!std::isfinite(list[i].y_adjust))list[i].y_adjust=0;
                if(ImGui::IsItemHovered())ImGui::SetTooltip("World units added to spawn Y. Positive lowers toward the ground; negative raises.");
                bool remove=ImGui::Button("Remove");
                ImGui::PopID();
                if(remove)list.erase(list.begin()+i);else ++i;
            }
            if(ImGui::Button("Add Character"))list.push_back({0,1});
            ImGui::TreePop();
        };
        edit_enemy_list("Chamber spawns",chamber_enemies);
        edit_enemy_list("Corridor spawns",corridor_enemies);
        ImGui::TreePop();
    }
    static char item_filter[96]={};
    const auto item_select=[&](const char *label,int &id){
        char preview[160];
        std::snprintf(preview,sizeof(preview),"%03d: %s",id,item_catalog_name(id));
        if(ImGui::BeginCombo(label,preview)){
            if(ImGui::IsWindowAppearing())item_filter[0]=0;
            ImGui::InputTextWithHint("##item_search","Search ID or name",item_filter,sizeof(item_filter));
            for(int candidate=0;candidate<380;candidate++){
                char option[160];
                std::snprintf(option,sizeof(option),"%03d: %s",candidate,item_catalog_name(candidate));
                if(contains_text_ignore_case(option,item_filter)&&ImGui::Selectable(option,id==candidate))id=candidate;
            }
            ImGui::EndCombo();
        }
    };
    const auto item_pool=[&](const char *label,std::vector<PortItemWeight> &pool){
        if(!ImGui::TreeNode(label))return;
        for(size_t i=0;i<pool.size();){
            ImGui::PushID((int)i);
            ImGui::SetNextItemWidth(230);item_select("Item ID",pool[i].item_id);
            ImGui::SameLine();ImGui::SetNextItemWidth(90);
            ImGui::InputInt("Weight",&pool[i].weight);
            pool[i].weight=bound(pool[i].weight,0,100000);
            ImGui::SameLine();bool remove=ImGui::Button("Remove");
            ImGui::PopID();
            if(remove)pool.erase(pool.begin()+i);else i++;
        }
        if(ImGui::Button("Add Item"))pool.push_back({6,1});
        ImGui::TreePop();
    };
    if(ImGui::TreeNode("Item Spawn")){
        if(ImGui::TreeNode("Prize Item")){
            item_select("Prize Item Drop",prize_item);
            ImGui::TextDisabled("One enemy carries this item when enemies are present.");
            ImGui::TreePop();
        }
        if(ImGui::TreeNode("Rare Items")){
            ImGui::InputDouble("Rare Item Base Probability",&rare_probability,0,0,"%.16f");
            ImGui::InputDouble("Rare Item Drop Mode Probability",&rare_drop_probability,0,0,"%.16f");
            rare_probability=std::clamp(rare_probability,0.0,1.0);
            rare_drop_probability=std::clamp(rare_drop_probability,0.0,1.0);
            item_pool("Rare Item Pool",rare_items);ImGui::TreePop();
        }
        if(ImGui::TreeNode("Chamber Items")){
            ImGui::InputDouble("Chamber Item Base Probability",&chamber_probability,0,0,"%.16f");
            chamber_probability=std::clamp(chamber_probability,0.0,1.0);
            item_pool("Chamber Item Pool",chamber_items);ImGui::TreePop();
        }
        if(ImGui::TreeNode("Corridor Items")){
            ImGui::InputDouble("Corridor Item Base Probability",&corridor_probability,0,0,"%.16f");
            corridor_probability=std::clamp(corridor_probability,0.0,1.0);
            item_pool("Corridor Item Pool",corridor_items);ImGui::TreePop();
        }
        ImGui::TreePop();
    }
    scan_prefab_catalogue();
    if(ImGui::TreeNode("Prefab Spawn")){
        if(ImGui::TreeNode("Door Placement")){
            ImGui::Checkbox("Place Doors",&door_options.enabled);
            ImGui::InputInt("Small Door maximum width (room units)",&door_options.small_max_width);
            door_options.small_max_width=bound(door_options.small_max_width,1,512);
            const auto select_door=[&](const char *label,DoorPrefabChoice &choice){
                auto found=std::find_if(prefab_catalogue.begin(),prefab_catalogue.end(),[&](const PrefabCatalogueEntry &e){
                    return choice.map>=0?e.map==choice.map&&e.index==choice.index:e.info.main_index==choice.object_id;
                });
                char fallback[64];std::snprintf(fallback,sizeof(fallback),"Door %03d (default)",choice.object_id);
                ImGui::PushID(label);
                if(ImGui::BeginCombo(label,found==prefab_catalogue.end()?fallback:found->label.c_str())){
                    static char filter[128]={};if(ImGui::IsWindowAppearing())filter[0]=0;
                    ImGui::InputTextWithHint("##search","Search door, ID or map",filter,sizeof(filter));
                    for(const auto &e:prefab_catalogue)if((e.info.kind==1||e.info.kind==2||e.info.kind==6||e.info.kind==17)&&contains_text_ignore_case(e.label.c_str(),filter))
                        if(ImGui::Selectable(e.label.c_str(),found!=prefab_catalogue.end()&&found->map==e.map&&found->index==e.index)){
                            choice.map=e.map;choice.index=e.index;choice.object_id=e.info.main_index;
                        }
                    ImGui::EndCombo();
                }
                ImGui::PopID();
            };
            select_door("Big Door",door_options.big);select_door("Small Door",door_options.small);
            ImGui::TreePop();
        }

        ImGui::TextWrapped("Prefabs keep their native object behavior. Source-map event scripts are removed.");
        for(size_t i=0;i<prefab_spawns.size();){
            auto &choice=prefab_spawns[i];ImGui::PushID(int(i));
            auto found=std::find_if(prefab_catalogue.begin(),prefab_catalogue.end(),
                [&](const PrefabCatalogueEntry &e){return e.map==choice.map&&e.index==choice.index;});
            if(ImGui::BeginCombo("Prefab Catalogue",found==prefab_catalogue.end()?"Choose prefab":found->label.c_str())){
                static char filter[128]={};
                if(ImGui::IsWindowAppearing())filter[0]=0;
                ImGui::InputTextWithHint("##search","Search object, ID or map",filter,sizeof(filter));
                for(const auto &entry:prefab_catalogue){
                    if(!contains_text_ignore_case(entry.label.c_str(),filter))continue;
                    if(ImGui::Selectable(entry.label.c_str(),entry.map==choice.map&&entry.index==choice.index)){
                        choice.map=entry.map;choice.index=entry.index;
                    }
                    if(ImGui::IsItemHovered()){
                        ImGui::BeginTooltip();
                        ImGui::Text("Object %d, kind %u, %d textures",entry.info.main_index,entry.info.kind,entry.info.texture_count);
                        static int shown_map=-1,shown_index=-1;
                        static ViewedMapTexture preview;static std::string error;
                        if(shown_map!=entry.map||shown_index!=entry.index){
                            shown_map=entry.map;shown_index=entry.index;
                            preview={};ViewedObjectInfo info{};error.clear();
                            load_map_texture_preview(entry.map,entry.index,true,0,preview,info,error);
                        }
                        if(!preview.pixels.empty()){
                            float scale=160.0f/std::max(preview.width,preview.height);
                            ImVec2 origin=ImGui::GetCursorScreenPos();
                            ImGui::Dummy(ImVec2(preview.width*scale,preview.height*scale));
                            int step=std::max(1,std::max(preview.width,preview.height)/80);
                            auto *draw=ImGui::GetWindowDrawList();
                            for(int y=0;y<preview.height;y+=step)for(int x=0;x<preview.width;x+=step)
                                draw->AddRectFilled(ImVec2(origin.x+x*scale,origin.y+y*scale),
                                    ImVec2(origin.x+std::min(x+step,preview.width)*scale,
                                           origin.y+std::min(y+step,preview.height)*scale),
                                    preview.pixels[size_t(y)*preview.width+x]);
                        }else ImGui::TextWrapped("%s",error.c_str());
                        ImGui::EndTooltip();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::InputInt("Quantity",&choice.count);choice.count=bound(choice.count,0,64);
            int zone=choice.zone-1;
            if(ImGui::Combo("Spawn Zone",&zone,"Chamber\0Corridor\0"))choice.zone=zone+1;
            bool remove=ImGui::Button("Remove Prefab");ImGui::Separator();ImGui::PopID();
            if(remove)prefab_spawns.erase(prefab_spawns.begin()+i);else i++;
        }
        if(ImGui::Button("Add Prefab"))prefab_spawns.push_back({});
        ImGui::TextDisabled("%zu catalogue entries loaded",prefab_catalogue.size());
        ImGui::TreePop();
    }
    if(ImGui::TreeNode("NPC Spawn")){
        if(ImGui::TreeNode("Trader NPCs")){
        ImGui::TextWrapped("4 slots. NPCs are selected by weight without repeats, then roll their own appearance chance. A failed roll leaves the slot empty.");
        auto npc_editor=[&](int npc,PortLynnTerms &terms,std::vector<PortItemWeight> &gifts){
            const char *name=npc_names[npc];
            ImGui::PushID(name);
            ImGui::TextUnformatted(name);
            ImGui::InputInt("Slot selection weight",&npc_chances[npc].weight);
            npc_chances[npc].weight=std::clamp(npc_chances[npc].weight,0,100000);
            double percent=npc_chances[npc].appearance*100.0;
            if(ImGui::InputDouble("Appearance chance (%)",&percent,0.01,1.0,"%.2f"))
                npc_chances[npc].appearance=std::isfinite(percent)?std::clamp(percent,0.0,100.0)/100.0:0.0;
            ImGui::InputFloat("Y-axis adjuster",&npc_y_adjust[npc],1.0f,16.0f,"%.1f");
            if(!std::isfinite(npc_y_adjust[npc]))npc_y_adjust[npc]=0;
            if(ImGui::IsItemHovered())ImGui::SetTooltip("World units added to spawn Y. Positive lowers toward the ground; negative raises.");
            item_select("Offer Item",terms.payment);
            ImGui::Combo("Trade System Selector",&terms.trade_system,
                "Standard Trade System\0Magic Crystals Trade System\0Special Equipment Trade System\0Vial Refill System\0");
            if(terms.trade_system==3){
                item_select("Original Item",terms.original_item);
                item_select("Replacement Item",terms.replacement_item);
            }else if(terms.trade_system!=1){
                item_pool("Give Item Pool",gifts);
                if(terms.trade_system==2)ImGui::TextWrapped("Owned equipment has weight 0. If no eligible rewards remain, the empty pool dialogue is used.");
            }else if(ImGui::TreeNode("Give Item Pool")){
                ImGui::TextWrapped("Element weights follow 81, 27, 9, 3, 1, 0 as crystals held and spells learned accumulate.");
                for(int id=70;id<=76;id++)
                    ImGui::Text("%03d %s    Starting weight %d",id,item_catalog_name(id),id==70?0:81);
                ImGui::TextWrapped("Magic Crystal gains weight 1 when every elemental weight reaches 0.");
                ImGui::TreePop();
            }
            if(ImGui::TreeNode("Dialogue")){
                ImGui::TextWrapped("{offer} inserts the requested item. {gift} inserts the reward or replacement. {original} inserts the refill original item.");
                static const char *labels[]={"Offer","Successful trade","Already traded","Empty pool",
                                             "Inventory full","Trade confirmation hint"};
                for(int i=0;i<PORT_LYNN_LINE_COUNT;i++)
                    ImGui::InputTextMultiline(labels[i],terms.lines[i],sizeof(terms.lines[i]),
                                              ImVec2(0,ImGui::GetTextLineHeight()*3));
                ImGui::TreePop();
            }
            ImGui::Separator();ImGui::PopID();
        };
        npc_editor(0,lynn_terms,lynn_gifts);
        for(int npc=1;npc<5;npc++)npc_editor(npc,extra_terms[npc-1],extra_gifts[npc-1]);
        ImGui::TreePop();
        }
        if(ImGui::TreeNode("Story NPCs")){
            ImGui::Combo("Story NPC",&story_selection,"None\0CecileYeala (108)\0");
            if(story_selection==1){
                ImGui::SliderInt("Minimum Total Vials",&story_vial_minimum,0,10);
                story_vial_minimum=std::clamp(story_vial_minimum,0,10);
                ImGui::InputFloat("Y-axis adjuster",&story_y_adjust,1.0f,16.0f,"%.1f");
                if(!std::isfinite(story_y_adjust))story_y_adjust=0;
                ImGui::Checkbox("Provide Stool",&story_provide_stool);
                if(story_provide_stool){
                    ImGui::InputFloat("Stool Y-axis adjuster",&story_stool_y_adjust,1.0f,16.0f,"%.1f");
                    if(!std::isfinite(story_stool_y_adjust))story_stool_y_adjust=0;
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("Offset from floor Y. Positive lowers the stool; negative raises it.");
                }
            }
            ImGui::TreePop();
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Special Modifiers")) {
        ImGui::Checkbox("Exp Multiplier", &exp_multiplier_enabled);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputInt("##Exp Multiplier Value", &exp_multiplier);
        exp_multiplier=std::clamp(exp_multiplier,0,10);
        ImGui::Checkbox("Max MP Multiplier", &max_mp_multiplier_enabled);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputInt("##Max MP Multiplier Value", &max_mp_multiplier);
        max_mp_multiplier=std::clamp(max_mp_multiplier,1,10);
        ImGui::Checkbox("Durability Damage Multiplier", &durability_multiplier_enabled);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputInt("##Durability Damage Multiplier Value", &durability_multiplier);
        durability_multiplier=std::clamp(durability_multiplier,0,10);
        ImGui::Checkbox("Durability Reduction Multiplier", &durability_reduction_enabled);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90);
        ImGui::InputInt("##Durability Reduction Multiplier Value", &durability_reduction_multiplier);
        durability_reduction_multiplier=std::clamp(durability_reduction_multiplier,1,10);
        ImGui::Checkbox("Durability Status Decay Magnitude", &durability_decay_enabled);
        ImGui::SameLine();ImGui::SetNextItemWidth(160);
        ImGui::SliderInt("##Durability Status Decay Magnitude",&durability_decay_step,0,20,"");
        ImGui::SameLine();ImGui::Text("%.2f",durability_decay_step*0.05f);
        ImGui::Checkbox("Abrasive Wear",&abrasive_wear_enabled);
        ImGui::Checkbox("Adjusted Wear Thresholds",&adjusted_wear_thresholds_enabled);
        ImGui::Checkbox("Destructible Equipment", &destructible_equipment_enabled);
        ImGui::Checkbox("Reduced Weapon Level Thresholds", &reduced_weapon_thresholds);
        ImGui::Checkbox("Reduced Magic Level Thresholds", &reduced_magic_thresholds);
        ImGui::Checkbox("Earth Stone Repair Mode", &earth_stone_repair_mode);
        ImGui::Checkbox("Reduced Recovery", &reduced_recovery_enabled);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        ImGui::SliderInt("##Reduced Recovery Value", &recovery_step, 0, 20);
        ImGui::SameLine();ImGui::Text("%.2fx", recovery_step*0.05f);
        ImGui::Checkbox("Ancient Water Mode", &ancient_water_enabled);
        ImGui::InputInt("Ancient Water Base HP Recovery", &ancient_base_hp);
        ImGui::InputInt("Ancient Water Base MP Recovery", &ancient_base_mp);
        ImGui::InputInt("Ancient Water Bonus HP Recovery", &ancient_bonus_hp);
        ImGui::InputInt("Ancient Bonus MP Recovery", &ancient_bonus_mp);
        ancient_base_hp=std::clamp(ancient_base_hp,0,999);
        ancient_base_mp=std::clamp(ancient_base_mp,0,999);
        ancient_bonus_hp=std::clamp(ancient_bonus_hp,0,10);
        ancient_bonus_mp=std::clamp(ancient_bonus_mp,0,10);
        ImGui::Checkbox("Prevent Recovery Over Time", &prevent_regen_enabled);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Texture Selection")) {
        ImGui::TextWrapped("Primary textures supply the base. Blend textures overlay them where Surface Noise is enabled. Indices use the first textured block of the donor model.");
        const char *texture_names[13] = {"Chamber Floor","Chamber Wall","Chamber Ceiling",
            "Chamber Cornice","Chamber Rail","Chamber Dado","Beam",
            "Corridor Floor","Corridor Wall","Corridor Ceiling",
            "Corridor Cornice","Corridor Rail","Corridor Dado"};
        if (ImGui::TreeNode("Texture Primary Catalogue")) {
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i);
                catalogue_texture_select(texture_names[i],source_map,texture_model_count,texture_primary[i]);

                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Texture Primary Vertex Color")) {
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i);
                ImGui::InputInt((std::string(texture_names[i]) + " Vertex Color Primary").c_str(), &surface_noise.baseline[0][i]);
                surface_noise.baseline[0][i] = bound(surface_noise.baseline[0][i], 0, 255);
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Texture Blend Catalogue")) {
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i);
                catalogue_texture_select(texture_names[i],source_map,texture_model_count,texture_set_b[i]);

                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Texture Blend Vertex Color")) {
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i);
                ImGui::InputInt((std::string(texture_names[i]) + " Vertex Color Blend").c_str(), &surface_noise.baseline[1][i]);
                surface_noise.baseline[1][i] = bound(surface_noise.baseline[1][i], 0, 255);
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (texture_model_count)
            ImGui::TextDisabled("Donor record model indices: 0 to %d. Some models have no usable texture block.", texture_model_count - 1);
        else
            ImGui::TextDisabled("Donor record models are unavailable.");
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("Surface Noise")) {
        const char *names[13] = {"Chamber Floor","Chamber Wall","Chamber Ceiling",
            "Chamber Cornice","Chamber Rail","Chamber Dado","Beam",
            "Corridor Floor","Corridor Wall","Corridor Ceiling",
            "Corridor Cornice","Corridor Rail","Corridor Dado"};
        checkbox("Use 256-unit draw tiles", surface_noise.draw_tile_256);
        ImGui::TextDisabled("Reduces draw data for blending and distortion; effects sample fewer vertices.");
        if (ImGui::TreeNode("Vertex Coloring")) {
            ImGui::InputInt("Seed##color", &surface_noise.seed);
            ImGui::SliderFloat("Persistence##color", &surface_noise.persistence, 0.0f, 1.0f);
            ImGui::SliderFloat("Lacunarity##color", &surface_noise.lacunarity, 1.0f, 4.0f);
            ImGui::SliderInt("Octaves##color", &surface_noise.octaves, 1, 8);
            ImGui::SliderInt("Color range", &surface_noise.color_range, 0, 255);
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i);checkbox(names[i], surface_noise.enabled[i]);ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Texture Blending")) {
            ImGui::InputInt("Seed##blend", &surface_noise.blend_seed);
            ImGui::SliderFloat("Persistence##blend", &surface_noise.blend_persistence, 0.0f, 1.0f);
            ImGui::SliderFloat("Lacunarity##blend", &surface_noise.blend_lacunarity, 1.0f, 4.0f);
            ImGui::SliderInt("Octaves##blend", &surface_noise.blend_octaves, 1, 8);
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i+6);checkbox(names[i], surface_noise.blend_enabled[i]);ImGui::PopID();
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("UV Distortion and Blend Boundaries")) {
            ImGui::InputInt("Seed##warp", &surface_noise.warp_seed);
            ImGui::SliderFloat("Persistence##warp", &surface_noise.warp_persistence, 0.0f, 1.0f);
            ImGui::SliderFloat("Lacunarity##warp", &surface_noise.warp_lacunarity, 1.0f, 4.0f);
            ImGui::SliderInt("Octaves##warp", &surface_noise.warp_octaves, 1, 8);
            ImGui::SliderFloat("UV displacement (world units)", &surface_noise.uv_strength, 0.0f, 32.0f);
            ImGui::SliderFloat("Boundary displacement (world units)", &surface_noise.boundary_strength, 0.0f, 256.0f);
            ImGui::SeparatorText("Distort UVs");
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i+12);checkbox(names[i], surface_noise.uv_enabled[i]);ImGui::PopID();
            }
            ImGui::SeparatorText("Reshape Set B boundaries");
            for (int i = 0; i < 13; ++i) {
                ImGui::PushID(i+18);checkbox(names[i], surface_noise.boundary_enabled[i]);ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::TextWrapped("Vertex coloring shades Set A. Texture blending varies Set B opacity independently in world space.");
        ImGui::TreePop();
    }

    if (ImGui::TreeNode("Atmosphere Override")) {
        const auto color_bytes = [](const char *label, uint8_t rgb[3]) {
            float color[3] = {rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f};
            if (ImGui::ColorEdit3(label, color))
                for (int i = 0; i < 3; ++i) rgb[i] = static_cast<uint8_t>(color[i] * 255.f + 0.5f);
        };
        ImGui::TextDisabled("Each checked setting replaces the donor map's value when the map is built.");
        checkbox("Override lighting", atmosphere.lighting);
        if (atmosphere.lighting) {
            for (int i = 0; i < 4; ++i) {
                char label[48];
                std::snprintf(label, sizeof(label), i == 3 ? "Ambient light RGB" : "Directional light %d RGB", i + 1);
                ImGui::ColorEdit3(label, atmosphere.light_rgb[i]);
            }
        }
        checkbox("Override fog color", atmosphere.fog);
        if (atmosphere.fog) color_bytes("Fog RGB", atmosphere.fog_rgb);
        checkbox("Override fog distance", atmosphere.fog_distance);
        if (atmosphere.fog_distance) {
            ImGui::InputInt("Fog distance (room cells)", &atmosphere.fog_distance_cells);
            atmosphere.fog_distance_cells = bound(atmosphere.fog_distance_cells, 1, 512);
            ImGui::TextDisabled("16 retains the donor fog range; higher values move fog farther away.");
        }
        for (int i = 0; i < 2; ++i) {
            ImGui::PushID(i);
            ImGui::SeparatorText(i == 0 ? "Fluid 1" : "Fluid 2");
            checkbox("Override color", atmosphere.fluid[i].color);
            if (atmosphere.fluid[i].color) color_bytes("Fluid RGB", atmosphere.fluid[i].rgb);
            checkbox("Override alpha", atmosphere.fluid[i].alpha_enabled);
            if (atmosphere.fluid[i].alpha_enabled) {
                int alpha = atmosphere.fluid[i].alpha;
                if (ImGui::SliderInt("Alpha", &alpha, 0, 255))
                    atmosphere.fluid[i].alpha = static_cast<uint8_t>(alpha);
            }
            checkbox("Override motion", atmosphere.fluid[i].motion);
            if (atmosphere.fluid[i].motion) {
                ImGui::SliderInt("Speed X", &atmosphere.fluid[i].speed_x, -128, 127);
                ImGui::SliderInt("Speed Y", &atmosphere.fluid[i].speed_y, -128, 127);
            }
            ImGui::PopID();
        }
        ImGui::TextDisabled("Fluids 1 and 2 use the donor's first two distinct fluid targets, including their layers.");
        checkbox("Override music", atmosphere.music);
        if (atmosphere.music) {
            static const char *const music_names[] = {
                "City_Ruins", "City_Ruins1", "The_Shop", "The_Idol", "The_Mine",
                "Healing_Temple", "Miners_Cemetery", "Widda_Queens_Lair", "Kings_Throne",
                "Damp_Tomb", "Holy_Forest", "Cut_Song", "Earth_Folk1", "Earth_Folk2",
                "Passage_of_Light", "Central_Tower", "Mansion_of_Howling_Winds",
                "Cliffs_and_Caves", "Central_Tower0", "Old_Battlefield", "Final_Area", "Egg_Field"
            };
            atmosphere.music_id = bound(atmosphere.music_id, 0, 21);
            char music_label[96];
            std::snprintf(music_label, sizeof(music_label), "%02d: %s", atmosphere.music_id,
                          music_names[atmosphere.music_id]);
            if (ImGui::BeginCombo("Music", music_label)) {
                for (int i = 0; i < 22; ++i) {
                    std::snprintf(music_label, sizeof(music_label), "%02d: %s", i, music_names[i]);
                    if (ImGui::Selectable(music_label, atmosphere.music_id == i)) atmosphere.music_id = i;
                    if (atmosphere.music_id == i) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
        }
        ImGui::TreePop();
    }

    if(ImGui::TreeNode("Portals")){
        ImGui::Checkbox("Random Entrance and Exit positions",&random_portals);
        ImGui::TreePop();
    }
    generate_floor_plan = ImGui::Button("Generate floor plan");
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::Checkbox("Randomize seed on generation", &randomize_seed_on_generation);
    ImGui::Checkbox("Randomize configuration on generation", &randomize_configuration_on_generation);
    ImGui::EndGroup();
    } // configuration UI
    if (generate_floor_plan) {
        static std::mt19937 generator(std::random_device{}());
        if (background || randomize_seed_on_generation) {
            int next_seed = std::uniform_int_distribution<int>(1, 999999999)(generator);
            if (next_seed == options.seed) next_seed = next_seed == 999999999 ? 1 : next_seed + 1;
            options.seed = next_seed;
        }
        if (!background && randomize_configuration_on_generation && floor_plan_configuration_count()) {
            config_index = std::uniform_int_distribution<int>(
                0, static_cast<int>(floor_plan_configuration_count()) - 1)(generator);
            options.configuration = floor_plan_configuration_name(static_cast<size_t>(config_index));
        }
        uint8_t floor_texture_header[0x90], wall_texture_header[0x90];
        bool textures_valid=true;
        for(int i=0;i<13;i++){
            bool used=i<3||(i>=7&&i<10)||(i==6&&trimmings.beam_enabled)||
                (i>=3&&i<=5&&trimmings.trim[5-i].enabled)||
                (i>=10&&trimmings.corridor_trim[12-i].enabled);
            if(!used)continue;
            if((wall_style[0] && i>=3 && i<=5)||(wall_style[1] && i>=10))continue;
            textures_valid &=port_generated_model_donor_read(texture_primary[i]>=65536?(texture_primary[i]>>16)-1:source_map,
                texture_primary[i]&65535,texture_primary[i]&65535,
                floor_texture_header,wall_texture_header)!=0;
            if(surface_noise.blend_enabled[i])textures_valid &=port_generated_model_donor_read(texture_set_b[i]>=65536?(texture_set_b[i]>>16)-1:source_map,
                texture_set_b[i]&65535,texture_set_b[i]&65535,
                floor_texture_header,wall_texture_header)!=0;
        }
        if (!textures_valid) {
            status = "A selected floor, wall, ceiling, or trimming texture index has no usable donor model block.";
        } else {
        options.width = width_input = floor_plan_normalize_dimension(width_input);
        options.height = height_input = floor_plan_normalize_dimension(height_input);
        FloorPlan generated{};
        if (!floor_plan_generate(&options, &generated)) {
            status = "Could not generate this floor plan.";
        } else {
            std::vector<uint8_t> cuts((size_t)generated.width * generated.height);
            const bool smoothing_loaded = floor_smoothing_build(&generated, &smoothing, cuts.data()) != 0;
            std::vector<uint8_t> zones(cuts.size());
            const bool zones_loaded = smoothing_loaded &&
                floor_zones_build(&generated,cuts.data(),&zone_options,zones.data()) != 0;
            PortGeneratedEnvironment environment{};
            const bool environment_loaded = port_generated_environment_read(source_map, &environment) != 0;
            const auto eligible_entrance=[&](int i){
                return generated.cells[i]==1;
            };
            int floors = 0;
            for (int i = 0; i < generated.width * generated.height; ++i)
                floors += eligible_entrance(i);
            int entrance_index=0,exit_index=0;
            bool portals_loaded=port_generated_portals(&generated,cuts.data(),options.seed,random_portals,&entrance_index,&exit_index)!=0;
            std::vector<uint8_t> portal_reservations(cuts.size(),0);
            int story_cell=0;
            if(portals_loaded&&story_selection){
                portal_reservations[entrance_index]=portal_reservations[exit_index]=1;
                story_cell=port_generated_story_cell(&generated,cuts.data(),entrance_index,portal_reservations.data());
            }
            if (!floors || !zones_loaded || !portals_loaded || (story_selection&&!story_cell)) {
                floor_plan_free(&generated);
                status = story_selection&&!story_cell?"No safe wall position for the guaranteed Story NPC. Try another seed.":!floors ? "No suitable entrance floor cell for these spawns. Try another seed."
                                 : "Could not classify corridor zones.";
            } else {
                int index=entrance_index;
                GeneratedMap *entry = nullptr;
                for (auto &map : maps)
                    if (map.id == generated_id) { entry = &map; break; }
                if (!entry) {
                    maps.push_back(GeneratedMap{});
                    entry = &maps.back();
                } else {
                    floor_plan_free(&entry->plan);
                }
                entry->story_selection=story_selection;entry->story_vial_minimum=story_vial_minimum;entry->story_y_adjust=story_y_adjust;
                entry->story_provide_stool=story_provide_stool;entry->story_stool_y_adjust=story_stool_y_adjust;
                entry->item_options.story_cell=story_cell;entry->item_options.story_y_adjust=story_y_adjust;
                entry->story_npc.reset();
                if(story_selection){
                    auto terms=port_generated_default_lynn_terms();terms.trade_system=4;terms.payment=0;terms.story_vial_minimum=story_vial_minimum;
                    std::snprintf(terms.lines[PORT_LYNN_SUCCESS],256,"Take this {gift}. It should help you on your journey.");
                    std::snprintf(terms.lines[PORT_LYNN_EMPTY],256,"You already have enough vials. Travel safely.");
                    entry->story_npc=std::make_shared<PortLynnTrade>(PortLynnTrade{0,terms});
                }
                entry->doors=door_options;
                entry->generation_options=options;entry->generation_smoothing=smoothing;
                entry->generation_trimmings=trimmings;entry->generation_noise=surface_noise;entry->random_portals=random_portals;
                for(int i=0;i<2;i++){entry->styles[i]=wall_style[i];entry->starts[i]=cave_start[i];entry->ranges[i]=cave_range[i];}
                for(int i=0;i<5;i++){
                    entry->npc_chances[i]=npc_chances[i];entry->npc_y_adjust[i]=npc_y_adjust[i];
                    entry->npc_terms[i]=i==0?lynn_terms:extra_terms[i-1];entry->npc_gifts[i]=i==0?lynn_gifts:extra_gifts[i-1];
                }
                entry->exit_x=exit_index%generated.width;entry->exit_y=exit_index/generated.width;
                entry->id = generated_id;
                entry->seed = options.seed;
                entry->source_map = source_map;
                entry->wall_height = wall_height_input;
                entry->corridor_height = corridor_height_input;
                entry->zone_options = zone_options;
                entry->floor_texture_index = texture_primary[0];
                entry->wall_texture_index = texture_primary[1];
                entry->ceiling_enabled = ceiling_enabled;
                entry->ceiling_texture_index = texture_primary[2];
                entry->trimmings = trimmings;
                entry->surface_noise = surface_noise;
                entry->surface_noise.cave_zone_styles=1;
                entry->surface_noise.cave_start=wall_style[0]?cave_start[0]:0;
                entry->surface_noise.cave_range=cave_range[0];
                entry->surface_noise.corridor_cave_start=wall_style[1]?cave_start[1]:0;
                entry->surface_noise.corridor_cave_range=cave_range[1];
                entry->surface_noise.cave_seed=entry->seed;
                entry->surface_noise.cave_low_height=std::min(entry->wall_height,entry->corridor_height);
                entry->surface_noise.cave_high_height=std::max(entry->wall_height,entry->corridor_height);
                entry->surface_noise.cave_open_top=!ceiling_enabled;
                entry->trimmings.cave_beam_depth=0;
                for(int z=0;z<2;z++)if(wall_style[z]){
                    entry->trimmings.cave_beam_depth=std::max(entry->trimmings.cave_beam_depth,std::min(120,cave_start[z]+cave_range[z]));
                    if(z==0){entry->trimmings.wall_depth=0;for(auto &t:entry->trimmings.trim)t.enabled=0;}
                    else{entry->trimmings.corridor_wall_depth=0;for(auto &t:entry->trimmings.corridor_trim)t.enabled=0;}
                }
                for (int i = 0; i < 13; ++i) {
                    entry->texture_primary[i] = texture_primary[i]>=65536?texture_primary[i]:((source_map+1)<<16)|texture_primary[i];
                    entry->texture_set_b[i] = texture_set_b[i]>=65536?texture_set_b[i]:((source_map+1)<<16)|texture_set_b[i];
                }
                entry->trimming_texture_index[0]=texture_primary[5];
                entry->trimming_texture_index[1]=texture_primary[4];
                entry->trimming_texture_index[2]=texture_primary[3];
                entry->trimming_texture_index[3]=texture_primary[6];
                entry->environment_loaded = environment_loaded;
                entry->spawn_x = index % generated.width;
                entry->spawn_y = index / generated.width;
                entry->plan = generated;
                entry->cuts = std::move(cuts);
                entry->zones = std::move(zones);
                entry->spline_preview.clear();entry->spline_preview_zones.clear();
                if(entry->surface_noise.spline_enabled[0]||entry->surface_noise.spline_enabled[1]){
                    GeneratedGeometry outline{};WallSplineOptions options{};
                    for(int z=0;z<2;z++){
                        options.enabled[z]=entry->surface_noise.spline_enabled[z]&&entry->styles[z];
                        options.min_pull[z]=entry->surface_noise.spline_min_pull[z];options.max_pull[z]=entry->surface_noise.spline_max_pull[z];
                        options.resolution[z]=entry->surface_noise.spline_resolution[z];
                    }
                    options.seed=entry->seed;
                    if(generated_geometry_build_trimmings_zones(&entry->plan,entry->cuts.data(),entry->zones.data(),0,entry->wall_height,entry->corridor_height,entry->ceiling_enabled,&entry->trimmings,&outline)&&wall_spline_apply(&outline,&options))
                        for(size_t k=0;k<outline.count;k++)if(outline.surfaces[k].kind==GENERATED_FLOOR){
                            const auto &face=outline.surfaces[k];std::array<ImVec2,4> polygon;
                            for(int j=0;j<4;j++)polygon[j]=ImVec2(face.corners[j].x/256,face.corners[j].z/256);
                            entry->spline_preview.push_back(polygon);entry->spline_preview_zones.push_back(face.zone);
                        }
                    generated_geometry_free(&outline);
                }
                entry->environment = environment;
                entry->atmosphere = atmosphere;
                entry->enemy_radius=enemy_radius;entry->enemy_min=enemy_min;
                entry->enemy_max=enemy_max;entry->prize_item=prize_item;
                entry->chamber_enemies=chamber_enemies;
                entry->corridor_enemies=corridor_enemies;
                entry->rare_items=rare_items;entry->chamber_items=chamber_items;
                entry->corridor_items=corridor_items;
                entry->item_options.rare_probability=rare_probability;
                entry->item_options.chamber_probability=chamber_probability;
                entry->item_options.corridor_probability=corridor_probability;
                entry->item_options.rare_drop_probability=rare_drop_probability;
                entry->item_options.prize_item=prize_item;
                entry->item_options.seed=entry->seed;
                entry->prefabs=prefab_spawns;
                entry->exp_multiplier=exp_multiplier_enabled?exp_multiplier:-1;
                entry->max_mp_multiplier=max_mp_multiplier_enabled?max_mp_multiplier:0;
                entry->durability_multiplier=durability_multiplier_enabled?durability_multiplier:-1;
                entry->durability_reduction_multiplier=durability_reduction_enabled?durability_reduction_multiplier:0;
                entry->durability_decay_step=durability_decay_enabled?durability_decay_step:-1;
                entry->abrasive_wear=abrasive_wear_enabled;entry->adjusted_wear_thresholds=adjusted_wear_thresholds_enabled;
                entry->destructible_equipment=destructible_equipment_enabled;
                entry->reduced_weapon_thresholds=reduced_weapon_thresholds;
                entry->reduced_magic_thresholds=reduced_magic_thresholds;
                entry->earth_stone_repair_mode=earth_stone_repair_mode;
                entry->recovery_step=reduced_recovery_enabled?recovery_step:-1;
                entry->ancient_water=ancient_water_enabled;
                entry->ancient_base_hp=ancient_base_hp;entry->ancient_base_mp=ancient_base_mp;
                entry->ancient_bonus_hp=ancient_bonus_hp;entry->ancient_bonus_mp=ancient_bonus_mp;
                entry->prevent_regen=prevent_regen_enabled;
                PackedPrefabs preview_prefabs;std::string prefab_error;
                if(pack_prefabs(entry->plan,entry->zones,entry->spawn_y*entry->plan.width+entry->spawn_x,
                    entry->exit_y*entry->plan.width+entry->exit_x+1,entry->prefabs,{},{},entry->seed,preview_prefabs,prefab_error,{entry->item_options.story_cell},entry->story_provide_stool?entry->item_options.story_cell:0,entry->story_stool_y_adjust,entry->cuts.data(),&entry->doors,&entry->trimmings,entry->wall_height,entry->corridor_height)){
                    entry->prefab_positions=preview_prefabs.positions;
                    entry->spawn_reservations=preview_prefabs.reserved;
                }else{
                    entry->prefab_positions.clear();
                    entry->spawn_reservations.assign(entry->plan.width*entry->plan.height,0);
                }
                entry->spawn_reservations[entry->spawn_y*entry->plan.width+entry->spawn_x]=1;
                entry->spawn_reservations[entry->exit_y*entry->plan.width+entry->exit_x]=1;
                if(story_cell)entry->spawn_reservations[story_cell-1]=1;
                port_generated_npc_slots_count(npc_chances,5,entry->seed,1,entry->npc_slots);
                for(int slot=0;slot<4;slot++){
                    int npc=entry->npc_slots[slot];
                    int cell=npc>=0?port_generated_trader_cell_seeded(&entry->plan,entry->cuts.data(),
                        entry->spawn_y*entry->plan.width+entry->spawn_x,entry->spawn_reservations.data(),
                        (uint32_t)entry->seed^((uint32_t)(slot+1)*0x9e3779b9u)):0;
                    if(slot==0)entry->item_options.trader_cell=cell;
                    else entry->item_options.extra_trader_cells[slot-1]=cell;
                    entry->item_options.npc_characters[slot]=npc>=0?npc_characters[npc]:0;
                    entry->item_options.npc_y_adjust[slot]=npc>=0?npc_y_adjust[npc]:0;
                    entry->npc_trades[slot].reset();
                    if(cell){
                        entry->spawn_reservations[cell-1]=1;
                        const auto &terms=npc==0?lynn_terms:extra_terms[npc-1];
                        const auto &gifts=npc==0?lynn_gifts:extra_gifts[npc-1];
                        entry->npc_trades[slot]=std::make_shared<PortLynnTrade>(PortLynnTrade{0,terms});
                        port_generated_set_trade_pool(entry->npc_trades[slot].get(),gifts.data(),gifts.size());
                    }else entry->npc_slots[slot]=-1;
                }
                PortEnemySpawnOptions enemy_preview{};
                enemy_preview.chamber=entry->chamber_enemies.data();
                enemy_preview.chamber_count=entry->chamber_enemies.size();
                enemy_preview.corridor=entry->corridor_enemies.data();
                enemy_preview.corridor_count=entry->corridor_enemies.size();
                enemy_preview.entrance_radius=entry->enemy_radius;
                enemy_preview.count_min=entry->enemy_min;
                enemy_preview.count_max=entry->enemy_max;
                enemy_preview.prize_item=entry->prize_item;
                enemy_preview.seed=entry->seed;
                enemy_preview.reserved_cells=entry->spawn_reservations.data();
                enemy_preview.trader_cell=entry->item_options.trader_cell;
                PortEnemyPlacement preview_placements[128];
                int preview_count=port_generated_enemy_placements(&entry->plan,entry->zones.data(),
                    entry->spawn_x,entry->spawn_y,&enemy_preview,preview_placements,128);
                entry->enemy_placements.clear();
                if(preview_count>0)entry->enemy_placements.assign(preview_placements,preview_placements+preview_count);
                PortItemSpawnOptions preview_items=entry->item_options;
                preview_items.reserved_cells=entry->spawn_reservations.data();
                preview_items.rare=entry->rare_items.data();preview_items.rare_count=entry->rare_items.size();
                preview_items.chamber=entry->chamber_items.data();preview_items.chamber_count=entry->chamber_items.size();
                preview_items.corridor=entry->corridor_items.data();preview_items.corridor_count=entry->corridor_items.size();
                uint8_t quantities[380]={};
                if(port_inventory_ready())for(int id=0;id<380;id++){
                    int quantity=0;port_inventory_get_quantity(id,&quantity);
                    quantities[id]=(uint8_t)std::clamp(quantity,0,255);
                }
                preview_items.inventory_quantities=quantities;
                PortItemPlacement preview_item_placements[16];
                int preview_item_count=port_generated_item_placements(&entry->plan,entry->zones.data(),
                    entry->enemy_placements.data(),(int)entry->enemy_placements.size(),
                    &preview_items,preview_item_placements);
                entry->item_placements.clear();
                if(preview_item_count>0)entry->item_placements.assign(preview_item_placements,
                    preview_item_placements+preview_item_count);
                selected_id = entry->id;generated_for_transition=true;
                status = environment_loaded ? "Floor plan and disc fog/lighting loaded."
                                            : "Floor plan generated; disc fog/lighting unavailable.";
            }
        }
        }
    }
    if(background&&!generated_for_transition){generated_portal_message=status;toast_text=portal_message;toast_until=(Uint32)SDL_GetTicks()+6000;return;}
    if (!background&&!status.empty()) ImGui::TextUnformatted(status.c_str());

    GeneratedMap *selected = nullptr;
    if (!background&&ImGui::BeginCombo("Generated map set", selected_id < 0 ? "None" : std::to_string(selected_id).c_str())) {
        for (auto &map : maps) {
            char label[96];
            std::snprintf(label, sizeof(label), "%d: %dx%d, seed %d", map.id, map.plan.width, map.plan.height, map.seed);
            if (ImGui::Selectable(label, selected_id == map.id)) selected_id = map.id;
        }
        ImGui::EndCombo();
    }
    for (auto &map : maps) if (map.id == selected_id) { selected = &map; break; }
    if (selected) {
        const FloorPlan &p = selected->plan;
        if(!background){
        ImGui::Text("Entrance cell: %d, %d (X %d, Y -50, Z %d)", selected->spawn_x, selected->spawn_y,
                    selected->spawn_x * 256 + 128, selected->spawn_y * 256 + 128);
        ImGui::Text("Map area: %d x %d world units", p.width * 256, p.height * 256);
        ImGui::InputInt("Selected chamber wall height (world units)", &selected->wall_height, 128, 256);
        selected->wall_height = bound(selected->wall_height, 256, 8192);
        ImGui::InputInt("Selected corridor height (world units)", &selected->corridor_height, 128, 256);
        selected->corridor_height = bound(selected->corridor_height, 256, 8192);
        ImGui::Text("Texture indices: floor %d, wall %d", selected->floor_texture_index,
                    selected->wall_texture_index);
        ImGui::Text("Ceiling: %s, texture index %d, lower Y %.0f",
                    selected->ceiling_enabled ? "both zones" : "lower zone only",
                    selected->ceiling_texture_index,
                    GENERATED_FLOOR_Y - std::min(selected->wall_height,selected->corridor_height));
        if (selected->environment_loaded)
            ImGui::Text("Fog and lighting source: disc map %03d %s", selected->source_map,
                        port_teleport_map_name(selected->source_map));
        else
            ImGui::TextDisabled("Fog and lighting could not be read from disc map %03d.", selected->source_map);
        ImGui::Text("Floor Y %.0f; wall top Y %.0f (room height %.0f)", GENERATED_FLOOR_Y,
                    GENERATED_FLOOR_Y - selected->wall_height, static_cast<float>(selected->wall_height));
        const float step = std::min(14.0f, 1040.0f / std::max(p.width, p.height));
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const auto preview_y=[&](float y){return origin.y+(p.height-y)*step;};
        const ImU32 floor_colour = IM_COL32(255, 255, 255, 255);
        const ImU32 corridor_colour = IM_COL32(190, 190, 190, 255);
        const ImU32 wall_colour = IM_COL32(0, 0, 0, 255);
        ImDrawList *draw = ImGui::GetWindowDrawList();
        ImGui::Dummy(ImVec2(step * p.width, step * p.height));
        const int preview_stride = std::max(1, (std::max(p.width, p.height) + 127) / 128);
        for (int y = 0; y < p.height; y += preview_stride)
            for (int x = 0; x < p.width; x += preview_stride) {
                const ImVec2 a(origin.x + x * step, preview_y(float(std::min(y+preview_stride,p.height))));
                ImU32 colour = selected->zones[(size_t)y*p.width+x]==2?corridor_colour:
                               p.cells[y*p.width+x]?floor_colour:wall_colour;
                if (preview_stride > 1) {
                    int chamber_halves = 0, corridor_halves = 0, total_halves = 0;
                    for (int yy = y; yy < std::min(y + preview_stride, p.height); ++yy)
                        for (int xx = x; xx < std::min(x + preview_stride, p.width); ++xx) {
                            int i=yy*p.width+xx;
                            if(p.cells[i]){
                                if(selected->zones[i]==2)corridor_halves+=2;
                                else chamber_halves+=2;
                            }else if(selected->cuts[i]) chamber_halves++;
                            total_halves += 2;
                        }
                    const int r = 255*(chamber_halves+corridor_halves)/total_halves;
                    const int g = (255*chamber_halves+190*corridor_halves)/total_halves;
                    const int b = (255*chamber_halves+190*corridor_halves)/total_halves;
                    colour = IM_COL32(r, g, b, 255);
                }
                draw->AddRectFilled(a, ImVec2(a.x + std::min(preview_stride, p.width - x) * step,
                                              a.y + std::min(preview_stride, p.height - y) * step),
                                    colour);
            }
        if (preview_stride == 1) for (int y = 0; y < p.height; ++y)
            for (int x = 0; x < p.width; ++x) {
                int corner = selected->cuts[(size_t)y * p.width + x];
                if (!corner) continue;
                ImVec2 q[4] = {{origin.x+x*step,preview_y(float(y))},
                               {origin.x+(x+1)*step,preview_y(float(y))},
                               {origin.x+(x+1)*step,preview_y(float(y+1))},
                               {origin.x+x*step,preview_y(float(y+1))}};
                int a = corner == 1 ? 3 : corner - 2;
                int nx=x+((corner==2||corner==3)?1:-1);
                int ny=y+((corner==3||corner==4)?1:-1);
                bool corridor=(nx>=0&&nx<p.width&&selected->zones[(size_t)y*p.width+nx]==2)||
                              (ny>=0&&ny<p.height&&selected->zones[(size_t)ny*p.width+x]==2);
                draw->AddTriangleFilled(q[a], q[(a+1)%4], q[(a+2)%4],
                                        corridor?corridor_colour:floor_colour);
            }
        for(size_t i=0;i<selected->spline_preview.size();i++){
            const auto &polygon=selected->spline_preview[i];ImVec2 q[4];
            for(int k=0;k<4;k++)q[k]=ImVec2(origin.x+polygon[k].x*step,preview_y(polygon[k].y));
            ImU32 colour=selected->spline_preview_zones[i]==2?corridor_colour:floor_colour;
            draw->AddTriangleFilled(q[0],q[1],q[2],colour);draw->AddTriangleFilled(q[0],q[2],q[3],colour);
        }
        for(const auto &position:selected->prefab_positions)
            draw->AddCircleFilled(ImVec2(origin.x+position.x*step,preview_y(position.y)),
                                  std::max(2.0f,step*0.34f),IM_COL32(64,64,64,255));
        for(int cell:{selected->item_options.trader_cell,selected->item_options.extra_trader_cells[0],
                     selected->item_options.extra_trader_cells[1],selected->item_options.extra_trader_cells[2],selected->item_options.story_cell})
            if(cell)draw->AddCircleFilled(ImVec2(origin.x+((cell-1)%p.width+0.5f)*step,
                preview_y((cell-1)/p.width+0.5f)),std::max(2.0f,step*0.4f),IM_COL32(255,32,192,255));
        for(const auto &enemy:selected->enemy_placements)
            draw->AddCircleFilled(ImVec2(origin.x+(enemy.x+0.5f)*step,
                                         preview_y(enemy.y+0.5f)),
                                  std::max(2.0f,step*0.4f),IM_COL32(230,45,45,255));
        for(const auto &item:selected->item_placements){
            ImU32 shade=item.category==0?IM_COL32(255,255,0,255):
                         item.category==1?IM_COL32(255,215,0,255):IM_COL32(175,150,45,255);
            float radius=item.enemy_index>=0?std::max(1.3f,step*0.16f):
                         std::max(2.0f,step*0.34f);
            draw->AddCircleFilled(ImVec2(origin.x+(item.x+0.5f)*step,
                preview_y(item.y+0.5f)),radius,shade);
        }
        draw->AddCircleFilled(ImVec2(origin.x + (selected->spawn_x + 0.5f) * step,
                                     preview_y(selected->spawn_y+0.5f)),
                              std::max(2.0f, step * 0.4f), IM_COL32(30, 220, 65, 255));
        draw->AddCircle(ImVec2(origin.x+(selected->exit_x+0.5f)*step,preview_y(selected->exit_y+0.5f)),
                        std::max(3.0f,step*0.42f),IM_COL32(30,220,65,255),0,2.0f);
        if (preview_stride > 1) ImGui::TextDisabled("Preview sampled every %d cells; the generated grid retains every cell.", preview_stride);
        ImGui::BeginDisabled(!selected->environment_loaded || selected->source_map > 127 ||
                             port_quick_wanted() != PORT_QUICK_NONE);
        for(int slot=0;slot<4;slot++)
            ImGui::Text("NPC Slot %d: %s",slot+1,selected->npc_slots[slot]>=0?npc_names[selected->npc_slots[slot]]:"Empty");
        } // preview UI
        if (background || ImGui::Button("Teleport to generated map")) {
            uint8_t *image = nullptr;
            size_t bytes = 0;
            unsigned primary_models[13],blend_models[13];
            for(int i=0;i<13;i++){
                primary_models[i]=0;
                blend_models[i]=0;
            }
            PortEnemySpawnOptions enemy_options{};
            enemy_options.chamber=selected->chamber_enemies.data();
            enemy_options.chamber_count=selected->chamber_enemies.size();
            enemy_options.corridor=selected->corridor_enemies.data();
            enemy_options.corridor_count=selected->corridor_enemies.size();
            enemy_options.entrance_radius=selected->enemy_radius;
            enemy_options.count_min=selected->enemy_min;
            enemy_options.count_max=selected->enemy_max;
            enemy_options.prize_item=selected->prize_item;
            enemy_options.seed=selected->seed;
            enemy_options.trader_cell=selected->item_options.trader_cell;
            uint8_t quantities[380]={};
            if(port_inventory_ready())for(int id=0;id<380;id++){
                int quantity=0;port_inventory_get_quantity(id,&quantity);
                quantities[id]=(uint8_t)std::clamp(quantity,0,255);
            }
            PortItemSpawnOptions item_options=selected->item_options;
            item_options.rare=selected->rare_items.data();item_options.rare_count=selected->rare_items.size();
            item_options.chamber=selected->chamber_items.data();item_options.chamber_count=selected->chamber_items.size();
            item_options.corridor=selected->corridor_items.data();item_options.corridor_count=selected->corridor_items.size();
            item_options.inventory_quantities=quantities;
            PackedPrefabs prefabs;
            bool prefabs_ready=pack_prefabs(selected->plan,selected->zones,
                selected->spawn_y*selected->plan.width+selected->spawn_x,selected->exit_y*selected->plan.width+selected->exit_x+1,
                selected->prefabs,{},{},selected->seed,prefabs,status,{selected->item_options.story_cell},selected->story_provide_stool?selected->item_options.story_cell:0,selected->story_stool_y_adjust,selected->cuts.data(),&selected->doors,&selected->trimmings,selected->wall_height,selected->corridor_height);
            for(int cell:{selected->item_options.trader_cell,selected->item_options.extra_trader_cells[0],selected->item_options.extra_trader_cells[1],selected->item_options.extra_trader_cells[2],selected->item_options.story_cell})
                if(prefabs_ready && cell)prefabs.reserved[cell-1]=1;
            enemy_options.reserved_cells=prefabs.reserved.data();
            item_options.reserved_cells=prefabs.reserved.data();
            PackedCatalogueMaterials materials;
            if(!prefabs_ready || !pack_catalogue_materials(selected->source_map,selected->texture_primary,
                                         selected->texture_set_b,selected->surface_noise,materials,status)){
                if(!background)ImGui::TextWrapped("%s",status.c_str());
            }else{
            selected->prefab_positions=prefabs.positions;
            item_options.prefabs=&prefabs.image;
            item_options.material_primary=materials.primary;
            item_options.material_blend=materials.blend;
            item_options.material_packets=materials.packets.data();
            item_options.material_packet_bytes=materials.packets.size();
            if (!port_generated_map_image_build_items(&p, selected->cuts.data(), selected->zones.data(), selected->source_map,
                                                primary_models,blend_models,selected->ceiling_enabled,
                                                &selected->trimmings,
                                                &selected->surface_noise,
                                                selected->spawn_x, selected->spawn_y,
                                                static_cast<float>(selected->wall_height),
                                                static_cast<float>(selected->corridor_height), &selected->atmosphere,
                                                &enemy_options, &item_options, &image, &bytes)) {
                status = "Could not assemble a generated map from this donor. Try Village Ruins.";
            } else if (!port_generated_install_image(selected->source_map, image, bytes)) {
                free(image);
                status = "Generated map exceeds safe file or model work memory. Reduce dimensions, trimmings, or blending.";
            } else {
                PortLynnTrade *trades[4];
                for(int slot=0;slot<4;slot++){
                    installed_npc_trades[slot]=selected->npc_trades[slot];
                    trades[slot]=installed_npc_trades[slot].get();
                }
                port_generated_set_trade_slots(trades,selected->item_options.npc_characters,selected->seed);
                installed_story_npc=selected->story_npc;port_generated_set_story_npc(installed_story_npc.get());
                port_generated_set_modifiers(selected->exp_multiplier, selected->max_mp_multiplier);
                port_generated_set_durability_modifiers(selected->durability_multiplier, selected->destructible_equipment);
                port_generated_set_durability_reduction_multiplier(selected->durability_reduction_multiplier);
                port_generated_set_durability_decay_step(selected->durability_decay_step);
                port_generated_set_abrasive_wear(selected->abrasive_wear);
                port_generated_set_adjusted_wear_thresholds(selected->adjusted_wear_thresholds);
                port_generated_set_level_threshold_modifiers(selected->reduced_weapon_thresholds,
                    selected->reduced_magic_thresholds);
                port_generated_set_earth_stone_repair_mode(selected->earth_stone_repair_mode);
                port_generated_set_recovery_modifiers(selected->recovery_step,selected->ancient_water,
                    selected->ancient_base_hp,selected->ancient_base_mp,selected->ancient_bonus_hp,
                    selected->ancient_bonus_mp,selected->prevent_regen);
                active_generated_id=selected->id;port_generated_set_exit(selected->exit_x,selected->exit_y);
                const float spawn[3] = {(selected->spawn_x + 0.5f) * 256.0f,
                                        GENERATED_FLOOR_Y - 50.0f,
                                        (selected->spawn_y + 0.5f) * 256.0f};
                char label[32];
                std::snprintf(label, sizeof(label), "generated %d", selected->id);
                port_quick_request_teleport(selected->source_map, spawn, 0.0f, label, 0);
                status = "Generated map assembled; teleport requested.";
                if(prefabs.skipped)status += " "+std::to_string(prefabs.skipped)+
                    " prefab(s) skipped because their selected zone has no fitting unoccupied floor space.";
            }
        }
            }
        if(background){generated_portal_message=status;toast_text=portal_message;toast_until=(Uint32)SDL_GetTicks()+6000;}
        if(!background)ImGui::EndDisabled();
        if(!background)ImGui::TextWrapped("Generated maps use the donor map's tag during this play session. Floor and wall textures repeat every 256 world units.");
    }
}

void inventory_quantity_editor_section(){
    if(!ImGui::CollapsingHeader("Inventory Quantity Editor"))return;
    if(!port_inventory_ready()){
        ImGui::TextDisabled("Load a game and enter play to edit inventory quantities.");
        return;
    }
    static int selected=1;
    static char search[96]={};
    int count=0;
    port_inventory_get_quantity(selected,&count);
    char preview[160];
    std::snprintf(preview,sizeof(preview),"%03d: %s (x%d)",selected,
                  item_catalog_name(selected),count);
    if(ImGui::BeginCombo("Item ID",preview)){
        ImGui::InputTextWithHint("##inventory_search","Search ID or item name",search,sizeof(search));
        for(int id=0;id<380;id++){
            int quantity=0;
            port_inventory_get_quantity(id,&quantity);
            char label[160];
            std::snprintf(label,sizeof(label),"%03d: %s (x%d)",id,
                          item_catalog_name(id),quantity);
            if(!contains_text_ignore_case(label,search))continue;
            if(ImGui::Selectable(label,selected==id))selected=id;
        }
        ImGui::EndCombo();
    }
    if(port_inventory_get_quantity(selected,&count)){
        if(ImGui::InputInt("Quantity",&count)){
            count=std::clamp(count,0,255);
            port_inventory_set_quantity(selected,count);
        }
    }
    ImGui::TextDisabled("Inventory quantities are stored as bytes (0 to 255).");
}

void developer_page() {
    ImGui::TextWrapped("For testing and bug reports.");
    speed_section();
    game_section();
    character_editor_section();
    character_loader_section();
    magic_editor_section();
    inventory_quantity_editor_section();
    data_editor_section(PORT_DATA_LEVEL, "Level Up Editor");
    data_editor_section(PORT_DATA_WEAPON, "Weapon Data Editor");
    data_editor_section(PORT_DATA_WORN, "Armor/Accessories Data Editor");
    data_editor_section(PORT_DATA_EQUIPMENT_STATUS, "Equipment Status Editor");
    spell_status_editor_section();
    data_editor_section(PORT_DATA_ITEM, "Item Usage Editor");
    data_editor_section(PORT_DATA_MERCHANT, "Merchant Editor");
    texture_viewer_section();
    map_generator_section();
    teleport_section();
    save_states_section();
    renderer_section();
    debug_tools();
}

// ---- General -------------------------------------------------------------------------------------
void overlay_section() {
    PortSettings &s = port_settings;

    ImGui::SeparatorText("Overlay");
    static float scale = -1.0f;
    if (!ImGui::IsAnyItemActive() || scale < 0.0f)
        scale = s.ui_scale;
    ImGui::SliderFloat("Overlay size", &scale, 0.75f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        s.ui_scale = std::round(scale * 20.0f) / 20.0f;
        changed();
    }
    tooltip("Applies when you let go of the slider.");
}

void general_page() {
    overlay_section();
    ImGui::SeparatorText("Settings file");
    ImGui::TextWrapped("%s", port_settings_path());
    ImGui::TextDisabled("Options on the command line override it for one run.");
}


// ---- Windows -------------------------------------------------------------------------------------
// The Settings window's pages, in the sidebar's order; the id names a page for KF4_OVERLAY_SHOT
struct PageEntry {
    const char *name;
    const char *id;
    void (*draw)();
};
const PageEntry pages[] = {
    {"Developer", "developer", developer_page},
    {"General", "general", general_page},
};
const int PAGE_COUNT = int(sizeof(pages) / sizeof(pages[0]));

void settings_window() {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
                                   viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
                            shot_mode ? ImGuiCond_Always : ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    // as large as the scale asks, within the window
    ImVec2 size(700 * applied_scale, 560 * applied_scale);
    size.x = size.x < viewport->WorkSize.x - 16 ? size.x : viewport->WorkSize.x - 16;
    size.y = size.y < viewport->WorkSize.y - 16 ? size.y : viewport->WorkSize.y - 16;
    ImGui::SetNextWindowSize(size, shot_mode ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Settings", &show_settings)) {
        ImGui::End();
        return;
    }
    ImGui::BeginChild("pages", ImVec2(130 * applied_scale, 0), ImGuiChildFlags_Borders);
    for (int i = 0; i < PAGE_COUNT; i++)
        if (ImGui::Selectable(pages[i].name, page == i))
            page = i;
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("page");
    pages[page].draw();
    ImGui::EndChild();
    ImGui::End();
}

void about_window() {
    if (!ImGui::Begin("About", &show_about, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    ImGui::Text("Holyland: King's Field IV on the PC, built from the kfiv-decomp decompilation");
    ImGui::TextDisabled("%s", update_badge_version_line());
    ImGui::Separator();
    ImGui::BulletText("The game's code: kfiv-decomp (Voicedrew11 and contributors)");
    ImGui::BulletText("The GS: paraLLEl-GS (Arntzen Software, LGPL-3.0+)");
    ImGui::BulletText("The SPU2: ico-audio, from ico-pc (MIT)");
    ImGui::BulletText("The Verdite layout: Verdite2 (Voicedrew11, MIT)");
    ImGui::BulletText("Dear ImGui (MIT), cJSON (MIT), SDL3 (zlib)");
    ImGui::BulletText("The menu: RmlUi (MIT), FreeType (FreeType Licence)");
    ImGui::BulletText("Its fonts: Cinzel (Natanael Gama) and Spectral (Production Type), SIL OFL 1.1");
    ImGui::End();
}

void menu_bar() {
    if (!ImGui::BeginMainMenuBar())
        return;
    ImGui::MenuItem("Settings", nullptr, &show_settings);
    ImGui::MenuItem("About", nullptr, &show_about);
    char status[96];
    std::snprintf(status, sizeof(status), "%s to close%s", port_overlay_key(),
                  port_overlay_paused() ? "   (game paused)" : "");
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(status).x - 16);
    ImGui::TextDisabled("%s", status);
    ImGui::EndMainMenuBar();
}

// The last save state request's message, a while after its key was pressed
void draw_toast() {
    Uint32 now = (Uint32)SDL_GetTicks();
    if (toast_until == 0 || (int32_t)(toast_until - now) <= 0)
        return;
    const char *text = toast_text();
    float alpha = (int32_t)(toast_until - now) < 400 ? (float)(int32_t)(toast_until - now) / 400.0f : 1.0f;
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImFont *font = ImGui::GetFont();
    float size = viewport->Size.y / 30.0f > 18.0f ? viewport->Size.y / 30.0f : 18.0f;
    ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    ImVec2 at((viewport->Size.x - extent.x) * 0.5f, viewport->Size.y * 0.2f);
    ImDrawList *draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(at.x - size * 0.6f, at.y - size * 0.3f),
                        ImVec2(at.x + extent.x + size * 0.6f, at.y + extent.y + size * 0.3f),
                        IM_COL32(0, 0, 0, (int)(150 * alpha)), size * 0.3f);
    draw->AddText(font, size, at, IM_COL32(255, 235, 170, (int)(255 * alpha)), text);
}

// "Preparing shaders": the renderer's pipelines made before play (port_gs_shaders_building), the game waiting
bool building_shown() {
    int done, total;
    return port_gs_shaders_building(&done, &total) != 0 && total > 0;
}

void draw_building() {
    int done, total;
    if (!port_gs_shaders_building(&done, &total) || total <= 0)
        return;
    char text[64];
    std::snprintf(text, sizeof(text), "Preparing shaders... %d%%", done * 100 / total);
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImFont *font = ImGui::GetFont();
    float size = viewport->Size.y / 30.0f > 18.0f ? viewport->Size.y / 30.0f : 18.0f;
    ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    ImVec2 at((viewport->Size.x - extent.x) * 0.5f, (viewport->Size.y - extent.y) * 0.5f);
    ImDrawList *draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(at.x - size * 0.5f, at.y - size * 0.25f),
                        ImVec2(at.x + extent.x + size * 0.5f, at.y + extent.y + size * 0.25f), IM_COL32(0, 0, 0, 150),
                        size * 0.3f);
    draw->AddText(font, size, at, IM_COL32(255, 235, 170, 255), text);
}

// ---- KF4_OVERLAY_SHOT ----------------------------------------------------------------------------
// Pages' ids that are gone (November 2026's reorganizations), so older scripts still open one
const struct {
    const char *old_id;
    const char *id;
} page_aliases[] = {{"audio", "general"},    {"interface", "general"}, {"savestates", "developer"},
                    {"mods", "developer"},   {"debug", "developer"},   {"display", "general"},
                    {"graphics", "general"}, {"controls", "general"},  {"gameplay", "general"},
                    {"saves", "developer"}};

int page_index(const char *id) {
    for (int i = 0; i < PAGE_COUNT; i++)
        if (std::strcmp(pages[i].id, id) == 0)
            return i;
    return -1;
}

void parse_shots(const char *text) {
    std::string spec = text;
    size_t at = 0;

    while (at < spec.size()) {
        size_t end = spec.find(',', at);
        std::string item = spec.substr(at, end == std::string::npos ? std::string::npos : end - at);
        size_t sign = item.find('@');
        at = end == std::string::npos ? spec.size() : end + 1;
        if (sign == std::string::npos)
            continue;
        std::string name = item.substr(0, sign);
        Shot shot = {-1, std::strtoull(item.c_str() + sign + 1, nullptr, 0), ""};
        if (name.rfind("ui-", 0) == 0) { // the player menu on a tab, the overlay closed
            shot.page = PAGE_COUNT;
            shot.ui_tab = name.substr(3);
            shots.push_back(shot);
            continue;
        }
        for (int i = 0; i < PAGE_COUNT; i++)
            if (name == pages[i].id)
                shot.page = i;
        for (const auto &alias : page_aliases)
            if (name == alias.old_id)
                shot.page = page_index(alias.id);
        if (name == "closed")
            shot.page = PAGE_COUNT;
        if (name == "map") // the automap mod's full map, the overlay closed
            shot.page = PAGE_COUNT + 1;
        if (name == "mini") // the automap mod's minimap: the overlay closed, one picture a vblank
            shot.page = PAGE_COUNT + 2;
        if (name == "menu") // the game's menu with the extended stats mod's lines: the overlay closed, one a vblank
            shot.page = PAGE_COUNT + 3;
        if (name == "profiler") // the profiler's panel (Shift+P), the overlay closed: one a vblank
            shot.page = PAGE_COUNT + 4;
        if (shot.page < 0) {
            std::fprintf(stderr, "[overlay] KF4_OVERLAY_SHOT: no page called %s (display, graphics, controls, "
                                 "gameplay, saves, general, developer, closed, map, mini, menu, profiler, ui-<tab>)\n",
                         name.c_str());
            continue;
        }
        shots.push_back(shot);
    }
    shot_mode = !shots.empty();
}

// Opens the page at its vblank; the picture is taken 4 vblanks on, once the windows have their sizes
const uint64_t SHOT_SETTLE = 4;

void shot_open() {
    if (shot_next >= shots.size())
        return;
    const Shot &shot = shots[shot_next];
    if (port_vblank_count() < shot.vblank)
        return;
    // the player menu opened (and its keys pressed) once a picture, not each vblank until it is taken
    static size_t ui_shown_for = SIZE_MAX;
    if (ui_shown_for != shot_next) {
        ui_shown_for = shot_next;
        if (!shot.ui_tab.empty() ? !port_player_ui_show(shot.ui_tab.c_str())
                                 : port_player_ui_open() && !port_player_ui_show(nullptr))
            std::fprintf(stderr, "[overlay] KF4_OVERLAY_SHOT: no player menu tab %s\n", shot.ui_tab.c_str());
    }
    automap_view_open_for_shot(shot.page == PAGE_COUNT + 1);
    profiler_show_for_shot(shot.page == PAGE_COUNT + 4);
    if (shot.page >= PAGE_COUNT) {
        overlay_open = false;
    } else {
        overlay_open = true;
        show_settings = true;
        page = shot.page;
    }
}

bool shot_due() {
    return ready && shot_next < shots.size() && port_vblank_count() >= shots[shot_next].vblank + SHOT_SETTLE;
}

// The window's picture (NULL: it could not be read back) as the next test picture
void shot_write(const uint32_t *pixels, int width, int height) {
    const Shot &shot = shots[shot_next];
    if (pixels != nullptr) {
        char path[4096];
        if (shot.page > PAGE_COUNT) // the automap's, the menu's and the profiler's: one a vblank
            std::snprintf(path, sizeof(path), "%s/overlay_%s_%llu.png", port_options.dump_dir ? port_options.dump_dir : ".",
                          shot.page == PAGE_COUNT + 1   ? "map"
                          : shot.page == PAGE_COUNT + 2 ? "mini"
                          : shot.page == PAGE_COUNT + 3 ? "menu"
                                                        : "profiler",
                          (unsigned long long)shot.vblank);
        else // (pages has the settings' pages only)
            std::snprintf(path, sizeof(path), "%s/overlay_%s%s.png", port_options.dump_dir ? port_options.dump_dir : ".",
                          shot.ui_tab.empty() ? "" : "ui-",
                          !shot.ui_tab.empty()      ? shot.ui_tab.c_str()
                          : shot.page == PAGE_COUNT ? "closed"
                                                    : pages[shot.page].id);
        if (port_png_write(path, pixels, (uint32_t)width, (uint32_t)height))
            std::fprintf(stderr, "[overlay] vblank %llu: %dx%d, %s\n", (unsigned long long)port_vblank_count(), width,
                         height, path);
    }
    shot_next++;
    // the last picture taken, settings.json is written back at exit, so a test sees it round-trip
    if (shot_next == shots.size())
        port_settings_changed();
}

void shot_take() {
    if (!shot_due())
        return;
    int width = 0, height = 0;
    SDL_Surface *read = SDL_RenderReadPixels(renderer, nullptr);
    SDL_Surface *rgba = read != nullptr ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_ABGR8888) : nullptr;
    if (rgba == nullptr) {
        std::fprintf(stderr, "[overlay] cannot read the window back: %s\n", SDL_GetError());
        shot_write(nullptr, 0, 0);
    } else {
        width = rgba->w;
        height = rgba->h;
        std::vector<uint32_t> pixels((size_t)width * height);
        for (int y = 0; y < height; y++)
            std::memcpy(&pixels[(size_t)y * width], static_cast<const uint8_t *>(rgba->pixels) + (size_t)y * rgba->pitch,
                        (size_t)width * 4);
        shot_write(pixels.data(), width, height);
    }
    SDL_DestroySurface(rgba);
    SDL_DestroySurface(read);
}

bool shot_pending() {
    return shot_next < shots.size() && port_vblank_count() >= shots[shot_next].vblank;
}

bool is_mouse_event(Uint32 type) {
    return type == SDL_EVENT_MOUSE_MOTION || type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP ||
           type == SDL_EVENT_MOUSE_WHEEL;
}

bool is_input_event(Uint32 type) {
    switch (type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        return true;
    default:
        return false;
    }
}

} // namespace

// ---- The port's side -----------------------------------------------------------------------------
extern "C" void port_overlay_init(void *sdl_window, void *sdl_renderer) {
    if (!port_settings_active())
        return;
    window = static_cast<SDL_Window *>(sdl_window);
    renderer = static_cast<SDL_Renderer *>(sdl_renderer);
#ifdef KF4_HAVE_PLAYER_UI
    if (renderer == nullptr)
        port_player_ui_init(window); // the player menu: the Vulkan presenter draws it
#endif
    if (const char *spec = std::getenv("KF4_OVERLAY_SHOT"))
        parse_shots(spec);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    // window places are kept beside settings.json; not for test pictures, which start the same each time
    ini_path = std::string(port_data_dir()) + "/overlay.ini";
    io.IniFilename = shot_mode ? nullptr : ini_path.c_str();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    load_font();
    port_stats_overlay_fonts(); // the extended stats mod's font for its lines in the menus
    apply_style();
    bool started;
    if (renderer != nullptr) {
        started = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer) && ImGui_ImplSDLRenderer3_Init(renderer);
    } else {
#ifdef KF4_HAVE_VULKAN_PRESENTER
        started = ImGui_ImplSDL3_InitForVulkan(window) && port_vk_imgui_init();
#else
        started = false;
#endif
    }
    if (!started) {
        std::fprintf(stderr, "[overlay] Dear ImGui did not start: no overlay\n");
        return;
    }
    ready = true;
    std::fprintf(stderr, "[overlay] %s opens the developers' overlay\n", port_overlay_key());
}

extern "C" int port_overlay_event(const void *sdl_event) {
    const SDL_Event *event = static_cast<const SDL_Event *>(sdl_event);

    // the player menu first (F1 and its keys), unless this overlay is open (Shift+F1, or F1 without the menu)
    if (!overlay_open && port_player_ui_event(event))
        return 1;
    if (!ready)
        return 0;
    if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) {
        SDL_Scancode key = event->key.scancode;
        // (F1 gets here only as Shift+F1, or with no player menu; ` is not typed into a text field of the overlay)
        if (key == SDL_SCANCODE_F1 || (key == SDL_SCANCODE_GRAVE && !ImGui::GetIO().WantTextInput) ||
            (overlay_open && key == SDL_SCANCODE_ESCAPE && !ImGui::GetIO().WantTextInput)) {
            set_open(!overlay_open);
            return 1;
        }
        if (key == SDL_SCANCODE_F11) {
            port_settings.fullscreen = !port_settings.fullscreen;
            port_video_apply_settings();
            changed();
            return 1;
        }
        if (!ImGui::GetIO().WantTextInput && profiler_key(*event))
            return 1;
    }
    if (event->type == SDL_EVENT_KEY_UP &&
        (event->key.scancode == SDL_SCANCODE_F1 || event->key.scancode == SDL_SCANCODE_GRAVE ||
         event->key.scancode == SDL_SCANCODE_F11))
        return 1;
    // the automap mod's full map: its key closes it, and it has the mouse while it is open
    if (!overlay_open && automap_view_event(event))
        return 1;
    if (!overlay_open && port_automap_full_open()) {
        ImGui_ImplSDL3_ProcessEvent(event);
        return is_input_event(event->type);
    }
    // the profiler, the overlay closed: the mouse is its, and the keys while one of its text fields is typed in
    if (!overlay_open && profiler_visible()) {
        if (is_mouse_event(event->type)) {
            ImGui_ImplSDL3_ProcessEvent(event);
            return 1;
        }
        if (is_input_event(event->type) && imgui_typing.load()) {
            ImGui_ImplSDL3_ProcessEvent(event);
            return 1;
        }
        if (event->type == SDL_EVENT_KEY_UP)
            ImGui_ImplSDL3_ProcessEvent(event); // (a key let go after typing stopped is let go in ImGui too)
        return 0;
    }
    // closed, it takes nothing more (and ImGui's queue is only emptied by a frame drawn)
    if (!overlay_open)
        return 0;
    ImGui_ImplSDL3_ProcessEvent(event);
    return is_input_event(event->type);
}

extern "C" int port_overlay_visible(void) {
    return port_player_ui_visible() || (ready && (overlay_open || shot_pending() || port_stats_overlay_wants() ||
                     (toast_until != 0 && (int32_t)(toast_until - (Uint32)SDL_GetTicks()) > 0) || building_shown() ||
                     automap_view_visible() || profiler_visible()));
}

extern "C" void *port_overlay_draw_data(void) {
    return drawn ? ImGui::GetDrawData() : nullptr;
}

extern "C" int port_overlay_shot_due(void) {
    return shot_due();
}

extern "C" void port_overlay_shot(const unsigned int *rgba, int width, int height) {
    if (shot_due())
        shot_write(rgba, width, height);
}

extern "C" int port_overlay_open(void) {
    return (ready && overlay_open) || port_player_ui_open();
}

extern "C" int port_overlay_holds_mouse(void) {
    return ready && !overlay_open && profiler_visible();
}

extern "C" int port_overlay_holds_input(void) {
    // The layers over the game, top first. The player menu (F1) is over everything, the full map and the extended
    // stats included (the Vulkan presenter draws it after ImGui), and has the input while it is open; under it the
    // map keeps its own state and has the input back when the menu closes.
    if (port_player_ui_open())
        return 1;
    if (!ready)
        return 0; // (no ImGui: the full map is not drawn, and its key alone closes it, through the game's input)
    return overlay_open || port_automap_full_open() || (profiler_visible() && imgui_typing.load());
}

extern "C" const char *port_overlay_key(void) {
    return port_player_ui_ready() ? "Shift+F1 or `" : "F1 or `";
}

extern "C" int port_overlay_paused(void) {
    bool open = overlay_open || port_player_ui_open();
    return ready && !shot_mode && ((open && port_settings.pause_when_open) || port_automap_holds_game());
}

extern "C" void port_overlay_notify_state(void) {
    toast_text = port_state_message;
    toast_until = (Uint32)SDL_GetTicks() + 2500;
}

extern "C" void port_overlay_notify_quick(void) {
    toast_text = port_quick_message;
    toast_until = (Uint32)SDL_GetTicks() + 3000;
}

extern "C" void port_overlay_notify_debug(void) {
    toast_text = port_debug_message;
    toast_until = (Uint32)SDL_GetTicks() + 4000;
}

extern "C" void port_overlay_vblank(void) {
    if (!ready)
        return;
    if(active_generated_id>=0 && !port_overlay_paused() && port_quick_wanted()==PORT_QUICK_NONE){
        PortGameReadout state{};kf4_game_readout(&state);
        if(state.map_loaded&&state.hp>0&&port_generated_exit_reached(state.map_tag,state.x,state.y,state.z))
            map_generator_section(true);
    }
    port_stats_overlay_update(); // the extended stats mod (port/overlay/stats_panel.cpp)
    profiler_step();             // Shift+P (port/overlay/profiler.cpp)
    // (typing in the profiler's text field blocks the game's keys: port_overlay_holds_input)
}

extern "C" void port_overlay_draw(int x, int y, int width, int height) {
    drawn = false;
    if (!ready)
        return;
    sample_rates();
    port_settings_poll();
    // a new release the launcher found: a note when nothing else is showing
    static bool update_note_pending;
    if (update_badge_poll((Uint32)SDL_GetTicks()))
        update_note_pending = true;
    if (update_note_pending && !building_shown()) {
        update_note_pending = false;
        toast_text = update_badge_note;
        toast_until = (Uint32)SDL_GetTicks() + 6000;
    }
    shot_open();
    if (!port_overlay_visible())
        return;
    if (port_settings.ui_scale != applied_ui_scale)
        apply_style();

    // the controller does not steer the overlay while a slot waits for its button, nor until that
    // button is let go (else the press that binds it would also press the slot again)
    static bool pad_quiet;
    bool listening = port_controls_listening(nullptr, nullptr) != 0;
    ImGuiIO &io = ImGui::GetIO();
    if (listening)
        pad_quiet = true;
    if (pad_quiet)
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    else
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

    if (renderer != nullptr) {
        ImGui_ImplSDLRenderer3_NewFrame();
    } else {
#ifdef KF4_HAVE_VULKAN_PRESENTER
        ImGui_ImplVulkan_NewFrame();
#endif
    }
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (pad_quiet && !listening) {
        bool held = false;
        for (int key = ImGuiKey_GamepadStart; key <= ImGuiKey_GamepadRStickDown; key++)
            held |= ImGui::IsKeyDown((ImGuiKey)key);
        pad_quiet = held;
    }
    automap_view_draw(x, y, width, height); // the automap mod, under the overlay's windows
    draw_toast();
    draw_building();
    port_stats_overlay_draw(overlay_open, x, y, width, height); // the extended stats mod (port/overlay/stats_panel.cpp)
    profiler_draw();                                            // Shift+P (port/overlay/profiler.cpp)
    if (overlay_open) {
        menu_bar();
        if (show_settings)
            settings_window();
        if (show_about)
            about_window();
    }
    (void)x, (void)y, (void)width, (void)height;
    imgui_typing.store(ImGui::GetIO().WantTextInput);
    ImGui::Render();
    if (renderer == nullptr) {
        drawn = true; // the presenter records it, and takes the test picture
        return;
    }
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    shot_take();
}
