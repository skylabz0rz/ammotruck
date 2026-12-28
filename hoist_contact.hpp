#pragma once

#include "truck_auger.hpp"
#include <span>

namespace blasting {

struct BombHullBox {
    Vec3 center;
    Vec3 half;
};

// The boxes in the two native bomb definitions, in model coordinates.
inline constexpr BombHullBox smallBombHull[]{
    {{0, .18, -.34}, {.09, .10, .09}},
    {{0, .18, -.022}, {.175, .18, .235}},
    {{0, .18, .394}, {.155, .166, .167}},
};
inline constexpr BombHullBox largeBombHull[]{
    {{0, .2145, -.858}, {.1105, .1105, .195}},
    {{0, .2145, -.26}, {.2106, .2145, .455}},
    {{0, .2145, .481}, {.1625, .1599, .299}},
    {{0, .2145, .936}, {.208, .208, .169}},
};

struct HoistGroundStrike {
    SuspendedBombPose pose;
    Vec3 point;
    double fraction = 1;
};

inline SuspendedBombPose InterpolateBombPose(const SuspendedBombPose& from, const SuspendedBombPose& to, double t) {
    return {from.origin + (to.origin - from.origin) * t,
            from.nose + (to.nose - from.nose) * t,
            from.tail + (to.tail - from.tail) * t,
            std::lerp(from.pitch, to.pitch, t)};
}

template<class Ground>
bool HoistedBombTouches(const SuspendedBombPose& pose, float yaw, ChargeKind kind, const Ground& ground, Vec3& hit) {
    const auto frame = SuspendedBombFrame(pose, yaw);
    double lowest = .012;
    const auto probe = [&](Vec3 local) {
        const auto point = frame.Point(local);
        double floor = 0;
        if (ground(point.x, point.z, floor) && point.y - floor < lowest) {
            lowest = point.y - floor;
            hit = {point.x, floor, point.z};
        }
    };
    const std::span<const BombHullBox> hull = kind == ChargeKind::Surplus500
        ? std::span<const BombHullBox>(largeBombHull) : std::span<const BombHullBox>(smallBombHull);
    for (const auto& box : hull) {
        for (const double x : {-1., 0., 1.})
            for (const double y : {-1., 0., 1.})
                for (const double z : {-1., 0., 1.})
                    probe(box.center + Vec3{x * box.half.x, y * box.half.y, z * box.half.z});
    }
    // The rendered nose extends beyond the first collision box.
    probe({0, BombBodyRadius(kind), -.5 * BombBodyLength(kind)});
    return lowest < .012;
}

template<class Ground>
bool SweepHoistedBomb(const SuspendedBombPose& from, const SuspendedBombPose& to, float yaw, ChargeKind kind,
                      const Ground& ground, HoistGroundStrike& strike) {
    Vec3 hit{};
    if (HoistedBombTouches(from, yaw, kind, ground, hit)) {
        strike = {from, hit, 0};
        return true;
    }
    const double travel = (to.origin - from.origin).Length() + 1.4 * std::abs(to.pitch - from.pitch);
    const int steps = std::clamp(static_cast<int>(std::ceil(travel / .18)), 1, 32);
    double clear = 0;
    for (int i = 1; i <= steps; ++i) {
        double contact = static_cast<double>(i) / steps;
        if (!HoistedBombTouches(InterpolateBombPose(from, to, contact), yaw, kind, ground, hit)) {
            clear = contact;
            continue;
        }
        for (int refinement = 0; refinement < 8; ++refinement) {
            const double t = (clear + contact) * .5;
            Vec3 sample{};
            if (HoistedBombTouches(InterpolateBombPose(from, to, t), yaw, kind, ground, sample)) {
                hit = sample;
                contact = t;
            } else {
                clear = t;
            }
        }
        strike = {InterpolateBombPose(from, to, clear), hit, clear};
        return true;
    }
    return false;
}

} // namespace blasting
