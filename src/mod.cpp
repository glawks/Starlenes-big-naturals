// Rilgar's hoverboard girl easter egg, turned up: every flip near her adds more than one step to her
// counter, and the counter's cap and the scale cap are raised far beyond the game's (20 steps, 3.7x).
//
// How the game does it (Lombyte decomp, src/overlays/l05/mobys/hoverboard_girl.c): a high jump within
// 15 units, facing her, adds 1 to state->breast_growth_count (capped at 20). The scale is
// 1 + 0.15 * count, capped at 3.7, set as a joint target each frame. Crouching nearby takes 1 off.
//
// This mod keeps its own counter and wraps her update (class 918, level 5):
//   before: the game's counter is set to a mid-way value, the game's global copy is zeroed (so the
//           game's own 3.7 cap never writes), and the joint targets come from this mod's counter;
//   after:  how far the game moved the mid-way value says what happened (up = a flip, down = a crouch),
//           and this mod's counter changes by its own step instead.
#include "openrac/mod.hpp"

#include "openrac/games/rac1.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

// Game-memory layout, the same on both discs (Lombyte decomp, hoverboard_girl.c; rac1-decomp,
// l05_rilgar/electric_gate.c, HGState).
constexpr openrac::gaddr kStatePtrOffset = 0x78;      // moby -> HoverboardGirlState*
constexpr openrac::gaddr kCountOffset = 0x260;        // state -> breast_growth_count (s32)
constexpr openrac::gaddr kJointsOffset = 0x40;        // state -> joints[4], 0x80 bytes each
constexpr openrac::gaddr kJointSize = 0x80;
constexpr openrac::gaddr kTargetRotationY = 0x64;     // joint -> target_rotation[1]
constexpr openrac::gaddr kTargetScale = 0x70;         // joint -> target_scale
constexpr int kBreastJointA = 2;                      // the two joints the game scales
constexpr int kBreastJointB = 3;

constexpr int kLevelRilgar = 5;

// Rilgar's level-program globals, which sit at different addresses on each disc.
struct Globals {
    openrac::gaddr count;      // breast_growth_count_gp
    openrac::gaddr game_mode;  // game_mode (2 = cutscene)
    openrac::gaddr frame;      // frame_number
};
// NTSC-U (SCUS_971.99): Lombyte, src/overlays/l05/mobys/hoverboard_girl.c.
constexpr Globals kNtsc = {0x00161ED0, 0x0015F5C4, 0x0015F5CC};
// PAL (SCES_509.16, disc v2.00): rac1-decomp, config/names.tsv (g_breast_growth_count, game_mode,
// rilgar_frame_count).
constexpr Globals kPal = {0x00161F90, 0x0015F6A8, 0x0015F6B0};

constexpr std::int32_t kMidway = 10;                  // the game clamps its counter to 0..20
constexpr int kGameCap = 20;
constexpr int kCutscene = 2;
constexpr float kPi = 3.1415927f;

struct Gag {
    int step = 10;
    int max_count = 10000;
    float scale_per_count = 0.51f;
    float max_scale = 496.0f;
    bool crouch_shrinks = true;
    Globals globals = kNtsc;

    // Where this mod's counter stands, and what it last wrote to the game's.
    std::int32_t count = 0;
    std::int32_t last_written = 0;
    std::uint32_t last_state = 0;
};

Gag g;

void girl_update(openrac::Mod& mod, openrac::Original<void(std::uint32_t)> original,
                 std::uint32_t moby) {
    if (mod.loaded_level() != kLevelRilgar) {
        original(moby);
        return;
    }
    const auto mem = mod.memory();
    const std::uint32_t state = mem.read<std::uint32_t>(moby + kStatePtrOffset);
    if (state == 0) {
        original(moby);
        return;
    }

    const openrac::gaddr global_count = mod.relocate_level(kLevelRilgar, g.globals.count);
    const openrac::gaddr global_mode = mod.relocate_level(kLevelRilgar, g.globals.game_mode);
    const openrac::gaddr global_frame = mod.relocate_level(kLevelRilgar, g.globals.frame);
    const bool cutscene = mem.read<std::int32_t>(global_mode) == kCutscene;

    // A new girl (level loaded again) or a counter changed from outside: take the game's value.
    const std::int32_t seen = mem.read<std::int32_t>(state + kCountOffset);
    if (state != g.last_state || seen != g.last_written) {
        g.count = seen;
        g.last_state = state;
    }

    if (!cutscene) {
        // The game's own growth code only runs while this global is not zero; it caps the scale at 3.7.
        mem.write<std::int32_t>(global_count, 0);
        if (g.count > 0) {
            const float scale = std::min(1.0f + g.scale_per_count * static_cast<float>(g.count), g.max_scale);
            const std::int32_t frame = mem.read<std::int32_t>(global_frame);
            const float sway = std::sin(static_cast<float>(frame & 0x7F) * 0.0078125f * kPi) * 0.61086524f;
            for (const int joint : {kBreastJointA, kBreastJointB}) {
                const openrac::gaddr j = state + kJointsOffset + kJointSize * static_cast<openrac::gaddr>(joint);
                mem.write<float>(j + kTargetScale, scale);
                mem.write<float>(j + kTargetRotationY, sway);
            }
        }
    }

    // The game counts a flip as +1 and a crouch as -1 around this value.
    mem.write<std::int32_t>(state + kCountOffset, kMidway);
    original(moby);

    const std::int32_t moved = mem.read<std::int32_t>(state + kCountOffset) - kMidway;
    if (moved > 0) {
        g.count = std::min(g.count + g.step, g.max_count);
    } else if (moved < 0 && g.crouch_shrinks) {
        g.count = std::max(g.count - 1, 0);
    }

    mem.write<std::int32_t>(state + kCountOffset, g.count);
    g.last_written = g.count;
    // Cutscene copies of her still go through the game's own growth code, which caps at its own limit.
    mem.write<std::int32_t>(global_count, std::min(g.count, kGameCap));
}

void load(openrac::Mod& mod) {
    if (mod.game() != "rac1") {
        throw openrac::Error("this mod is for Ratchet & Clank");
    }
    if (mod.version() == "ntsc") {
        g.globals = kNtsc;
    } else if (mod.version() == "pal") {
        g.globals = kPal;
    } else {
        throw openrac::Error("this mod knows the NTSC-U and PAL (v2.00) discs' memory only");
    }

    g.step = mod.setting<int>("step");
    g.max_count = mod.setting<int>("max_count");
    g.scale_per_count = mod.setting<float>("scale_per_count");
    g.max_scale = mod.setting<float>("max_scale");
    g.crouch_shrinks = mod.setting<bool>("crouch_shrinks");

    mod.hook<openrac::rac1::Moby_HoverboardGirl_Update>(
        [&mod](auto original, std::uint32_t moby) { girl_update(mod, original, moby); });

    mod.info("loaded: flip near the hoverboard girl on Rilgar");
}

}  // namespace

OPENRAC_MOD_CPP("starlenes-big-naturals", "0.2.0", load)
