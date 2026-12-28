#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace blasting {

struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vec3 operator-(Vec3 v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    double Length() const { return std::sqrt(x * x + y * y + z * z); }
    static Vec3 From(const std::array<double, 3>& p) { return {p[0], p[1], p[2]}; }
};

struct CableSpan {
    static constexpr size_t maxNodes = 40;
    static constexpr double clearance = 0.075;
    struct Node {
        Vec3 position, previous;
        double floor = 0;
        double sampleX = 0, sampleZ = 0;
        bool sampled = false;
    };
    std::array<Node, maxNodes> nodes{};
    size_t count = 0;
    double length = 0;

    template<class GroundHeight>
    void Step(Vec3 a, Vec3 b, bool payingOut, int tick, const GroundHeight& ground) {
        const double distance = (b - a).Length();
        if (distance < 0.04) {
            count = 0;
            return;
        }
        const auto resolution = static_cast<size_t>(std::clamp(std::ceil(distance / 0.55) + 1, 9.0,
                                                               static_cast<double>(maxNodes)));
        const double slack = std::clamp(distance * 0.12, 0.10, 2.0);
        if (!count || (a - nodes[0].position).Length() + (b - nodes[count - 1].position).Length() > 8.0) {
            count = resolution;
            length = distance + slack;
            for (size_t i = 0; i < count; ++i) {
                const double t = static_cast<double>(i) / (count - 1);
                const Vec3 position = a + (b - a) * t;
                nodes[i] = {position, position};
            }
        } else if (resolution >= count + 4) {
            const auto old = nodes;
            const size_t oldCount = count;
            count = resolution;
            for (size_t i = 0; i < count; ++i) {
                const double at = static_cast<double>(i * (oldCount - 1)) / (count - 1);
                const size_t left = std::min(static_cast<size_t>(at), oldCount - 2);
                const double t = at - left;
                nodes[i] = {
                    old[left].position + (old[left + 1].position - old[left].position) * t,
                    old[left].previous + (old[left + 1].previous - old[left].previous) * t,
                };
            }
        }
        const double wanted = distance + slack;
        if (payingOut) {
            // Feed wire when walking away. Recover a little slack when returning.
            length = std::max(distance, length + std::clamp(wanted - length, -0.08, 0.40));
        } else {
            length = std::max(distance + 0.015, length);
        }
        nodes.front().position = a;
        nodes[count - 1].position = b;
        constexpr double dt = 1.0 / 60.0;
        for (size_t i = 1; i + 1 < count; ++i) {
            auto& node = nodes[i];
            const Vec3 velocity = (node.position - node.previous) * 0.94;
            node.previous = node.position;
            node.position = node.position + velocity + Vec3{0, -9.8 * dt * dt, 0};
            if (!node.sampled || ((tick + static_cast<int>(i)) & 7) == 0
                || std::abs(node.position.x - node.sampleX) + std::abs(node.position.z - node.sampleZ) > 0.35) {
                double floor = 0;
                node.sampled = ground(node.position.x, node.position.z, floor);
                node.floor = floor + clearance;
                node.sampleX = node.position.x;
                node.sampleZ = node.position.z;
            }
        }
        const double link = length / static_cast<double>(count - 1);
        for (int pass = 0; pass < 7; ++pass) {
            for (size_t j = 0; j + 1 < count; ++j) {
                const size_t i = (pass & 1) ? count - 2 - j : j;
                auto& left = nodes[i].position;
                auto& right = nodes[i + 1].position;
                const Vec3 offset = right - left;
                const double span = offset.Length();
                if (span < 1e-7) continue;
                const Vec3 correction = offset * ((span - link) / span);
                if (i == 0) right = right - correction;
                else if (i + 2 == count) left = left + correction;
                else {
                    left = left + correction * 0.5;
                    right = right - correction * 0.5;
                }
            }
            for (size_t i = 1; i + 1 < count; ++i) {
                auto& node = nodes[i];
                if (!node.sampled || node.position.y >= node.floor) continue;
                node.position.y = node.floor;
                // No downward stored velocity after contact. A ground lead drags.
                node.previous.y = node.floor;
                node.previous.x += (node.position.x - node.previous.x) * 0.48;
                node.previous.z += (node.position.z - node.previous.z) * 0.48;
            }
        }
        for (size_t i = 1; i + 1 < count; ++i) {
            auto& node = nodes[i];
            // The length constraints can move nodes sideways onto a higher cell.
            if (!node.sampled || std::abs(node.position.x - node.sampleX)
                + std::abs(node.position.z - node.sampleZ) > 0.045) {
                double floor = 0;
                node.sampled = ground(node.position.x, node.position.z, floor);
                node.floor = floor + clearance;
                node.sampleX = node.position.x;
                node.sampleZ = node.position.z;
            }
            if (node.sampled && node.position.y < node.floor) {
                node.position.y = node.previous.y = node.floor;
            }
        }
    }
};

struct SurfaceCable {
    static constexpr size_t maxPoints = 1537;
    struct Point {
        Vec3 position;
        bool inBounds = false;
    };
    std::array<Point, maxPoints> points{};
    size_t count = 0;

