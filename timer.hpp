#pragma once

#include "game_charges.hpp"
#include <algorithm>

namespace blasting {

enum class Box { Plunger, Digital };
enum class Wire { Amber, Cyan, Violet, Green, Blue, White };

struct Line {
    const char* label;
    Wire wire;
    bool connected;
    int delayTenths;
};

struct Assignment {
    ChargeId id{};
    int row = -1;
    uint64_t order = 0;
};

enum class Outcome { Idle, Running, Complete, Canceled, Unavailable };

class Timer {
public:
    static constexpr int maxDelayTenths = 100;
    static constexpr int ticksPerSecond = 60;
    static constexpr size_t lineCount = 6;

    Box box = Box::Plunger;
    std::array<Line, lineCount> lines{{
        {"Top", Wire::Amber, false, 0},
        {"Middle", Wire::Cyan, false, 10},
        {"Bottom", Wire::Violet, false, 20},
        {"Row 4", Wire::Green, false, 30},
        {"Row 5", Wire::Blue, false, 40},
        {"Row 6", Wire::White, false, 50},
    }};
    bool requested = false;
    bool armed = false;
    Outcome outcome = Outcome::Idle;
    std::array<bool, lineCount> pending{};
    std::array<int, lineCount> sent{};
    int elapsedTicks = 0;

    int DelayTicks(size_t row) const {
        if (box == Box::Plunger) return 0;
        return (ticksPerSecond / 10) * std::clamp(lines[row].delayTenths, 0, maxDelayTenths);
    }

    void SetWire(size_t row, Wire color) {
        for (auto& line : lines) {
            if (line.wire == color) {
                line.wire = lines[row].wire;
                break;
            }
        }
        lines[row].wire = color;
        Clear();
    }

    int Row(ChargeId id) const {
        for (const auto& entry : assignments_) {
            if (entry.row >= 0 && entry.id == id) return entry.row;
        }
        return -1;
    }

    uint64_t Order(ChargeId id) const {
        for (const auto& entry : assignments_) {
            if (entry.row >= 0 && entry.id == id) return entry.order;
        }
        return 0;
    }

    uint64_t NextConnectionOrder() { return ++lastOrder_; }

    void DisconnectAfter(int row, uint64_t order) {
        for (auto& assignment : assignments_) {
            if (assignment.row == row && assignment.order > order) assignment = {};
        }
        lines[row].connected = false;
        Clear();
    }

    bool MoveLooseLead(int from, int to) {
        if (from < 0 || to < 0 || from == to || from >= static_cast<int>(lineCount)
            || to >= static_cast<int>(lineCount) || Busy() || lines[from].connected || lines[to].connected
            || std::any_of(assignments_.begin(), assignments_.end(), [to](const auto& link) { return link.row == to; }))
            return false;
        for (auto& link : assignments_) if (link.row == from) link.row = to;
        Clear();
        return true;
    }

    void Assign(ChargeId id, int row) {
        if (row < -1 || row >= static_cast<int>(lineCount)) return;
        Assignment* empty = nullptr;
        for (auto& entry : assignments_) {
            if (entry.row < 0) {
                if (!empty) empty = &entry;
            } else if (entry.id == id) {
                if (entry.row != row && row >= 0) entry.order = NextConnectionOrder();
                entry.row = row;
                Clear();
                return;
            }
        }
        if (empty && row >= 0) *empty = {id, row, NextConnectionOrder()};
        Clear();
    }

    void Prune(const SiteCharges& site) {
        for (auto& entry : assignments_) {
            if (entry.row < 0) continue;
            const auto end = site.charges.begin() + site.count;
            if (std::none_of(site.charges.begin(), end, [&entry](const Charge& charge) {
                return charge.id == entry.id;
            })) {
                if (lines[entry.row].connected && outcome != Outcome::Running) armed = false;
                entry = {};
            }
        }
    }

    std::array<int, lineCount> Counts(const SiteCharges& site) const {
        std::array<int, lineCount> result{};
        for (size_t i = 0; i < site.count; ++i) {
            const int row = Row(site.charges[i].id);
            if (row >= 0) ++result[row];
        }
        return result;
    }

    bool CanStart(const SiteCharges& site) const {
        const auto counts = Counts(site);
        for (size_t row = 0; row < lineCount; ++row) {
            if (lines[row].connected && counts[row]) return true;
        }
        return false;
    }

    void Start(const SiteCharges& site) {
        Clear();
        startTick_ = site.tick;
        const auto counts = Counts(site);
        for (size_t row = 0; row < lineCount; ++row) {
            pending[row] = lines[row].connected && counts[row] != 0;
            if (pending[row]) outcome = Outcome::Running;
        }
    }

    bool Update(int tick) {
        if (outcome != Outcome::Running) return false;
        if (tick < startTick_) {
            Stop(Outcome::Unavailable);
            return false;
        }
        elapsedTicks = tick - startTick_;
        return true;
    }

    void Stop(Outcome reason) {
        requested = false;
        armed = false;
        pending.fill(false);
        outcome = reason;
    }

    void Clear() {
        Stop(Outcome::Idle);
        sent.fill(0);
        elapsedTicks = 0;
    }

    bool Busy() const { return requested || outcome == Outcome::Running; }

private:
    std::array<Assignment, SiteCharges::limit> assignments_{};
    uint64_t lastOrder_ = 0;
    int startTick_ = 0;
};

} // namespace blasting
