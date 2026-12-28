#pragma once

#include "field_gear.hpp"

namespace blasting {

struct AugerPose {
    double reach = 0;
    double fold = 0;
    double plunge = 0;
    double spin = 0;
};

inline constexpr int augerExtendedTick = 92;
inline constexpr int augerUprightTick = 200;
inline constexpr int augerSpinStartTick = 210;
inline constexpr int augerContactTick = 258;
inline constexpr int augerDepthTick = 382;
inline constexpr int augerRaisedTick = 446;
inline constexpr int augerFoldedTick = 554;
inline constexpr int augerStowedTick = 630;
inline constexpr int hoistTipTicks = 62;
inline constexpr double augerPivotY = 3.49;
inline constexpr double augerPivotZ = -3.50;
inline constexpr double augerBitLength = 2.60;
inline constexpr double augerStowedTip = augerPivotY - augerBitLength;
inline constexpr double augerSwing = -4.71238898038469;
inline constexpr double augerMaxPlunge = 4.6;
inline constexpr double buriedNoseHeight = .14;

inline double AugerTravelForHoist(double travel) {
    return std::max(0.0, travel + 1.52 + augerPivotZ);
}

inline double Phase(int tick, int first, int last) {
    return UnloadEase(static_cast<double>(tick - first) / (last - first));
}

inline AugerPose TruckAugerPose(int tick, double reach, double toGround, double depth) {
    return {
        reach * Phase(tick, 0, augerExtendedTick) * (1 - Phase(tick, augerFoldedTick, augerStowedTick)),
        Phase(tick, augerExtendedTick, augerUprightTick) * (1 - Phase(tick, augerRaisedTick, augerFoldedTick)),
        (toGround * Phase(tick, augerSpinStartTick, augerContactTick)
         + depth * Phase(tick, augerContactTick, augerDepthTick)) * (1 - Phase(tick, augerDepthTick, augerRaisedTick)),
        15.0 * std::clamp(tick - augerSpinStartTick, 0, augerRaisedTick - augerSpinStartTick)
    };
}

template<class Ground>
bool AugerTouchesGround(const SceneGear& truck, const AugerPose& pose, const Ground& ground) {
    const double sine = std::sin(augerSwing * pose.fold);
    const double cosine = std::cos(augerSwing * pose.fold);
    const auto intersects = [&](double x, double radial, double shaft) {
        const auto point = truck.Point({x, augerPivotY - (shaft + pose.plunge) * sine + radial * cosine,
                                        augerPivotZ - pose.reach + (shaft + pose.plunge) * cosine + radial * sine});
        double floor = 0;
        return ground(point.x, point.z, floor) && point.y <= floor + .035;
    };
    // Sample the flutes and tapered tip as well as the auger centerline.
    for (const double shaft : {.40, .65, .85, 1.10, 1.35, 1.60, 1.85, 2.10, 2.35, augerBitLength}) {
        const double radius = shaft < .8 ? .18
            : std::clamp(std::min((shaft - .73) * 1.9, (augerBitLength - shaft) * 1.55), .03, .41);
        if (intersects(0, 0, shaft)) return true;
        for (int edge = 0; edge < 8; ++edge) {
            const double angle = edge * .7853981633974483;
            if (intersects(radius * std::cos(angle), radius * std::sin(angle), shaft)) return true;
        }
    }
    // Both sides of the mast swing with the drive head.
    for (const double shaft : {.15, .50, .90, 1.30, 1.71}) {
        for (const double x : {-.742, .742}) {
            if (intersects(x, -.122, shaft) || intersects(x, .122, shaft)) return true;
        }
    }
    return false;
}

inline double BombTail(ChargeKind kind) {
    // Positive Z is aft on both native collision meshes.
    return kind == ChargeKind::Surplus500 ? 1.105 : .561;
}

inline double BombSlingDrop(double height, ChargeKind kind) {
    return height - BombBodyRadius(kind);
}

struct SuspendedBombPose {
    Vec3 origin;
    Vec3 nose;
    Vec3 tail;
    double pitch;
};

inline SceneGear SuspendedBombFrame(const SuspendedBombPose& pose, float yaw) {
    const double sy = std::sin(yaw), cy = std::cos(yaw);
    const double sp = std::sin(pose.pitch), cp = std::cos(pose.pitch);
    SceneGear frame;
    frame.origin = pose.origin;
    frame.right = {cy, 0, -sy};
    frame.up = {sy * sp, cp, cy * sp};
    frame.front = {sy * cp, -sp, cy * cp};
    return frame;
}

inline SuspendedBombPose SuspendedBomb(const SceneGear& truck, Vec3 hook, float yaw, double height,
                                       ChargeKind kind, bool tipForHole, double extended, double tilt) {
    const double pitch = 1.5707963267948966 * tilt;
    const Vec3 along{std::sin(yaw), 0, std::cos(yaw)};
    const Vec3 vertical{0, 1, 0};
    const Vec3 up = along * std::sin(pitch) + vertical * std::cos(pitch);
    const Vec3 tailward = along * std::cos(pitch) - vertical * std::sin(pitch);
    const auto radius = BombBodyRadius(kind);
    const auto half = .5 * BombBodyLength(kind);
    // Keep the front sling at the same height during the turn. The tail sling
    // pays out as its end swings inward. Both descend with the main hoist afterward.
    const Vec3 nose = tipForHole
        ? hook - truck.up * BombSlingDrop(height, kind) - along * (half * (1 - extended))
        : hook - truck.up * height + vertical * radius - along * half;
    const Vec3 origin = nose - up * radius + tailward * half;
    const Vec3 tail = origin + up * (radius * 1.5) + tailward * (.68 * half);
    return {origin, nose, tail, pitch};
}

inline double BurialDepth(ChargeKind kind) {
    return BombTail(kind) + .5 * BombBodyLength(kind) - buriedNoseHeight + .05;
}

struct Bore {
    Vec3 rim;
    double radius = 0;
    double depth = 0;
    double toGround = 0;
};

namespace native {

constexpr uintptr_t getGroundCell = 0x8f9fb0;
constexpr uintptr_t findGroundEdit = 0x90b730;
constexpr uintptr_t writeGroundEdit = 0x9149c0;
constexpr uintptr_t positionAttachment = 0x21c040;

inline bool AugerMatches(const uint8_t* image) {
    constexpr uint8_t readCell[]{0x57, 0x56, 0x53, 0x4c, 0x8b, 0x89, 0x58, 0x08, 0, 0};
    constexpr uint8_t editCell[]{0xe8, 0x68, 0x0a, 0xb9, 0xff};
    constexpr uint8_t poseItem[]{0xe8, 0x2d, 0xe2, 0xff, 0xff};
    return std::memcmp(image + getGroundCell, readCell, sizeof readCell) == 0
        && std::memcmp(image + 0xd83f53, editCell, sizeof editCell) == 0
        && std::memcmp(image + 0x21de0e, poseItem, sizeof poseItem) == 0;
}

struct GroundCell {
    float base;
    uint8_t materialsAndFlags[12];
    float thickness[4];

