#pragma once

#include "surplus.hpp"

namespace blasting {

enum class GearKind { None, Box, Bomb, Spool, Round };

struct Gear {
    GearKind kind = GearKind::None;
    size_t index = 0;
    bool operator==(const Gear&) const = default;
};

struct SceneGear {
    char name[48]{};
    size_t index = 0;
    Vec3 origin;
    Vec3 up{0, 1, 0};
    Vec3 front{0, 0, 1};
    Vec3 right{1, 0, 0};

    Vec3 Point(Vec3 local) const { return origin + right * local.x + up * local.y + front * local.z; }
};

inline constexpr Vec3 truckConsoleAnchor{1.274, 1.805, -2.76};

inline Vec3 TruckConsoleSocket(size_t row) {
    return {1.283, 1.535 + static_cast<double>(row) * .027, truckConsoleAnchor.z};
}

inline Vec3 BombNose(const SceneGear& object, ChargeKind kind) {
    return object.Point({0, BombBodyRadius(kind), -.5 * BombBodyLength(kind)});
}

struct Spool {
    uint64_t id = 0;
    std::array<double, 3> pos{};
    int row = -1;
    uint64_t order = 0;
    SceneGear object;
    int boxSlot = -1;
};

struct BombMotion {
    bool underVehicle = false;
    int dropTick = -1;
    double releaseY = 0;
    SceneGear object;
};

inline double GearRadius(GearKind kind, ChargeKind bomb = ChargeKind::Stock) {
    if (kind == GearKind::Bomb) return std::hypot(BombBodyRadius(bomb), BombBodyLength(bomb) * 0.61);
    return kind == GearKind::Box ? 0.40 : 0.29;
}

inline bool GearSpace(Vec3 left, Vec3 right, double clearance) {
    const auto delta = left - right;
    return std::abs(delta.y) >= 1.4 || delta.x * delta.x + delta.z * delta.z >= clearance * clearance;
}

inline Vec3 InPlayerFrame(Vec3 player, double yaw, double forward, double side, double height = 0) {
    return player + Vec3{forward * std::sin(yaw) + side * std::cos(yaw), height,
                         -forward * std::cos(yaw) + side * std::sin(yaw)};
}

inline double UnloadEase(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

inline constexpr double hoistHomePayout = .30;
inline constexpr double hoistMaxPayout = 10.8;
inline constexpr double hoistMaxTravel = 5.25;

inline Vec3 TruckHoistLoad(const SceneGear& truck, double travel, double payout, double height) {
    return truck.Point({0, 2.48 - payout - height, -1.52 - travel});
}

struct HoistPose {
    double opening = 0;
    double travel = 0;
    double payout = hoistHomePayout;
};

inline constexpr int hoistOpenTicks = 40;
inline constexpr int hoistExtendTick = 118;
inline constexpr int hoistReleaseTick = 195;
inline constexpr int hoistRaisedTick = 252;
inline constexpr int hoistHomeTick = 322;
inline constexpr int hoistDoneTick = 366;

inline int ExtraHoistTicks(double payout) {
    return static_cast<int>(std::max(0.0, payout - 3.6) * 18);
}

inline HoistPose TruckHoistPose(int tick, double travel, double payout) {
    const int extra = ExtraHoistTicks(payout);
    const auto fraction = [tick](int first, int last) {
        return UnloadEase(static_cast<double>(tick - first) / (last - first));
    };
    return {fraction(0, hoistOpenTicks) * (1 - fraction(hoistHomeTick + 2 * extra, hoistDoneTick + 2 * extra)),
            travel * fraction(hoistOpenTicks, hoistExtendTick)
                * (1 - fraction(hoistRaisedTick + 2 * extra, hoistHomeTick + 2 * extra)),
            hoistHomePayout + (payout - hoistHomePayout) * fraction(hoistExtendTick, hoistReleaseTick + extra)
                * (1 - fraction(hoistReleaseTick + extra, hoistRaisedTick + 2 * extra))};
}

inline Vec3 CarryPosition(Vec3 player, double yaw, GearKind kind, ChargeKind bomb = ChargeKind::Stock) {
    if (kind == GearKind::Spool) return InPlayerFrame(player, yaw, 0.53, 0, 0.91);
    if (kind == GearKind::Box) return InPlayerFrame(player, yaw, 0.57, 0, 0.78);
    if (kind == GearKind::Round) return InPlayerFrame(player, yaw, 0.50, 0, 0.83);
    const double base = kind == GearKind::Bomb ? 1.0 - BombBodyRadius(bomb) : 0.85;
    return InPlayerFrame(player, yaw, kind == GearKind::Bomb ? 0.51 : 0.44, 0, base);
}

inline Vec3 SpoolHandGrip(bool left) {
    return {left ? -0.145 : 0.145, 0.035, 0.115};
}

struct HandGrip { Vec3 point, normal; };

inline HandGrip BombHandGrip(ChargeKind kind, bool left) {
    const double radius = BombBodyRadius(kind);
    const double length = BombBodyLength(kind);
    // Two sections on the generated casing, clear of its tapered nose and fins.
    const double ringRadius = (left ? 0.95 : 0.99) * radius;
    constexpr double side = -0.24;
    const double underside = -std::sqrt(1 - side * side);
    return {{side * ringRadius, radius + underside * ringRadius, (left ? -0.265 : 0.19) * length},
            {0, 1, 0}};
}

inline bool VehicleCrossed(Vec3 from, Vec3 to, Vec3 point, double radius) {
    const Vec3 travel = to - from;
    const Vec3 offset = point - from;
    const double span = travel.x * travel.x + travel.z * travel.z;
    const double t = span > 0 ? std::clamp((offset.x * travel.x + offset.z * travel.z) / span, 0.0, 1.0) : 0.0;
    const Vec3 distance = point - (from + travel * t);
    return std::abs(distance.y) < 2.2 && distance.x * distance.x + distance.z * distance.z < radius * radius;
}

namespace native {

// Format-2 attachment and machine layout on Steam public 8bc760ee0dcf.
constexpr uintptr_t machinesStart = 0x15760;
constexpr uintptr_t controlledIndex = 0x15b5c;
constexpr uintptr_t firstWalker = 0x15690;
constexpr uintptr_t spawnGearFn = 0x10af850;
constexpr uintptr_t transformGearFn = 0xfa56b0;
constexpr uintptr_t removeGearFn = 0x10b6440;
constexpr uintptr_t nativePropOriginFn = 0x1bd04b0;
constexpr uintptr_t setBodySensorFn = 0x1706080;

inline bool SceneGearMatches(const uint8_t* image) {
    constexpr uint8_t entry[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x55, 0x57, 0x56, 0x53};
    constexpr uint8_t propOrigin[]{0x48, 0x89, 0xc8, 0x48, 0x89, 0xd1, 0x48, 0x8b, 0x92, 0x70, 0x1d, 0, 0};
    constexpr uint8_t sensorEntry[]{0x53, 0x48, 0x83, 0xec, 0x40, 0x8b, 0x02, 0x83, 0xf8, 0xff};
    constexpr uint8_t sensorFlag[]{0xf0, 0x80, 0x8a, 0x89, 0, 0, 0, 1};
    __try {
        return std::memcmp(image + spawnGearFn, entry, sizeof entry) == 0
            && std::memcmp(image + transformGearFn, entry, sizeof entry) == 0
            && std::memcmp(image + removeGearFn, entry, sizeof entry) == 0
            && std::memcmp(image + nativePropOriginFn, propOrigin, sizeof propOrigin) == 0
            && std::memcmp(image + setBodySensorFn, sensorEntry, sizeof sensorEntry) == 0
            && std::memcmp(image + 0x1706167, sensorFlag, sizeof sensorFlag) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline size_t MachineCount(uintptr_t site) {
    const auto begin = Read<uintptr_t>(site + machinesStart);
    const auto count = Read<size_t>(site + machinesStart + 8);
    return begin && count <= 4096 ? count : 0;
}

inline uintptr_t MachineAt(uintptr_t site, size_t i) {
    return Read<uintptr_t>(Read<uintptr_t>(site + machinesStart) + i * 8);
}

inline uintptr_t LocalWalker(uintptr_t site) {
    const int64_t index = Read<int64_t>(site + firstWalker) + Read<int>(site + localOwner);
    return index >= 0 && static_cast<uint64_t>(index) < MachineCount(site) ? MachineAt(site, index) : 0;
}

inline float WalkerHeading(uintptr_t site) {
    __try {
        const auto walker = LocalWalker(site);
        if (walker) {
            const float yaw = Read<float>(walker + 0x1190);
            // The walker's zero faces +Z. The field camera's zero faces -Z.
            if (std::isfinite(yaw)) return yaw + 3.14159265358979323846f;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return CameraYaw(site);
}

inline float EquipmentCarryHeading(uintptr_t site) {
    __try {
        const auto walker = LocalWalker(site);
        if (walker) {
            const float yaw = Read<float>(walker + 0x1190);
            if (std::isfinite(yaw)) return 3.14159265358979323846f - yaw;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return CameraYaw(site);
}

inline uintptr_t GearRoot(const MLApi& api, uintptr_t machine) {
    if (!machine) return 0;
    const auto table = Read<uintptr_t>(machine);
    if (Read<uintptr_t>(table + 0x178) != reinterpret_cast<uintptr_t>(api.game + nativePropOriginFn)) return 0;
    const auto spec = Read<uintptr_t>(machine + 0x1d70);
    const int root = Read<uint8_t>(spec + 0x510) ? Read<int>(spec + 0x400) : 0;
    const auto bodies = Read<uintptr_t>(machine + 0x1d80);
    return bodies && root >= 0 && root <= 32 ? bodies + root * 0x100 : 0;
}

inline bool GearPose(const MLApi& api, uintptr_t site, size_t index, SceneGear& out) {
    // The native format-2 attachment's origin getter selects the root body
    // and reads the translation from the same frame used for its mesh.
    const auto pose = GearRoot(api, MachineAt(site, index));
    if (!pose) return false;
    const auto p = Read<std::array<double, 4>>(pose + 0x60);
    if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
    out.origin = {p[0], p[1], p[2]};
    out.index = index;
    const auto right = Read<std::array<float, 4>>(pose + 0x20);
    const auto up = Read<std::array<float, 4>>(pose + 0x30);
    const auto front = Read<std::array<float, 4>>(pose + 0x40);
    out.right = {right[0], right[1], right[2]};
    out.up = {up[0], up[1], up[2]};
    out.front = {front[0], front[1], front[2]};
    return true;
}

inline bool UpdateSceneGear(const MLApi& api, uintptr_t site, SceneGear& item) {
    if (!item.name[0]) return false;
    __try {
        const size_t count = MachineCount(site);
        char name[sizeof item.name]{};
        if (item.index < count && api.MachineName(MachineAt(site, item.index), name, sizeof name)
            && std::strcmp(name, item.name) == 0) return GearPose(api, site, item.index, item);
        for (size_t i = 0; i < count; ++i) {
            if (api.MachineName(MachineAt(site, i), name, sizeof name) && std::strcmp(name, item.name) == 0)
                return GearPose(api, site, i, item);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}

inline bool PlaceSceneGear(const MLApi& api, uintptr_t site, SceneGear& object, Vec3 point, float yaw) {
    __try {
        if (!UpdateSceneGear(api, site, object)) return false;
        alignas(32) const double p[4]{point.x, point.y, point.z, point.z};
        using Place = void (*)(uintptr_t, size_t, const double*, float, void*);
        reinterpret_cast<Place>(api.game + transformGearFn)(site, object.index, p, yaw, nullptr);
        return UpdateSceneGear(api, site, object);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool SetGearSensor(const MLApi& api, uintptr_t site, SceneGear& object, bool sensor) {
    __try {
        if (!UpdateSceneGear(api, site, object)) return false;
        const auto root = GearRoot(api, MachineAt(site, object.index));
        if (!root) return false;
        const uint32_t bodyId = Read<uint32_t>(root);
        const auto physics = Read<uintptr_t>(site + 0x4a68);
        const auto world = Read<uintptr_t>(physics + 0x38);
        if (bodyId == UINT32_MAX || !world) return false;
        const auto lock = Read<uintptr_t>(world + 0xf8);
        const auto manager = Read<uintptr_t>(lock + 8);
        const size_t index = bodyId & 0x7fffff;
        if (index >= Read<size_t>(manager)) return false;
        const auto body = Read<uintptr_t>(Read<uintptr_t>(manager + 0x10) + index * sizeof uintptr_t);
        if (!body || (body & 1) || Read<uint32_t>(body + 0x80) != bodyId) return false;
        using SetSensor = void (*)(uintptr_t, const uint32_t*, bool);
        reinterpret_cast<SetSensor>(api.game + setBodySensorFn)(world + 0xf8, &bodyId, sensor);
        return ((Read<uint8_t>(body + 0x89) & 1) != 0) == sensor;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline void PoseCarryArms(uintptr_t walker, Vec3 center, Vec3 left, Vec3 right,
                         Vec3 leftNormal = {0, 1, 0}, Vec3 rightNormal = {0, 1, 0}) {
    __try {
        if (!walker) return;
        const double leftTarget[]{left.x, left.y, left.z, left.z};
        const double rightTarget[]{right.x, right.y, right.z, right.z};
        const double pivot[]{center.x, center.y, center.z, center.z};
        const float leftPalm[]{static_cast<float>(leftNormal.x), static_cast<float>(leftNormal.y),
                               static_cast<float>(leftNormal.z), 0};
        const float rightPalm[]{static_cast<float>(rightNormal.x), static_cast<float>(rightNormal.y),
                                static_cast<float>(rightNormal.z), 0};
        std::memcpy(reinterpret_cast<void*>(walker + 0x15e0), leftTarget, sizeof leftTarget);
        std::memcpy(reinterpret_cast<void*>(walker + 0x1600), rightTarget, sizeof rightTarget);
        std::memcpy(reinterpret_cast<void*>(walker + 0x1620), pivot, sizeof pivot);
        std::memcpy(reinterpret_cast<void*>(walker + 0x1640), leftPalm, sizeof leftPalm);
        std::memcpy(reinterpret_cast<void*>(walker + 0x1650), rightPalm, sizeof rightPalm);
        // Stock boulders set both the carry animation and hand solver flags.
        *reinterpret_cast<uint16_t*>(walker + 0x15bc) = 0x0101;
        *reinterpret_cast<float*>(walker + 0x15c0) = 0.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

inline bool SpawnSceneGear(const MLApi& api, uintptr_t site, const char* type, SceneGear& object, Vec3 point, float yaw) {
    if (std::strlen(type) > 15 || std::strlen(object.name) > 15) return false;
    struct ShortString { const char* data; uint64_t size; char buffer[16]; };
    struct Request {
        uint64_t reserved;
        ShortString type;
        float x, z;
        uint64_t extra;
        ShortString name;
        uint8_t pad[0x18];
        uint8_t kind;
        uint8_t tail[0x8f];
    };
    static_assert(offsetof(Request, kind) == 0x70);
    Request request{};
    request.type.data = request.type.buffer;
    request.name.data = request.name.buffer;
    request.type.size = std::strlen(type);
    request.name.size = std::strlen(object.name);
    std::memcpy(request.type.buffer, type, request.type.size + 1);
    std::memcpy(request.name.buffer, object.name, request.name.size + 1);
    request.x = static_cast<float>(point.x);
    request.z = static_cast<float>(point.z);
    request.kind = 2;
    alignas(16) uint8_t result[0x200]{};
    __try {
        if (UpdateSceneGear(api, site, object)) return false;
        using Spawn = void* (*)(void*, uintptr_t, void*);
        reinterpret_cast<Spawn>(api.game + spawnGearFn)(result, site, &request);
        return PlaceSceneGear(api, site, object, point, yaw);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool RemoveSceneGear(const MLApi& api, uintptr_t site, SceneGear& item) {
    __try {
        if (!UpdateSceneGear(api, site, item)) return false;
        using Remove = void (*)(uintptr_t, size_t);
        reinterpret_cast<Remove>(api.game + removeGearFn)(site, item.index);
        return !UpdateSceneGear(api, site, item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool KeepSuppliedGear(uintptr_t site, size_t index) {
    // The station uses these two byte vectors to retain player-owned machines in saves.
    __try {
        const auto player = Read<int>(site + localOwner);
        const auto states = Read<uintptr_t>(site + 0x15eb0);
        const auto stateCount = Read<size_t>(site + 0x15eb8);
        const auto owners = Read<uintptr_t>(site + 0x15ec8);
        const auto ownerCount = Read<size_t>(site + 0x15ed0);
        if (player < 0 || player > 250 || !states || !owners
            || index >= stateCount || index >= ownerCount || index >= MachineCount(site)) return false;
        auto& owner = *reinterpret_cast<uint8_t*>(owners + index);
        if (owner && owner != player + 1) return false;
        owner = static_cast<uint8_t>(player + 1);
        *reinterpret_cast<uint8_t*>(states + index) = 2;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline bool MachinePosition(uintptr_t machine, Vec3& position) {
    __try {
        if (!machine) return false;
        const auto table = Read<uintptr_t>(machine);
        using Position = void* (*)(double*, uintptr_t);
        const auto query = Read<Position>(table + 30 * sizeof uintptr_t);
        alignas(32) double coordinates[4]{};
        query(coordinates, machine);
        position = {coordinates[0], coordinates[1], coordinates[2]};
        return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline bool OnFoot(uintptr_t site, const uint8_t* image = nullptr) {
    __try {
        if (image) {
            constexpr uint8_t entry[]{0x48, 0x83, 0xec, 0x38, 0x49, 0x89, 0xca};
            if (std::memcmp(image + 0xd14640, entry, sizeof entry) == 0) {
                return reinterpret_cast<bool (*)(uintptr_t)>(image + 0xd14640)(site);
            }
        }
        const int controlled = Read<int>(site + controlledIndex);
        return controlled < 0 || controlled == Read<int64_t>(site + firstWalker) + Read<int>(site + localOwner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool NearbyStation(const MLApi& api, uintptr_t site, const double (&player)[3], Vec3& station) {
    __try {
        const auto count = MachineCount(site);
        double closest = 10 * 10;
        bool found = false;
        for (size_t i = 0; i < count; ++i) {
            const auto machine = MachineAt(site, i);
            char name[64]{};
            if (!api.MachineName(machine, name, sizeof name)) continue;
            if (std::strncmp(name, "forward_station", 15) != 0
                && std::strncmp(name, "delivered_forward_station", 25) != 0) continue;
            Vec3 candidate;
            if (!MachinePosition(machine, candidate)) continue;
            const auto delta = candidate - Vec3{player[0], player[1], player[2]};
            const double distance = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
            if (!(distance <= closest)) continue;
            closest = distance;
            station = candidate;
            found = true;
        }
        return found;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace native
} // namespace blasting
