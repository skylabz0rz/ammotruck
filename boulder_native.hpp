#pragma once

#include "field_gear.hpp"

namespace blasting::native {

enum class BoulderAction : uint8_t { Drop = 2, PickUp = 7 };

struct ContextAction {
    BoulderAction action{};
    uint8_t padding[3]{};
    int32_t other[3]{-1, -1, -1};
    int32_t object = 0;
    int32_t tag = -1;
};
static_assert(sizeof(ContextAction) == 0x18);

struct ContextActions {
    ContextAction* first;
    size_t count;
    size_t capacity;
};

struct GameString {
    const char* data;
    size_t length;
};

constexpr int32_t bombCarryTag = 0x42534d42;
enum class FieldAction : int32_t {
    OpenBox = 0x42574601,
    DeployWire,
    AttachWire,
    JoinSpool,
    PickUpBox,
    PickUpSpool,
    SetDownGear,
    PlugWire,
    OpenCrate,
    OpenHowitzer,
    PickUpRound,
    LoadHowitzer,
};

inline bool IsFieldAction(int32_t tag) {
    return tag >= static_cast<int32_t>(FieldAction::OpenBox) && tag <= static_cast<int32_t>(FieldAction::LoadHowitzer);
}

enum class StockTool : int32_t { None = 0, Stakes = 1, Tow = 3, Dynamite = 5, Flags = 9 };

inline StockTool SelectedStockTool(uintptr_t site) {
    __try { return Read<StockTool>(site + 0xa88); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return static_cast<StockTool>(-1); }
}

inline bool DynamiteSlotSelected(uintptr_t site) {
    return SelectedStockTool(site) == StockTool::Dynamite;
}

// Same line state the native chain input uses to recognize a local winch hook.
inline bool StockWinchHookHeld(uintptr_t site) {
    constexpr size_t lineSize = 0x420;
    __try {
        const auto first = Read<uintptr_t>(site + 0x10f70);
        const auto count = Read<size_t>(site + 0x10f78);
        if (!first || count > 4096) return false;
        const auto end = first + count * lineSize;
        const int owner = Read<int>(site + localOwner);
        for (auto line = first; line != end; line += lineSize) {
            if (Read<uint8_t>(line) == 2 && Read<uint8_t>(line + 8) == 4
                && Read<uint8_t>(line + 0x60) == 0 && Read<int>(line + 0x64) == owner) return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

inline bool StockTowToolSelected(uintptr_t site) {
    return SelectedStockTool(site) == StockTool::Tow;
}

inline bool StockTowAction(uintptr_t site) {
    return StockTowToolSelected(site) || StockWinchHookHeld(site);
}

inline bool TowAttachMatches(const uint8_t* image) {
    constexpr uint8_t entry[]{0x41, 0x56, 0x57, 0x56, 0x53, 0x48, 0x81, 0xec, 0x98, 0x02, 0, 0};
    return std::memcmp(image + 0xe53020, entry, sizeof entry) == 0;
}

inline bool AttachStockTow(const uint8_t* image, uintptr_t site) {
    return reinterpret_cast<bool (*)(uintptr_t)>(image + 0xe53020)(site);
}

constexpr uintptr_t stockCarryBody = 0x1130c;
constexpr uintptr_t carryAnimationFn = 0x5fc510;
constexpr uintptr_t carryProgressFn = 0x5fc600;
constexpr uintptr_t carryAnimation = 0x195c;
constexpr uintptr_t carryAnimationTime = 0x1960;

inline bool StockBoulderHeld(uintptr_t site) {
    __try { return Read<int32_t>(site + stockCarryBody) != -1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return true; }
}

inline uintptr_t CarryFigure(const uint8_t* image, uintptr_t site) {
    const auto walker = LocalWalker(site);
    if (!walker) return 0;
    using Figure = uintptr_t (*)(uintptr_t, uintptr_t);
    return reinterpret_cast<Figure>(image + 0xd14420)(site, walker);
}

inline bool LocalCarryPose(const uint8_t* image, uintptr_t site, uintptr_t figure) {
    __try {
        return figure && CarryFigure(image, site) == figure && OnFoot(site, image) && !StockBoulderHeld(site);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline bool StartBoulderAnimation(const uint8_t* image, uintptr_t site, BoulderAction action, float heading) {
    __try {
        const auto walker = CarryFigure(image, site);
        if (!walker || Read<int>(walker + carryAnimation) != 0) return false;
        const int kind = action == BoulderAction::PickUp ? 1 : 2;
        const float speed = kind == 1 ? Read<float>(site + 0x139e4) : 1.0f;
        if (!std::isfinite(speed) || !std::isfinite(heading)) return false;
        using Animate = bool (*)(uintptr_t, int, float, float, float);
        return reinterpret_cast<Animate>(image + carryAnimationFn)(walker, kind, heading, speed, -1.0f);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline void EndLiftAttempt(const uint8_t* image, uintptr_t site) {
    __try {
        const auto walker = CarryFigure(image, site);
        if (walker) reinterpret_cast<void (*)(uintptr_t)>(image + 0x5fc4f0)(walker);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

struct BoulderAnimation {
    int kind = 0;
    float time = 0;
    float progress = 0;
};

inline BoulderAnimation ReadBoulderAnimation(const uint8_t* image, uintptr_t site) {
    __try {
        const auto walker = CarryFigure(image, site);
        if (!walker) return {};
        const auto state = Read<int>(walker + carryAnimation);
        if (state != 1 && state != 2) return {};
        using Progress = float (*)(uintptr_t);
        return {state, Read<float>(walker + carryAnimationTime),
                reinterpret_cast<Progress>(image + carryProgressFn)(walker)};
    } __except (EXCEPTION_EXECUTE_HANDLER) { return {}; }
}

inline float BoulderReleaseTime(uintptr_t site) {
    __try {
        const float time = Read<float>(site + 0x13a60);
        if (std::isfinite(time) && time > 0.05f && time < 5.f) return time;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0.35f;
}

inline bool BoulderBridgeMatches(const uint8_t* image) {
    constexpr uint8_t animation[]{0x44, 0x8b, 0x89, 0x00, 0x12, 0, 0, 0x45, 0x85, 0xc9};
    constexpr uint8_t progress[]{0x8b, 0x81, 0x5c, 0x19, 0, 0};
    constexpr uint8_t figure[]{0x4c, 0x8b, 0x89, 0xb0, 0x25, 0x01, 0};
    constexpr uint8_t endLift[]{0x83, 0xb9, 0x5c, 0x19, 0, 0, 1};
    __try {
        return std::memcmp(image + carryAnimationFn, animation, sizeof animation) == 0
            && std::memcmp(image + carryProgressFn, progress, sizeof progress) == 0
            && std::memcmp(image + 0xd14420, figure, sizeof figure) == 0
            && std::memcmp(image + 0x5fc4f0, endLift, sizeof endLift) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

} // namespace blasting::native
