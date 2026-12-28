#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <windows.h>

namespace blasting {

enum class ChargeKind { Stock, Surplus100, Surplus500 };

struct ChargeId {
    uint64_t key{};
    int serial{};
    bool operator==(const ChargeId&) const = default;
};

struct Charge {
    ChargeId id;
    std::array<double, 3> pos;
    uintptr_t record;
    ChargeKind kind = ChargeKind::Stock;
    float heading = 0;
};

struct SiteCharges {
    static constexpr size_t stockLimit = 48;
    static constexpr size_t surplusLimit = 16;
    static constexpr size_t limit = stockLimit + surplusLimit;
    std::array<Charge, limit> charges{};
    size_t count = 0;
    int tick = 0;
    int owner = 0;
};

namespace native {

// Steam public build 8bc760ee0dcf. The hole array stores its length beside its pointer.
constexpr uintptr_t holesBegin = 0x9e8;
constexpr uintptr_t holesCount = 0x9f0;
constexpr uintptr_t holeSize = 0xa0;
constexpr uintptr_t loaded = 0x34;
constexpr uintptr_t serial = 0x38;
constexpr uintptr_t key = 0x40;
constexpr uintptr_t owner = 0x48;
constexpr uintptr_t fireTick = 0x84;
constexpr uintptr_t localOwner = 0x15c14;
constexpr uintptr_t inSession = 0x163b8;
constexpr uintptr_t siteTick = 0x174bc;

template<class T>
T Read(uintptr_t address) {
    T value{};
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof value);
    return value;
}

inline bool Matches(uint8_t* base) {
    constexpr uint8_t scan[] = {0x48, 0x8b, 0x8b, 0xf0, 0x09, 0, 0, 0x48, 0x85, 0xc9};
    constexpr uint8_t due[] = {0x8b, 0x82, 0x84, 0, 0, 0, 0x85, 0xc0, 0x0f, 0x88, 0x6f, 0x0b, 0, 0,
                               0x3b, 0x83, 0xbc, 0x74, 0x01, 0};
    __try {
        return base && std::memcmp(base + 0xda12c0, scan, sizeof scan) == 0
            && std::memcmp(base + 0xda1303, due, sizeof due) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool Unfired(uintptr_t record, int player) {
    return Read<uint8_t>(record + loaded) == 1 && Read<int>(record + owner) == player
        && Read<int>(record + fireTick) < 0;
}

inline bool SinglePlayer(uintptr_t site) {
    __try {
        return site && Read<uint8_t>(site + inSession) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool Snapshot(uintptr_t site, SiteCharges& out) {
    __try {
        out.count = 0;
        out.tick = Read<int>(site + siteTick);
        out.owner = Read<int>(site + localOwner);
        const auto begin = Read<uintptr_t>(site + holesBegin);
        const auto count = Read<size_t>(site + holesCount);
        if (out.tick < 0 || out.owner < 0 || (count && !begin) || count > 100000) return false;
        const auto end = begin + count * holeSize;
        for (auto record = begin; record < end && out.count < out.stockLimit; record += holeSize) {
            if (!Unfired(record, out.owner)) continue;
            Charge entry{};
            entry.id = {Read<uint64_t>(record + key), Read<int>(record + serial)};
            entry.pos = Read<std::array<double, 3>>(record);
            if (!entry.id.key || !std::isfinite(entry.pos[0]) || !std::isfinite(entry.pos[1])
                || !std::isfinite(entry.pos[2])) return false;
            entry.record = record;
            out.charges[out.count++] = entry;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool Queue(uintptr_t site, const SiteCharges& snapshot, const Charge* const* targets, size_t count) {
    __try {
        const auto tick = Read<int>(site + siteTick);
        if (tick != snapshot.tick || tick == std::numeric_limits<int>::max()) return false;
        for (size_t i = 0; i < count; ++i) {
            const auto& target = *targets[i];
            if (!Unfired(target.record, snapshot.owner) || Read<uint64_t>(target.record + key) != target.id.key
                || Read<int>(target.record + serial) != target.id.serial) return false;
        }
        for (size_t i = 0; i < count; ++i) {
            // The game's own rock simulation consumes this absolute site tick.
            *reinterpret_cast<int*>(targets[i]->record + fireTick) = tick;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace native
} // namespace blasting
