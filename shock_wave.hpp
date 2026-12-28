#pragma once

#include "cable.hpp"
#include "game_charges.hpp"

namespace blasting {

struct ShockWave {
    Vec3 position;
    ChargeKind kind = ChargeKind::Stock;
    int tick = -1;

    static constexpr int frontTicks = 40;
    static constexpr int lifetime = 82;

    bool Active(int now) const { return tick >= 0 && now >= tick && now - tick < lifetime; }
    bool Large() const { return kind == ChargeKind::Surplus500; }
    double Range() const { return Large() ? 23 : 11; }
    double Radius(double age) const { return .75 + Range() * age * (1.38 - .38 * age); }
    double Arrival(double distance) const {
        const double fraction = std::clamp((distance - .75) / Range(), 0.0, 1.0);
        return frontTicks * (2 * fraction / (1.38 + std::sqrt(1.38 * 1.38 - 1.52 * fraction)));
    }

    Vec3 TreeLean(int now, Vec3 root) const {
        if (!Large() || !Active(now)) return {};
        const auto offset = root - position;
        const double distance = std::hypot(offset.x, offset.z);
        if (!(distance > .1 && distance < Radius(1)) || std::abs(offset.y) > 11) return {};
        const double elapsed = now - tick - Arrival(distance);
        if (elapsed <= 0 || elapsed >= 34) return {};
        const double fade = 1 - elapsed / 34;
        const double reach = 1 - distance / Radius(1);
        const double response = .21 * reach * fade * fade * std::sin(.26 * elapsed);
        return {response * offset.x / distance, 0, response * offset.z / distance};
    }
};

struct SweptDirt {
    Vec3 offset;
    double size;
    double opacity;
    bool clod;
};

inline bool SampleSweptDirt(const ShockWave& wave, int now, unsigned index, SweptDirt& dirt) {
    if (!wave.Active(now)) return false;
    const auto seed = index * 2654435761u + 1274126177u;
    const double variation = (seed >> 22) / 1023.0;
    const double startRadius = 1.2 + wave.Range() * (.12 + .78 * variation);
    const bool clod = index % 4 == 0;
    const double age = (now - wave.tick - wave.Arrival(startRadius)) / (clod ? 18.0 : 32.0);
    if (age <= 0 || age >= 1) return false;
    const double angle = 2.399963229728653 * index;
    const double push = (wave.Large() ? 4.8 : 2.4) * (.65 + .7 * variation);
    const double radius = startRadius + push * age * (2 - age);
    const double height = .07 + (clod ? .86 : .64) * 4 * age * (1 - age) * (.65 + variation);
    const double fade = (1 - age) * (1 - age);
    dirt = {{radius * std::cos(angle), height, radius * std::sin(angle)},
            clod ? .04 + .06 * variation : .14 + .52 * age + .16 * variation,
            std::min(age * 8, 1.0) * fade, clod};
    return true;
}

} // namespace blasting
