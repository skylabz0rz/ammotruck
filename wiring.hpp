#pragma once

#include "timer.hpp"

namespace blasting {

struct Wiring {
    static constexpr double reachSquared = 2.5 * 2.5;

    std::array<double, 3> boxPosition{};
    bool boxPlaced = false;
    int lead = -1;

    static double DistanceSquared(const std::array<double, 3>& from, const double (&to)[3]) {
        double result = 0;
        for (size_t axis = 0; axis < from.size(); ++axis) {
            const double d = from[axis] - to[axis];
            result += d * d;
        }
        return result;
    }

    bool AtBox(const double (&player)[3]) const {
        return boxPlaced && DistanceSquared(boxPosition, player) <= reachSquared;
    }

    void SetBox(const double (&player)[3]) {
        boxPosition = {player[0], player[1], player[2]};
        boxPlaced = true;
    }

    void PickUpBox(Timer& timer) {
        boxPlaced = false;
        lead = -1;
        for (auto& line : timer.lines) line.connected = false;
        timer.Clear();
    }

    void TakeLead(Timer& timer, size_t row) {
        lead = static_cast<int>(row);
        timer.lines[row].connected = false;
        timer.Clear();
    }

    void PlugLead(Timer& timer, size_t row) {
        timer.lines[row].connected = true;
        if (lead == static_cast<int>(row)) lead = -1;
        timer.Clear();
    }

    const Charge* Nearby(const SiteCharges& charges, const double (&player)[3]) const {
        const Charge* nearest = nullptr;
        double range = reachSquared;
        for (size_t i = 0; i < charges.count; ++i) {
            const auto& charge = charges.charges[i];
            const double distance = DistanceSquared(charge.pos, player);
            if (distance <= range) {
                nearest = &charge;
                range = distance;
            }
        }
        return nearest;
    }
};

} // namespace blasting
