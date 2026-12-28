#pragma once

#include "airstrike.hpp"
#include "field_gear.hpp"

namespace blasting {

enum class QuarryArc { Low, High };
inline constexpr const char* quarryPowerNames[]{"Short", "Standard", "Long", "Map-wide"};
inline constexpr std::array<double, 3> quarryPower{17., 25., 33.};
inline constexpr int quarryMapWide = static_cast<int>(quarryPower.size());
inline constexpr float maxQuarryTraverse = 180.f;
inline constexpr float minQuarryElevation = 12.f;
inline constexpr float maxQuarryElevation = 84.f;
inline constexpr double quarryRoundLength = .62;
inline constexpr double quarryLocalRange = 28.;
inline constexpr int quarryFlightTicks = 18 * Airstrike::ticksPerSecond;

inline void StepQuarryRound(AirDrop& round, double scale) {
    StepAirDrop(round, scale, scale > 1 ? .62 : 1.);
}

struct QuarryTrace {
    static constexpr size_t maxPoints = 128;
    std::array<Vec3, maxPoints> points{};
    size_t count = 0;
    Vec3 impact;
    int ticks = 0;
    bool hit = false;
};

struct QuarryMapView {
    double span = 57;
    double x = 0, z = 0;

    void Zoom(double wheel, double anchorX, double anchorZ, double maxSpan = 240.) {
        const double next = std::clamp(span * std::pow(.82, wheel), 16.0, maxSpan);
        x += anchorX * (span - next);
        z += anchorZ * (span - next);
        span = next;
    }

    void Pan(double deltaX, double deltaZ) {
        x -= deltaX * span;
        z -= deltaZ * span;
    }
};

struct QuarryTarget {
    Vec3 point;
    QuarryTrace preview;
    QuarryMapView map;
    SceneGear sampledPose;
    float sampledTraverse = 0;
    float sampledLoft = 0;
    double sampledScale = 1;
    int sampledPower = -1;
    int previewTick = -1;
    QuarryArc arc = QuarryArc::High;
    bool set = false;
    bool pending = false;
    bool noSolution = false;
    bool showPath = true;
};

struct Howitzer {
    static constexpr int loadTicks = 46;
    static constexpr int settleTicks = 25;
    static constexpr int recoilTicks = 32;
    static constexpr Vec3 pivot{0, 1.80, -.04};
    static constexpr Vec3 panel{.76, 1.12, .5};
    SceneGear trailer;
    Vec3 loadStart;
    float traverse = 0;
    float loft = 26;
    float barrelTraverse = 0;
    float barrelLoft = 26;
    int power = 2;
    int manualPower = quarryMapWide;
    double rangeScale = 1;
    QuarryTarget target;
    int stillSince = -1;
    int loadStartTick = -1;
    int firedTick = -1;
    int round = -1;
    bool loaded = false;
    bool fireRequested = false;

    Vec3 Direction() const {
        constexpr double radians = .017453292519943295;
        const double yaw = traverse * radians, pitch = loft * radians;
        const Vec3 local{-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
        return trailer.right * local.x + trailer.up * local.y + trailer.front * local.z;
    }

    Vec3 Muzzle() const { return trailer.Point(pivot) + Direction() * 2.82; }
    Vec3 LoadPoint() const { return trailer.Point(pivot) - Direction() * .68; }
    bool Still(int tick) const { return stillSince >= 0 && tick - stillSince >= settleTicks && trailer.up.y > .70; }
    bool Recovering(int tick) const { return firedTick >= 0 && tick - firedTick < recoilTicks; }
    bool Laid() const { return barrelTraverse == traverse && barrelLoft == loft; }

    void MoveBarrel(int ticks) {
        const auto move = [ticks](float value, float target, float speed) {
            const float step = speed * ticks;
            return std::abs(target - value) <= step ? target : value + std::copysign(step, target - value);
        };
        const float yawError = std::remainder(traverse - barrelTraverse, 360.f);
        const float yawStep = 2.55f * ticks;
        barrelTraverse = std::abs(yawError) <= yawStep
            ? traverse : std::remainder(barrelTraverse + std::copysign(yawStep, yawError), 360.f);
        barrelLoft = move(barrelLoft, loft, 2.35f);
    }

    double RecoilStroke(int tick) const {
        if (!Recovering(tick) || tick < firedTick) return 0;
        const int age = tick - firedTick;
        if (age < 3) return .48 * (.37 + .21 * age);
        return .48 * (1 - UnloadEase(static_cast<double>(age - 3) / (recoilTicks - 3)));
    }
    double RenderLoft(int tick) const { return std::min(89., barrelLoft + 11 * RecoilStroke(tick)); }
};

struct QuarryShot {
    struct TrailPoint { Vec3 position; int tick = -1; };
    static constexpr size_t trailCapacity = 28;
    static constexpr int trailTicks = 57;
    static constexpr int smokeTicks = 142;
    static constexpr int impactTicks = 210;
    AirDrop projectile;
    QuarryTrace plan;
    double rangeScale = 1;
    Vec3 muzzle, direction, right;
    Vec3 impact;
    bool landed = false;
    std::array<TrailPoint, trailCapacity> trail{};
    size_t first = 0;
    size_t count = 0;
    int lastPoint = -1;
    int stopped = -1;

