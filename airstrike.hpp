#pragma once

#include "shock_wave.hpp"
#include "surplus.hpp"

namespace blasting {

struct AirRoute {
    static constexpr size_t maxPoints = 256;
    std::array<Vec3, maxPoints> points{};
    std::array<double, maxPoints> distance{};
    size_t count = 0;

    double Length() const { return count ? distance[count - 1] : 0; }

    void Add(Vec3 point) {
        if (count == points.size()) return;
        const double step = count ? (point - points[count - 1]).Length() : 0;
        if (count && step < 1.4) return;
        distance[count] = Length() + step;
        points[count++] = point;
    }

    Vec3 PointAt(double d) const {
        if (count < 2) return points[0];
        const auto end = distance.begin() + count;
        const auto index = std::clamp(std::upper_bound(distance.begin(), end, d) - distance.begin(),
                                      std::ptrdiff_t{1}, static_cast<std::ptrdiff_t>(count - 1));
        const double fraction = (d - distance[index - 1]) / (distance[index] - distance[index - 1]);
        return points[index - 1] + (points[index] - points[index - 1]) * fraction;
    }

    Vec3 ForwardAt(double distance) const {
        const auto heading = PointAt(distance + 5) - PointAt(distance - 5);
        const double length = heading.Length();
        if (length > .01) return heading * (1 / length);
        const auto segment = PointAt(distance + .05) - PointAt(distance);
        const double segmentLength = segment.Length();
        return segmentLength > .001 ? segment * (1 / segmentLength) : Vec3{0, 0, 1};
    }

    double DropDistance(size_t index, size_t count) const {
        return count > 1 ? Length() * index / (count - 1) : Length() * .5;
    }
};

struct AirDrop {
    Vec3 position;
    Vec3 velocity;
    int release = -1;
    int updated = -1;
    bool finished = false;

    Vec3 Nose(double length) const {
        const double speed = velocity.Length();
        return speed > .01 ? position + velocity * (length * .5 / speed) : position;
    }
    Vec3 Nose(ChargeKind kind) const { return Nose(BombBodyLength(kind)); }
};

struct Airstrike {
    static constexpr int maxDrops = 16;
    static constexpr int ticksPerSecond = 60;
    static constexpr int inboundTicks = 45 * ticksPerSecond;
    static constexpr int crossingTicks = 14 * ticksPerSecond;
    static constexpr int exitTicks = 7 * ticksPerSecond;
    static constexpr int dropTimeoutTicks = 12 * ticksPerSecond;
    static constexpr double flightHeight = 94;

    AirRoute route;
    std::array<AirDrop, maxDrops> drops{};
    ChargeKind kind = ChargeKind::Surplus100;
    size_t count = 0;
    int start = -1;
    double altitude = 0;
    double speed = .30;

    bool Active() const { return start >= 0; }
    double Distance(int now) const { return (now - start - inboundTicks) * speed; }
    int ReleaseTick(double distance) const { return start + inboundTicks + static_cast<int>(std::ceil(distance / speed)); }
    Vec3 Plane(int now) const {
        auto point = route.PointAt(Distance(now));
        point.y = altitude;
        return point;
    }
    Vec3 Forward(int now) const { return route.ForwardAt(Distance(now)); }
};

inline void StepAirDrop(AirDrop& drop, double scale = 1, double timeScale = 1) {
    const double dt = timeScale / Airstrike::ticksPerSecond;
    constexpr double gravity = 9.81;
    const double drag = timeScale == 1 ? .985 : std::pow(.985, timeScale);
    const Vec3 next{drop.velocity.x * drag, drop.velocity.y - gravity * dt * scale, drop.velocity.z * drag};
    drop.position = drop.position + (drop.velocity + next) * (.5 * dt);
    drop.velocity = next;
    ++drop.updated;
}

template<class Ground>
bool SweepAirTerrain(Vec3 from, Vec3 to, const Ground& ground, Vec3& hit, double& fraction, int maxSteps = 24) {
    const auto delta = to - from;
    const int steps = std::clamp(static_cast<int>(std::ceil(std::hypot(delta.x, delta.z) / .18)), 1, maxSteps);
    const auto touching = [&](double t) {
        const auto point = from + delta * t;
        double floor = 0;
        if (!ground(point.x, point.z, floor) || point.y > floor) return false;
        hit = {point.x, floor, point.z};
        return true;
    };
    if (touching(0)) {
        fraction = 0;
        return true;
    }
    for (int i = 1; i <= steps; ++i) {
        double contact = static_cast<double>(i) / steps;
        if (!touching(contact)) continue;
        double lastClear = static_cast<double>(i - 1) / steps;
        for (int pass = 0; pass < 8; ++pass) {
            const double middle = (contact + lastClear) * .5;
            if (touching(middle)) contact = middle;
            else lastClear = middle;
        }
        fraction = contact;
        return true;
    }
    return false;
}

template<class Ground>
bool PlanAirstrike(Airstrike& strike, const AirRoute& route, ChargeKind kind, size_t count, int now,
                   const Ground& ground) {
    if (route.Length() < 5 || !count || count > Airstrike::maxDrops) return false;
    Airstrike plan;
    plan.route = route;
    plan.kind = kind;
    plan.count = count;
    plan.start = now;
    plan.speed = std::max(plan.speed, route.Length() / Airstrike::crossingTicks);
    plan.altitude = -10000;
    for (size_t i = 0; i < route.count; ++i) {
        double height = 0;
        if (!ground(route.points[i].x, route.points[i].z, height)) return false;
        plan.altitude = std::max(plan.altitude, height + Airstrike::flightHeight);
    }
    for (size_t i = 0; i < count; ++i) {
        const double distance = route.DropDistance(i, count);
        auto point = route.PointAt(distance);
        if (!ground(point.x, point.z, point.y)) return false;
        point.y = plan.altitude - 1;
        auto velocity = route.ForwardAt(distance) * std::min(26.0, plan.speed * Airstrike::ticksPerSecond);
        velocity.y = -1.2;
        const int release = plan.ReleaseTick(distance);
        plan.drops[i] = {point, velocity, release, release};
    }
    strike = plan;
    return true;
}

} // namespace blasting
