#pragma once

#include "boulder_native.hpp"

namespace blasting {

inline Vec3 BlastKick(ChargeKind kind, Vec3 delta, bool player) {
    const bool large = kind == ChargeKind::Surplus500;
    const double reach = player ? (large ? 13 : 6) : (large ? 17 : 8);
    const double distance = delta.Length();
    if (!(distance < reach)) return {};
    const double fade = 1 - distance / reach;
    const double force = fade * fade * (player ? (large ? 10 : 6) : (large ? 23 : 9));
    const double side = std::max(std::hypot(delta.x, delta.z), .35);
    return {force * .65 * delta.x / side, force * .86, force * .65 * delta.z / side};
}

inline Vec3 BodyBlastKick(Vec3 nominal, double inverseMass) {
    constexpr double pickupMass = 2600.0;
    if (!std::isfinite(inverseMass) || inverseMass <= 0) return nominal;
    // The stock pickup keeps the baseline kick. Use a bounded response so
    // heavier machinery can still move and small props stay controllable.
    return nominal * std::clamp(std::sqrt(pickupMass * inverseMass), .22, 1.30);
}

inline Vec3 BlastSpin(ChargeKind kind, Vec3 delta, double lift, double inverseMass, uint32_t bodyId) {
    // Tip away from the blast. Give near-centered hits a small sideways bias so
    // props can tumble even when their center of mass is directly over the blast.
    constexpr std::array<Vec3, 8> fallback{{{1, 0, 0}, {.707, 0, .707}, {0, 0, 1}, {-.707, 0, .707},
                                           {-1, 0, 0}, {-.707, 0, -.707}, {0, 0, -1}, {.707, 0, -.707}}};
    const double offset = std::hypot(delta.x, delta.z);
    const double bias = std::max(0.0, .45 - offset);
    const auto direction = Vec3{delta.x, 0, delta.z} + fallback[bodyId % fallback.size()] * bias;
    // This is a gameplay response curve. Keep the close-range heavy blast able
    // to roll a chassis, while props get noticeably more spin at the same spot.
    const double lightness = std::isfinite(inverseMass) && inverseMass > 0
        ? std::clamp((std::sqrt(inverseMass) - .011) / .069, 0.0, 1.0) : .25;
    const double closeRange = kind == ChargeKind::Surplus500 ? std::clamp((6 - delta.Length()) / 4.5, 0.0, 1.0) : 0;
    const double response = .46 + .98 * lightness + .64 * closeRange * (1 - lightness);
    const double scale = std::clamp(lift * .25 * response, 0.0, 4.5 + 3.1 * lightness);
    const double spread = std::max(.3, direction.Length());
    const double yaw = bodyId & 8 ? -.18 : .18;
    return {scale * direction.z / spread, scale * yaw, -scale * direction.x / spread};
}

namespace native {

constexpr uintptr_t bodyLinearVelocity = 0x4b5cc0;
constexpr uintptr_t bodyAngularVelocity = 0x4b5d20;
constexpr uintptr_t setBodyVelocities = 0x4b3ac0;
constexpr uintptr_t startRagdoll = 0x4a6200;
constexpr uintptr_t ragdollActive = 0x1060;
constexpr uintptr_t ragdollWantsGetUp = 0x1061;
constexpr uintptr_t ragdollBody = 0x104c;
constexpr uintptr_t walkingBody = 0x1048;

inline bool BodyKickMatches(const uint8_t* image) {
    constexpr uint8_t set[]{0xe8, 0xf2, 0x87, 0x71, 0xff};
    constexpr uint8_t get[]{0xe8, 0xaa, 0x9f, 0x24, 0x01};
    constexpr uint8_t getSpin[]{0xe8, 0xfa, 0xaa, 0x24, 0x01};
    constexpr uint8_t motion[]{0x48, 0x8b, 0x4a, 0x58};
    return std::memcmp(image + 0xd9b2c9, set, sizeof set) == 0
        && std::memcmp(image + 0x4b5ce1, get, sizeof get) == 0
        && std::memcmp(image + 0x4b5d41, getSpin, sizeof getSpin) == 0
        && std::memcmp(image + 0x16ff599, motion, sizeof motion) == 0;
}

inline bool RagdollMatches(const uint8_t* image) {
    constexpr uint8_t start[]{0xe8, 0x1c, 0xee, 0xff, 0xff};
    constexpr uint8_t pose[]{0xe8, 0xfb, 0x36, 0xf6, 0xff};
    return std::memcmp(image + 0x4a73df, start, sizeof start) == 0
        && std::memcmp(image + 0x542b00, pose, sizeof pose) == 0;
}

struct PhysicsBodies {
    uintptr_t entries = 0;
    size_t count = 0;