    void Track(Vec3 point, int tick) {
        if (lastPoint >= 0 && tick - lastPoint < 2) return;
        const size_t index = (first + count) % trail.size();
        trail[index] = {point, tick};
        if (count == trail.size()) first = (first + 1) % trail.size();
        else ++count;
        lastPoint = tick;
    }
    bool Visible(int tick) const {
        return projectile.release >= 0 && (!projectile.finished
            || tick - projectile.release < smokeTicks || tick - stopped < impactTicks);
    }
};

struct QuarryPuff {
    Vec3 position;
    double radius = 0;
    double opacity = 0;
    double shade = 0;
};

inline bool SampleQuarrySmoke(const QuarryShot& shot, int tick, unsigned index, QuarryPuff& puff) {
    const double age = static_cast<double>(tick - shot.projectile.release);
    const auto hash = index * 2654435761u + 3266489917u;
    const double variance = (hash >> 22) / 1023.0;
    const double elapsed = age - (index % 5);
    if (age < 0 || age >= QuarryShot::smokeTicks || elapsed < 0) return false;
    const double t = elapsed / QuarryShot::smokeTicks;
    const double bloom = 1 - std::exp(-5 * t);
    const double angle = index * 2.399963229728653;
    const double spread = (.11 + 1.1 * variance) * bloom;
    const Vec3 up{0, 1, 0};
    const auto offset = shot.direction * ((.38 + 2.5 * variance) * bloom)
        + shot.right * (std::cos(angle) * spread + .66 * t)
        + up * (std::sin(angle) * spread + .8 * t + .42 * bloom);
    puff = {shot.muzzle + offset, .20 + (.57 + .66 * variance) * bloom,
            (.30 + .28 * variance) * (1 - t) * (1 - t), variance};
    return true;
}

inline AirDrop LaunchQuarryRound(const Howitzer& gun, int tick) {
    const auto direction = gun.Direction();
    return {gun.Muzzle() + direction * .34, direction * (quarryPower[gun.power] * gun.rangeScale), tick, tick};
}

inline void SetManualQuarryRange(Howitzer& gun, const native::GroundQuery& ground) {
    gun.power = std::min(gun.manualPower, quarryMapWide - 1);
    gun.rangeScale = 1;
    if (gun.manualPower != quarryMapWide || !ground.fn) return;
    const auto origin = gun.trailer.origin;
    const auto direction = gun.Direction();
    const double horizontal = std::hypot(direction.x, direction.z);
    if (horizontal < .01) return;
    const auto across = [](double point, double ray, double lo, double hi) {
        if (std::abs(ray) < 1e-6) return std::numeric_limits<double>::infinity();
        return ((ray > 0 ? hi : lo) - point) / ray;
    };
    const double edge = std::min(across(origin.x, direction.x / horizontal, ground.minX, ground.maxX),
                                 across(origin.z, direction.z / horizontal, ground.minZ, ground.maxZ));
    gun.rangeScale = std::max(1., edge / 35.);
}

template<class Contact, class Sample>
bool TraceQuarryShot(const Howitzer& gun, const Contact& contact, const Sample& sample, Vec3& impact, int& ticks) {
    auto shot = LaunchQuarryRound(gun, 0);
    sample(shot.position);
    for (ticks = 1; ticks <= quarryFlightTicks; ++ticks) {
        const auto previous = shot;
        StepQuarryRound(shot, gun.rangeScale);
        if (contact(previous, shot, impact)) {
            sample(impact);
            return true;
        }
        constexpr int sampleEvery = quarryFlightTicks / (QuarryTrace::maxPoints - 2) + 1;
        if (ticks % sampleEvery == 0) sample(shot.position);
    }
    return false;
}

inline double QuarryMiss(Vec3 target, Vec3 impact) {
    return std::hypot(impact.x - target.x, impact.z - target.z);
}

template<class Ground>
bool QuarryGroundContact(const Ground& ground, const AirDrop& from, const AirDrop& to, Vec3& hit) {
    double fraction = 1;
    return SweepAirTerrain(from.Nose(quarryRoundLength), to.Nose(quarryRoundLength), ground, hit, fraction)
        || SweepAirTerrain(from.position, to.position, ground, hit, fraction);
}

template<class Ground, class Contact>
bool SetQuarryArc(Howitzer& gun, Vec3 target, QuarryArc arc, const Ground& ground, const Contact& contact) {
    constexpr double degrees = 57.29577951308232;
    const auto offset = target - gun.trailer.Point(Howitzer::pivot);
    const auto along = [&](Vec3 axis) { return offset.x * axis.x + offset.y * axis.y + offset.z * axis.z; };
    const float yaw = static_cast<float>(std::atan2(-along(gun.trailer.right), -along(gun.trailer.front)) * degrees);
    const double range = std::hypot(offset.x, offset.z);
    const float start = arc == QuarryArc::High ? 45.f : minQuarryElevation;
    const float end = arc == QuarryArc::High ? maxQuarryElevation : 45.f;
    struct Setting { float loft; int power; double miss; };
    std::array<Setting, quarryPower.size()> finalists{};
    Howitzer trial;
    trial.trailer = gun.trailer;
    trial.traverse = yaw;
    // Stretch the existing game arc for distant markers. Scaling the launch and fall
    // together keeps the on-screen flight time comparable to nearby shots.
    trial.rangeScale = range > quarryLocalRange ? range / 24. : 1.;
    const bool extended = trial.rangeScale > 1;
    const auto sample = [](Vec3) {};
    const auto groundHit = [&](const AirDrop& a, const AirDrop& b, Vec3& hit) {
        if (!extended) return QuarryGroundContact(ground, a, b, hit);
        // Search against the marker height, then check the finalists against site terrain and objects.
        const auto from = a.Nose(quarryRoundLength), to = b.Nose(quarryRoundLength);
        if (from.y <= target.y || to.y > target.y) return false;
        hit = from + (to - from) * ((target.y - from.y) / (to.y - from.y));
        return true;
    };
    for (int power = 0; power < static_cast<int>(quarryPower.size()); ++power) {
        trial.power = power;
        auto& best = finalists[power];
        best = {start, power, std::numeric_limits<double>::infinity()};
        const auto testLoft = [&](float loft) {
            trial.loft = loft;
            Vec3 hit{};
            int ticks = 0;
            if (!TraceQuarryShot(trial, groundHit, sample, hit, ticks)) return;
            const double miss = QuarryMiss(target, hit);
            if (miss < best.miss) best = {loft, power, miss};
        };
        for (float loft = start; loft <= end; loft += 3.f) testLoft(loft);
        if (extended) {
            for (float step = 1.5f; step >= .002f; step *= .5f) {
                const float center = best.loft;
                testLoft(std::max(start, center - step));
                testLoft(std::min(end, center + step));
            }
        } else {
            const float coarse = best.loft;
            for (const float shift : {-2.f, -1.f, -.5f, .5f, 1.f, 2.f})
                testLoft(std::clamp(coarse + shift, start, end));
        }
    }
    Setting best{start, 0, 2.6};
    bool found = false;
    for (const auto& setting : finalists) {
        if (setting.miss > best.miss) continue;
        trial.loft = setting.loft;
        trial.power = setting.power;
        Vec3 hit{};
        int ticks = 0;
        if (!TraceQuarryShot(trial, [&](const AirDrop& a, const AirDrop& b, Vec3& hit) {
                return contact(a, b, hit, trial.rangeScale);
            }, sample, hit, ticks)) continue;
        const double miss = QuarryMiss(target, hit);
        if (miss >= best.miss) continue;
        best = {setting.loft, setting.power, miss};
        found = true;
    }
    if (found) {
        gun.traverse = yaw;
        gun.loft = best.loft;
        gun.power = best.power;
        gun.rangeScale = trial.rangeScale;
    }
    return found;
}

} // namespace blasting