    double Height() const {
        return static_cast<double>(base) + thickness[0] + thickness[1] + thickness[2] + thickness[3];
    }
};
static_assert(sizeof(GroundCell) == 32 && offsetof(GroundCell, thickness) == 16);

inline bool CutBore(const uint8_t* image, uintptr_t site, const GroundQuery& ground,
                    const Bore& bore, double depth) {
    struct Edit { uint32_t cell; int32_t sheet; uint32_t offset; };
    using Get = const GroundCell* (*)(uintptr_t, uint32_t);
    using Find = void (*)(Edit*, uintptr_t, uint32_t, float);
    using Write = void (*)(uintptr_t, const Edit*, const GroundCell*);
    const auto get = reinterpret_cast<Get>(image + getGroundCell);
    const auto find = reinterpret_cast<Find>(image + findGroundEdit);
    const auto write = reinterpret_cast<Write>(image + writeGroundEdit);
    const uintptr_t grid = site + 0x3978;
    const double radius = bore.radius;
    if (!ground.fn || ground.cell < .05f || depth <= 0
        || bore.rim.x - radius < ground.minX || bore.rim.x + radius >= ground.maxX
        || bore.rim.z - radius < ground.minZ || bore.rim.z + radius >= ground.maxZ) return false;
    struct Cut { Edit edit; GroundCell cell; };
    std::array<Cut, 40 * 40> cuts;
    size_t count = 0;
    __try {
        const auto cellX = [&](double x) { return static_cast<int>(std::floor((x - ground.minX) / ground.cell)); };
        const auto cellZ = [&](double z) { return static_cast<int>(std::floor((z - ground.minZ) / ground.cell)); };
        const int width = Read<int>(site + terrainWidth);
        const auto tileCountX = Read<int>(site + 0x3a1c);
        const auto tiles = Read<uintptr_t>(site + 0x16498);
        if (!tiles || tileCountX <= 0) return false;
        for (int z = cellZ(bore.rim.z - radius); z <= cellZ(bore.rim.z + radius); ++z) {
            const double dz = ground.minZ + (z + .5) * ground.cell - bore.rim.z;
            for (int x = cellX(bore.rim.x - radius); x <= cellX(bore.rim.x + radius); ++x) {
                const double dx = ground.minX + (x + .5) * ground.cell - bore.rim.x;
                const double distance = std::hypot(dx, dz);
                if (distance >= radius) continue;
                const auto tile = (z / 32) * tileCountX + x / 32;
                if (Read<uint8_t>(tiles + tile * 72ull + 0x30)) return false;
                const auto index = static_cast<uint32_t>(z * width + x);
                const double edge = UnloadEase((radius - distance) / std::max(.27, ground.cell * 1.35));
                const float target = static_cast<float>(bore.rim.y - depth * edge);
                Edit edit{};
                find(&edit, grid, index, target);
                // Keep sheets and bridges intact. The truck drills the open ground.
                if (edit.sheet >= 0) return false;
                const auto* original = get(grid, index);
                if (!original) return false;
                auto cell = *original;
                double cut = cell.Height() - target;
                if (!std::isfinite(cut) || cut > bore.depth + 1) return false;
                if (cut <= .002) continue;
                for (int layer = 3; layer >= 0 && cut > 0; --layer) {
                    const auto amount = std::clamp(cut, 0.0, std::max(0.0, static_cast<double>(cell.thickness[layer])));
                    cell.thickness[layer] -= static_cast<float>(amount);
                    cut -= amount;
                }
                cell.base -= static_cast<float>(cut);
                if (count == cuts.size()) return false;
                cuts[count++] = {edit, cell};
            }
        }
        for (size_t i = 0; i < count; ++i)
            write(grid, &cuts[i].edit, &cuts[i].cell);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool PlaceSuspendedBomb(const MLApi& api, uintptr_t site, SceneGear& item,
                               const SuspendedBombPose& pose, float yaw) {
    const double pitch = pose.pitch;
    const auto model = SuspendedBombFrame(pose, yaw);
    struct alignas(32) Pose {
        float right[4], up[4], front[4], unused[4];
        double position[4];
    };
    static_assert(offsetof(Pose, position) == 0x40);
    const auto axis = [](Vec3 v, float (&out)[4]) {
        out[0] = static_cast<float>(v.x);
        out[1] = static_cast<float>(v.y);
        out[2] = static_cast<float>(v.z);
    };
    Pose frame{};
    axis(model.right, frame.right);
    axis(model.up, frame.up);
    axis(model.front, frame.front);
    frame.position[0] = model.origin.x;
    frame.position[1] = model.origin.y;
    frame.position[2] = frame.position[3] = model.origin.z;
    const double hs = std::sin(pitch * .5), hc = std::cos(pitch * .5);
    const double ys = std::sin(yaw * .5f), yc = std::cos(yaw * .5f);
    alignas(16) const float rotation[]{static_cast<float>(hs * yc), static_cast<float>(hc * ys),
                                      static_cast<float>(-hs * ys), static_cast<float>(hc * yc)};
    __try {
        if (!UpdateSceneGear(api, site, item)) return false;
        const auto machine = MachineAt(site, item.index);
        using Place = void (*)(uintptr_t, uintptr_t, const Pose*, const float*, float);
        reinterpret_cast<Place>(api.game + positionAttachment)(machine, site + 0x4a40, &frame, rotation, -1);
        return UpdateSceneGear(api, site, item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace native
} // namespace blasting