    template<class GroundHeight>
    void Trace(const CableSpan& cable, double cellSize, const GroundHeight& ground) {
        count = 0;
        if (cable.count < 2) return;
        if (!(cellSize > 0)) {
            for (size_t i = 0; i < cable.count; ++i) points[count++] = {cable.nodes[i].position, false};
            return;
        }
        double previousFloor = 0;
        auto add = [&](Vec3 p) {
            double floor = 0;
            const bool valid = ground(p.x, p.z, floor);
            if (valid) p.y = std::max(p.y, floor + CableSpan::clearance);
            if (valid && count && points[count - 1].inBounds) {
                auto& before = points[count - 1].position;
                const Vec3 midpoint = (before + p) * 0.5;
                double middleFloor = 0;
                if (ground(midpoint.x, midpoint.z, middleFloor)) {
                    // Inside one grid square, bilinear terrain along a straight
                    // cable is quadratic. Its deviation from the chord peaks at midspan.
                    const double lift = std::max(0.0, middleFloor - (previousFloor + floor) * 0.5);
                    before.y = std::max(before.y, previousFloor + lift + CableSpan::clearance);
                    p.y = std::max(p.y, floor + lift + CableSpan::clearance);
                }
            }
            previousFloor = floor;
            points[count++] = {p, valid};
        };
        add(cable.nodes.front().position);
        for (size_t i = 1; i < cable.count; ++i) {
            const Vec3 begin = cable.nodes[i - 1].position;
            const Vec3 delta = cable.nodes[i].position - begin;
            auto nextGridLine = [&](double start, double change) {
                if (std::abs(change) < 1e-9) return 1.0;
                const double cell = start / cellSize - 0.5;
                const double boundary = change > 0 ? std::floor(cell + 1e-8) + 1
                                                   : std::ceil(cell - 1e-8) - 1;
                return ((boundary + 0.5) * cellSize - start) / change;
            };
            double nextX = nextGridLine(begin.x, delta.x);
            double nextZ = nextGridLine(begin.z, delta.z);
            const double stepX = delta.x == 0 ? 1 : cellSize / std::abs(delta.x);
            const double stepZ = delta.z == 0 ? 1 : cellSize / std::abs(delta.z);
            const size_t remaining = maxPoints - count - (cable.count - i);
            for (size_t j = 0; j < remaining; ++j) {
                const double t = std::min(nextX, nextZ);
                if (t >= 1.0 - 1e-8) break;
                add(begin + delta * t);
                if (nextX <= t + 1e-8) nextX += stepX;
                if (nextZ <= t + 1e-8) nextZ += stepZ;
            }
            add(cable.nodes[i].position);
        }
    }
};

template<class GroundHeight>
bool CableTerrainVisible(Vec3 eye, Vec3 point, double cellSize, const GroundHeight& ground) {
    if (!(cellSize > 0)) return true;
    double cameraFloor = 0;
    if (ground(eye.x, eye.z, cameraFloor)) {
        // Dirt Town can briefly put the camera under the interpolated soil skin.
        // A sample at the eye must not reject every point on every lead.
        if (cameraFloor - eye.y > .45) return false;
        eye.y = std::max(eye.y, cameraFloor + 0.085);
    }
    const Vec3 ray = eye - point;
    const double run = std::max(std::abs(ray.x), std::abs(ray.z));
    // Sample from the cable toward the camera so a ridge can reject the ray early.
    // Half-cell spacing avoids stepping over a single raised terrain cell.
    const int steps = static_cast<int>(std::clamp(std::ceil(run / (0.5 * cellSize)), 1.0, 1024.0));
    for (int i = 0; i <= steps; ++i) {
        const Vec3 probe = point + ray * (static_cast<double>(i) / steps);
        double height = 0;
        if (ground(probe.x, probe.z, height) && height > probe.y + 0.012) return false;
    }
    return true;
}

struct ClipPoint {
    double x, y, w;
};

inline bool CableOccludedByBox(Vec3 eye, Vec3 point, Vec3 low, Vec3 high) {
    const auto delta = point - eye;
    const double length = delta.Length();
    if (length < .09) return false;
    double entry = .045 / length, exit = 1 - .04 / length;
    const double starts[]{eye.x, eye.y, eye.z}, steps[]{delta.x, delta.y, delta.z};
    const double lows[]{low.x, low.y, low.z}, highs[]{high.x, high.y, high.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(steps[axis]) < 1e-9) {
            if (starts[axis] < lows[axis] || starts[axis] > highs[axis]) return false;
            continue;
        }
        const auto a = (lows[axis] - starts[axis]) / steps[axis];
        const auto b = (highs[axis] - starts[axis]) / steps[axis];
        entry = std::max(entry, std::min(a, b));
        exit = std::min(exit, std::max(a, b));
        if (exit < entry) return false;
    }
    return true;
}

inline ClipPoint Transform(const std::array<float, 16>& matrix, Vec3 p) {
    auto component = [&](size_t i) {
        return matrix[i] * p.x + matrix[i + 4] * p.y + matrix[i + 8] * p.z + matrix[i + 12];
    };
    return {component(0), component(1), component(3)};
}

inline bool ClipCable(ClipPoint& a, ClipPoint& b) {
    const auto planes = [](ClipPoint p) {
        return std::array{p.w - 0.09, p.w + p.x, p.w - p.x, p.w + p.y, p.w - p.y};
    };
    const auto left = planes(a);
    const auto right = planes(b);
    double start = 0, end = 1;
    for (size_t i = 0; i < left.size(); ++i) {
        if (left[i] < 0 && right[i] < 0) return false;
        if (left[i] < 0) start = std::max(start, left[i] / (left[i] - right[i]));
        if (right[i] < 0) end = std::min(end, left[i] / (left[i] - right[i]));
    }
    if (start > end) return false;
    const auto lerp = [&](double t) {
        return ClipPoint{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t};
    };
    const auto last = lerp(end);
    a = lerp(start);
    b = last;
    return true;
}

} // namespace blasting
