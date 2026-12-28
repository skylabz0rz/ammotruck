#pragma once

#include "game_charges.hpp"
#include "cable.hpp"

namespace blasting {
namespace native {

// The public build's main loop passes site+0x35cc0 to the stock view/projection
// builder. Sample the site surface directly, independently of loaded machines.
constexpr uintptr_t cameraState = 0x35cc0;
constexpr uintptr_t projectionFn = 0xef5f0;
constexpr uintptr_t terrainSurfaceFn = 0xd17c40;
constexpr uintptr_t terrainWidth = 0x3a14;
constexpr uintptr_t terrainHeight = 0x3a18;
constexpr uintptr_t terrainCellSize = 0x3a24;
constexpr uintptr_t terrainOriginX = 0x3a34;
constexpr uintptr_t terrainOriginZ = 0x3a38;
constexpr uintptr_t solidRayFn = 0x17139b0;
constexpr uintptr_t physicsContext = 0x4a40;

inline bool SolidRayMatches(const uint8_t* image) {
    constexpr uint8_t call[]{0xe8, 0x15, 0xeb, 0x25, 0x01};
    return std::memcmp(image + 0x4b4e96, call, sizeof call) == 0;
}

struct SolidRayFilter {
    const uintptr_t* functions;
    std::array<uint32_t, 4> ignored{UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
};

inline bool RayIncludesId(const SolidRayFilter* filter, const uint32_t* id) {
    return std::find(filter->ignored.begin(), filter->ignored.end(), *id) == filter->ignored.end();
}

inline bool RayIncludesBody(const SolidRayFilter*, uintptr_t body) {
    return (Read<uint8_t>(body + 0x89) & 1) == 0;
}

inline bool CastSolid(const uint8_t* image, uintptr_t site, Vec3 start, Vec3 end, Vec3& hit) {
    const Vec3 delta = end - start;
    const double distance = delta.Length();
    if (!std::isfinite(distance) || distance <= .06) return false;
    struct alignas(32) Ray { double start[4]; float direction[8]; };
    struct Result { uint32_t id = UINT32_MAX; float fraction = 1.0000001f; uint32_t subshape = UINT32_MAX; };
    const Ray ray{{start.x, start.y, start.z, 0}, {static_cast<float>(delta.x), static_cast<float>(delta.y),
                                                   static_cast<float>(delta.z), 0}};
    using Cast = bool (*)(uintptr_t, const Ray*, Result*, const void*, const void*, const SolidRayFilter*);
    __try {
        const auto physics = Read<uintptr_t>(site + physicsContext + 0x28);
        if (!physics) return false;
        const auto world = Read<uintptr_t>(physics + 0x38);
        if (!world) return false;
        // Reuse the engine's unrestricted layer filters. Its walking ray only
        // accepts selected body categories and can miss vehicle parts.
        const auto broadLayers = image + 0x1f47000;
        const auto objectLayers = image + 0x1f462b0;
        const auto nativeFilter = reinterpret_cast<uintptr_t>(image + 0x1d8a400);
        const uintptr_t functions[]{Read<uintptr_t>(nativeFilter), Read<uintptr_t>(nativeFilter + sizeof uintptr_t),
                                     reinterpret_cast<uintptr_t>(&RayIncludesId),
                                     reinterpret_cast<uintptr_t>(&RayIncludesBody)};
        SolidRayFilter filter{functions};
        const auto cast = reinterpret_cast<Cast>(image + solidRayFn);
        for (auto& ignore : filter.ignored) {
            Result result;
            if (!cast(world + 0x120, &ray, &result, &broadLayers, &objectLayers, &filter)
                || result.id == UINT32_MAX || !std::isfinite(result.fraction) || result.fraction > 1.f) return false;
            if (result.fraction * distance > .025) {
                hit = start + delta * result.fraction;
                return true;
            }
            // Ignore a collider containing the camera and continue looking.
            ignore = result.id;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return false;
}

inline bool SolidBetween(const uint8_t* image, uintptr_t site, Vec3 eye, Vec3 point) {
    const auto delta = point - eye;
    const double distance = delta.Length();
    if (!std::isfinite(distance) || distance <= .16) return false;
    Vec3 hit;
    return CastSolid(image, site, eye + delta * (.05 / distance), point - delta * (.045 / distance), hit);
}

inline bool WorldViewMatches(const uint8_t* image) {
    constexpr uint8_t camera[] = {0x49, 0x8d, 0x86, 0xc0, 0x5c, 0x03, 0};
    constexpr uint8_t view[] = {0x56, 0x53, 0x48, 0x81, 0xec, 0xc8, 0, 0, 0};
    constexpr uint8_t surface[] = {0x53, 0x48, 0x81, 0xec, 0xc0, 0, 0, 0};
    constexpr uint8_t sample[] = {0x48, 0x83, 0xec, 0x48, 0xc5, 0xfa, 0x10, 0x81, 0x24, 0x3a, 0, 0};
    __try {
        return image && std::memcmp(image + 0x96bb13, camera, sizeof camera) == 0
            && std::memcmp(image + projectionFn, view, sizeof view) == 0
            && std::memcmp(image + terrainSurfaceFn, surface, sizeof surface) == 0
            && std::memcmp(image + 0xd174b0, sample, sizeof sample) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct WorldView {
    Vec3 eye;
    std::array<float, 16> matrix{};

    ClipPoint Project(Vec3 point) const { return Transform(matrix, point - eye); }
};

inline bool CurrentView(const uint8_t* image, uintptr_t site, float aspect, WorldView& out) {
    // Keep the camera's angles and lens while using eye-relative coordinates.
    // Dirt Town stores the eye in doubles and the projection matrix in floats.
    struct alignas(32) Camera {
        double eye[4];
        float anglesAndLens[8];
    };
    __try {
        if (!std::isfinite(aspect) || aspect <= 0) return false;
        auto camera = Read<Camera>(site + cameraState);
        out.eye = {camera.eye[0], camera.eye[1], camera.eye[2]};
        const float fov = camera.anglesAndLens[2];
        const float nearPlane = camera.anglesAndLens[4];
        const float farPlane = camera.anglesAndLens[5];
        for (double axis : camera.eye) if (!std::isfinite(axis)) return false;
        for (size_t i = 0; i < 6; ++i) if (!std::isfinite(camera.anglesAndLens[i])) return false;
        if (fov < 5 || fov > 170 || nearPlane <= 0 || farPlane <= nearPlane) return false;
        for (double& axis : camera.eye) axis = 0.0;
        using Build = void (*)(float*, const Camera*, float, float);
        reinterpret_cast<Build>(image + projectionFn)(out.matrix.data(), &camera, aspect, farPlane);
        for (float value : out.matrix) if (!std::isfinite(value)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline float CameraYaw(uintptr_t site) {
    __try {
        const float yaw = Read<float>(site + cameraState + 0x20);
        return std::isfinite(yaw) ? yaw : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

struct GroundQuery {
    using Fn = float (*)(uintptr_t, float, float, float, float*);
    uintptr_t site = 0;
    Fn fn = nullptr;
    float cell = 0;
    double minX = 0, maxX = 0, minZ = 0, maxZ = 0;

    bool operator()(double x, double z, double& height) const {
        if (!fn || !(x >= minX && x <= maxX && z >= minZ && z <= maxZ)) return false;
        // Restrict interpolation to existing cell centers along the boundary.
        const double inset = 0.5 * cell;
        float fx = static_cast<float>(std::clamp(x, minX + inset, maxX - inset));
        float fz = static_cast<float>(std::clamp(z, minZ + inset, maxZ - inset));
        alignas(16) float normal[4]{};
        __try {
            height = fn(site, fx, fz, 0.0f, normal);
            return std::isfinite(height) && std::abs(height) < 10000;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
};

inline GroundQuery GroundFor(const uint8_t* image, uintptr_t site) {
    __try {
        const int width = Read<int>(site + terrainWidth);
        const int depth = Read<int>(site + terrainHeight);
        const float cell = Read<float>(site + terrainCellSize);
        if (width < 2 || width > 16384 || depth < 2 || depth > 16384 || !(cell > 0.01f && cell < 25)) return {};
        const double x = static_cast<double>(Read<int>(site + terrainOriginX)) * cell;
        const double z = static_cast<double>(Read<int>(site + terrainOriginZ)) * cell;
        return {site, reinterpret_cast<GroundQuery::Fn>(image + terrainSurfaceFn),
                cell, x, x + width * cell, z, z + depth * cell};
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return {};
}

} // namespace native
} // namespace blasting
