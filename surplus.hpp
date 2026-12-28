#pragma once

#include "world_view.hpp"

namespace blasting {

inline const char* ChargeName(ChargeKind kind) {
    if (kind == ChargeKind::Surplus100) return "100 lb bomb";
    if (kind == ChargeKind::Surplus500) return "500 lb bomb";
    return "TNT";
}

inline float BombScale(ChargeKind kind) {
    return kind == ChargeKind::Surplus500 ? 6.3f : 1.45f;
}

inline double BombBodyLength(ChargeKind kind) {
    return kind == ChargeKind::Surplus500 ? 2.236 : 0.92;
}

inline double BombBodyRadius(ChargeKind kind) {
    return kind == ChargeKind::Surplus500 ? 0.2145 : 0.18;
}

namespace native {

constexpr uintptr_t surfaceBlastFn = 0xd97810;
constexpr uintptr_t blastSettings = 0x5ba0;
constexpr uintptr_t rockSoilRadius = 0x5c10;
constexpr uintptr_t rockSoilDepth = 0x5c14;

inline bool SurplusMatches(const uint8_t* image) {
    constexpr uint8_t entry[]{0x41, 0x57, 0xb8, 0xb8, 0x4b, 0, 0, 0x41, 0x56};
    constexpr uint8_t radiusLoad[]{0xc5, 0xfa, 0x10, 0x96, 0x10, 0x5c, 0, 0};
    constexpr uint8_t depthLoad[]{0xc5, 0xfa, 0x10, 0x8e, 0x14, 0x5c, 0, 0};
    __try {
        return image && std::memcmp(image + surfaceBlastFn, entry, sizeof entry) == 0
            && std::memcmp(image + 0xd9cf2f, radiusLoad, sizeof radiusLoad) == 0
            && std::memcmp(image + 0xd9cf44, depthLoad, sizeof depthLoad) == 0
            && image[0xda2185] == 0xe8 && Read<int32_t>(reinterpret_cast<uintptr_t>(image + 0xda2186))
                == static_cast<int32_t>(surfaceBlastFn) - 0xda218a;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct alignas(16) SurfaceBlastOptions {
    float strength = 1;
    uint32_t recordBlast = 1;
    float craterRadius = 0;
    uint32_t reserved = 0;
    float direction[4]{0, -1, 0, 0};
    uint64_t surfaceMode = 0x100000000;
    uint64_t flags = 0;
    uint64_t extra[4]{};
    uint64_t hasSurface = 1;
};
static_assert(offsetof(SurfaceBlastOptions, craterRadius) == 0x08);
static_assert(offsetof(SurfaceBlastOptions, direction) == 0x10);
static_assert(offsetof(SurfaceBlastOptions, hasSurface) == 0x50);

inline bool FireSurplus(const uint8_t* image, uintptr_t site, Vec3 position, ChargeKind kind) {
    // A surface charge uses the stock rock-hole soil footprint. Apply the size
    // to this call only, then restore both settings before the stock rock step.
    const float scale = BombScale(kind);
    SurfaceBlastOptions options;
    alignas(32) const double point[]{position.x, position.y, position.z, 0};
    __try {
        const float radius = Read<float>(site + blastSettings);
        const float crater = Read<float>(site + blastSettings + 0x10);
        auto& soilRadius = *reinterpret_cast<float*>(site + rockSoilRadius);
        auto& soilDepth = *reinterpret_cast<float*>(site + rockSoilDepth);
        const float savedRadius = soilRadius;
        const float savedDepth = soilDepth;
        if (!std::isfinite(radius) || radius <= 0 || !std::isfinite(crater) || crater <= 0
            || !std::isfinite(savedRadius) || savedRadius < 0 || !std::isfinite(savedDepth) || savedDepth < 0) return false;
        options.craterRadius = crater * scale;
        using Blast = void (*)(uintptr_t, const double*, float, const SurfaceBlastOptions*);
        __try {
            soilRadius = savedRadius * scale;
            soilDepth = savedDepth * (kind == ChargeKind::Surplus500 ? scale : std::sqrt(scale));
            reinterpret_cast<Blast>(image + surfaceBlastFn)(site, point, radius * scale, &options);
        } __finally {
            soilRadius = savedRadius;
            soilDepth = savedDepth;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace native
} // namespace blasting