    uintptr_t ById(uint32_t id) const {
        const size_t index = id & 0x7fffff;
        if (id == UINT32_MAX || index >= count) return 0;
        const auto body = Read<uintptr_t>(entries + index * sizeof uintptr_t);
        return body && !(body & 1) && Read<uint32_t>(body + 0x80) == id ? body : 0;
    }
};

inline PhysicsBodies Bodies(uintptr_t site) {
    const auto physics = Read<uintptr_t>(site + physicsContext + 0x28);
    if (!physics) return {};
    const auto world = Read<uintptr_t>(physics + 0x38);
    if (!world) return {};
    const auto lock = Read<uintptr_t>(world + 0xf8);
    if (!lock) return {};
    const auto manager = Read<uintptr_t>(lock + 8);
    if (!manager) return {};
    const auto count = Read<size_t>(manager);
    const auto entries = Read<uintptr_t>(manager + 0x10);
    return entries && count <= 0x800000 ? PhysicsBodies{entries, count} : PhysicsBodies{};
}

inline size_t KickBlastBodies(const uint8_t* image, uintptr_t site, Vec3 blast, ChargeKind kind) {
    const auto physics = site + physicsContext;
    size_t moved = 0;
    __try {
        const auto bodies = Bodies(site);
        if (!bodies.entries) return 0;
        const auto walker = LocalWalker(site);
        const uint32_t feet = walker ? Read<uint32_t>(walker + walkingBody) : UINT32_MAX;
        using Get = void (*)(float*, uintptr_t, uint32_t);
        using Set = void (*)(uintptr_t, uint32_t, const float*, const float*);
        const auto getLinear = reinterpret_cast<Get>(image + bodyLinearVelocity);
        const auto getAngular = reinterpret_cast<Get>(image + bodyAngularVelocity);
        const auto set = reinterpret_cast<Set>(image + setBodyVelocities);
        for (size_t i = 0; i < bodies.count; ++i) {
            const auto body = Read<uintptr_t>(bodies.entries + i * sizeof uintptr_t);
            // Dynamic solid bodies include vehicle chassis, wheels and trailers.
            if (!body || (body & 1) || Read<uint8_t>(body + 0x88) != 2 || (Read<uint8_t>(body + 0x89) & 1))
                continue;
            const auto id = Read<uint32_t>(body + 0x80);
            if (id == feet || (id & 0x7fffff) != i) continue;
            const auto center = Read<std::array<double, 3>>(body);
            const auto offset = Vec3::From(center) - blast;
            const auto nominal = BlastKick(kind, offset, false);
            if (nominal.y < .15) continue;
            const auto motion = Read<uintptr_t>(body + 0x58);
            const double inverseMass = motion ? Read<float>(motion + 0x58) : 0;
            const auto kick = BodyBlastKick(nominal, inverseMass);
            alignas(16) float velocity[4]{}, spin[4]{};
            getLinear(velocity, physics, id);
            getAngular(spin, physics, id);
            velocity[0] = std::clamp(velocity[0] + static_cast<float>(kick.x), -32.f, 32.f);
            velocity[1] = std::clamp(velocity[1] + static_cast<float>(kick.y), -32.f, 32.f);
            velocity[2] = std::clamp(velocity[2] + static_cast<float>(kick.z), -32.f, 32.f);
            const auto tumble = BlastSpin(kind, offset, nominal.y, inverseMass, id);
            spin[0] += static_cast<float>(tumble.x);
            spin[1] += static_cast<float>(tumble.y);
            spin[2] += static_cast<float>(tumble.z);
            set(physics, id, velocity, spin);
            ++moved;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return moved;
}

inline void SetStrikeMotion(const MLApi& api, uintptr_t site, const SceneGear& item, Vec3 hit) {
    const auto offset = item.origin - hit;
    const double distance = std::hypot(offset.x, offset.z);
    const Vec3 away = distance > .045 ? Vec3{offset.x / distance, 0, offset.z / distance} : item.right;
    alignas(16) const float velocity[]{static_cast<float>(.68 * away.x), -.62f, static_cast<float>(.68 * away.z), 0.f};
    alignas(16) const float spin[]{static_cast<float>(1.8 * away.z), .46f, static_cast<float>(-1.8 * away.x), 0.f};
    __try {
        const auto root = GearRoot(api, MachineAt(site, item.index));
        if (!root) return;
        const auto id = Read<uint32_t>(root);
        if (!Bodies(site).ById(id)) return;
        using Set = void (*)(uintptr_t, uint32_t, const float*, const float*);
        reinterpret_cast<Set>(api.game + setBodyVelocities)(site + physicsContext, id, velocity, spin);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

inline bool CanRagdollWalker(uintptr_t walker) {
    __try {
        if (!walker || Read<uint8_t>(walker + ragdollActive)) return false;
        const auto rig = Read<uintptr_t>(walker + 0x1050);
        return rig && Read<uintptr_t>(rig) && Read<uintptr_t>(rig + 8) && Read<uintptr_t>(rig + 0x20);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool KnockDownWalker(const uint8_t* image, uintptr_t site, uintptr_t walker, Vec3 feet, Vec3 kick) {
    __try {
        if (!CanRagdollWalker(walker)) return false;
        const auto body = Bodies(site).ById(Read<uint32_t>(walker + walkingBody));
        if (!body) return false;
        alignas(16) auto orientation = Read<std::array<float, 4>>(body + 0x20);
        alignas(32) const double position[]{feet.x, feet.y, feet.z, feet.z};
        alignas(16) const float velocity[]{static_cast<float>(kick.x), static_cast<float>(kick.y),
                                           static_cast<float>(kick.z), 0};
        alignas(16) const float spin[]{static_cast<float>(kick.z * .12), 0,
                                      static_cast<float>(-kick.x * .12), 0};
        using Fall = void (*)(uintptr_t, uintptr_t, const float*, const double*, const float*, float, float, const float*);
        reinterpret_cast<Fall>(image + startRagdoll)(walker, site + physicsContext, velocity, position,
                                                     orientation.data(), .5f, 0.f, spin);
        if (Read<uint32_t>(walker + ragdollBody) == UINT32_MAX || !Read<uintptr_t>(walker + 0x1058)) return false;
        *reinterpret_cast<uint16_t*>(walker + ragdollActive) = 1;
        *reinterpret_cast<uint8_t*>(walker + 0x1062) = 0;
        *reinterpret_cast<float*>(walker + 0x1070) = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool RequestRagdollRecovery(uintptr_t walker) {
    __try {
        if (!walker || !Read<uint8_t>(walker + ragdollActive)) return false;
        *reinterpret_cast<uint8_t*>(walker + ragdollWantsGetUp) = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace native
} // namespace blasting
