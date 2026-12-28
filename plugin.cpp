#include "paper.h"
#include "wiring.hpp"
#include "field_gear.hpp"
#include "truck_auger.hpp"
#include "hoist_contact.hpp"
#include "shock_wave.hpp"
#include "airstrike.hpp"
#include "howitzer.hpp"
#include "boulder_native.hpp"
#include "blast_motion.hpp"
#include "warning_siren.hpp"
#include "supply_thumbnails.hpp"

#include <cstdio>
#include <atomic>
#include <random>
#include <string_view>
#include <utility>

namespace {

constexpr char modId[] = "dirt_town_blasting";
constexpr char toggleSetting[] = "timer box";
constexpr char connectSetting[] = "connect lead";
constexpr char wireGroupSetting[] = "next wire group";
constexpr const char* wireNames[] = {"Amber", "Cyan", "Violet", "Green", "Blue", "White"};
constexpr ImU32 wireColors[] = {
    IM_COL32(219, 142, 37, 255), IM_COL32(39, 164, 175, 255), IM_COL32(152, 102, 202, 255),
    IM_COL32(88, 157, 84, 255), IM_COL32(55, 111, 205, 255), IM_COL32(238, 235, 220, 255),
};

const MLApi* loader = nullptr;
SRWLOCK stateLock = SRWLOCK_INIT;
blasting::Timer timer;
blasting::SiteCharges charges;
using blasting::ShockWave;
std::array<ShockWave, blasting::SiteCharges::surplusLimit> shockWaves;
blasting::Airstrike airstrike;
bool airCommandOpen = false;
struct StrikeDraft {
    blasting::AirRoute route;
    blasting::ChargeKind kind = blasting::ChargeKind::Surplus100;
    int count = 0;
    int frame = -1;
    bool drawing = false;
    bool invalid = false;
};
StrikeDraft strikeDraft;
bool strikeMapReady = false;
blasting::Wiring wiring;
using blasting::ChargeKind;
std::array<blasting::Charge, blasting::SiteCharges::surplusLimit> surplus;
std::array<blasting::BombMotion, blasting::SiteCharges::surplusLimit> bombMotion;
std::mt19937 impactRandom;
uintptr_t previousVehicle = 0;
blasting::Vec3 lastVehiclePosition;
std::array<blasting::Spool, 16> spools;
std::array<blasting::Howitzer, 12> howitzers;
std::array<blasting::SceneGear, 16> looseRounds;
std::array<blasting::QuarryShot, 12> howitzerShots;
struct HowitzerModelPose {
    blasting::Vec3 origin;
    double yaw = 0, pitch = 26, stroke = 0;
    bool present = false;
};
std::array<HowitzerModelPose, howitzers.size()> howitzerModelPoses;
SRWLOCK howitzerModelLock = SRWLOCK_INIT;
int lastHowitzerAimTick = -1;
int howitzerPanel = -1;
int howitzerMapSlot = -1;
bool howitzerReady = false;
blasting::Gear carried;
uint64_t lastSpoolId = 0;
int selectedWireGroup = -1;
bool atStation = false;
bool spareSpoolRequested = false;
bool sceneGearReady = false;
blasting::SceneGear boxObject;
struct Detonator {
    blasting::SceneGear object;
    blasting::Timer timer;
    blasting::Wiring wiring;
};
constexpr int truckDetonator = 2;
constexpr size_t portableDetonatorLimit = 16;
std::array<Detonator, portableDetonatorLimit + 1> parkedBoxes;
int activeBoxSlot = -1;
std::array<blasting::SceneGear, 2> supplyCrates;
int openCrate = -1;
enum class Supply { None, SmallBomb, LargeBomb, Plunger, Digital, Spool, Round };
enum class Placement { Surface, Hole, Drill };
Supply supplyRequest = Supply::None;
Placement supplyPlacement = Placement::Surface;
int supplySource = -1;
uint32_t nextSupplyName = 0;
struct TruckUnload {
    Supply order = Supply::None;
    blasting::SceneGear truck;
    blasting::SceneGear item;
    int startTick = 0;
    float yaw = 0;
    double reach = 0;
    double payout = blasting::hoistHomePayout;
    double height = 0;
    blasting::HoistPose pose;
    blasting::AugerPose auger;
    blasting::Bore bore;
    bool hangByNose = false;
    int lastCutTick = -1;
    bool boreFinished = false;
    bool released = false;
    int abortTick = -1;
    blasting::HoistPose abortHoist;
    blasting::AugerPose abortAuger;
    std::array<blasting::Vec3, 3> sling{};
    blasting::SuspendedBombPose previousBomb;
};
TruckUnload truckUnload;
bool truckParkingReady = false;
bool truckAnimationReady = false;
bool truckAugerReady = false;
blasting::SceneGear setDownObject;
blasting::SceneGear carrySensor;
blasting::Vec3 setDownAt;
float setDownYaw = 0;
int lastGearScan = -60;
uint64_t lastSurplusId = 0;
bool surplusReady = false;
bool bodyKickReady = false;
bool ragdollReady = false;
uintptr_t knockedDownWalker = 0;
int knockdownTick = -1;
double playerPosition[3]{};
uintptr_t currentSite = 0;
bool supported = false;
bool available = false;
bool open = false;
bool boxOpenedFromWorld = false;
std::atomic<bool> cabTerminalRequested{false};
blasting::WarningSiren warningSiren;
bool sirenHeldThisFrame = false;
bool hasPosition = false;
using RockStep = void (*)(uintptr_t);
RockStep stockRockStep = nullptr;
using AvatarPoseStep = void (*)(uintptr_t, uintptr_t, float);
AvatarPoseStep stockAvatarPose = nullptr;
using DepotOwnerQuery = int (*)(uintptr_t, size_t);
DepotOwnerQuery stockDepotCountOwner = nullptr;
DepotOwnerQuery stockDepotReturnOwner = nullptr;
bool supplyQuotaReady = false;

bool IsDispensedSupply(uintptr_t site, size_t index) {
    if (!supplyQuotaReady || !blasting::native::SinglePlayer(site) || loader->Session(nullptr)) return false;
    char name[64]{};
    const auto machine = blasting::native::MachineAt(site, index);
    if (!machine || !loader->MachineName(machine, name, sizeof name)) return false;
    std::string_view tag(name);
    if (tag.starts_with("delivered_")) tag.remove_prefix(10);
    for (const std::string_view prefix : {"dtb100_", "dtb500_", "dtb_box_", "dtb_digital_", "dtb_spool_", "dtb_round_"}) {
        if (!tag.starts_with(prefix)) continue;
        const auto number = tag.substr(prefix.size());
        return (number.size() == 3 || (prefix == "dtb_spool_" && number.size() == 4))
            && number.find_first_not_of("0123456789") == std::string_view::npos;
    }
    return false;
}

int CountedDepotOwner(uintptr_t site, size_t index) {
    return IsDispensedSupply(site, index) ? -1 : stockDepotCountOwner(site, index);
}

int ReturnableDepotOwner(uintptr_t site, size_t index) {
    return IsDispensedSupply(site, index) ? -1 : stockDepotReturnOwner(site, index);
}

bool HookSupplyQuota() {
    // Skip loose supplies only when the depot counts and selects machines for return.
    // Keep their real owner intact for saves and regular item interactions.
    constexpr uint32_t ownerQuery = 0xd49d50;
    void* count = nullptr;
    void* selection = nullptr;
    const bool counted = loader->HookCall(modId, 0xd686aa, ownerQuery, reinterpret_cast<void*>(&CountedDepotOwner), &count);
    const bool selected = loader->HookCall(modId, 0xd547cd, ownerQuery, reinterpret_cast<void*>(&ReturnableDepotOwner), &selection);
    stockDepotCountOwner = reinterpret_cast<DepotOwnerQuery>(count);
    stockDepotReturnOwner = reinterpret_cast<DepotOwnerQuery>(selection);
    return counted && selected;
}
enum class BombCarryStage { Idle, Raising, Holding, Lowering, Straining };
BombCarryStage bombCarryStage = BombCarryStage::Idle;
blasting::SceneGear liftStart;
double bombLift = 0;
bool boulderControlsReady = false;
bool DropGear();
void AdvanceBombCarry(uintptr_t site);
bool NearbyHowitzerPanel(uintptr_t site, size_t slot, const double (&player)[3]);

#include "world_wires.inl"

struct StateLock {
    bool held = TryAcquireSRWLockExclusive(&stateLock) != FALSE;
    ~StateLock() { if (held) ReleaseSRWLockExclusive(&stateLock); }
};

#include "truck_animation.inl"
#include "truck_controls.inl"
#include "tree_shock.inl"

void ResetSite(uintptr_t site) {
    const bool captured = open || openCrate >= 0 || howitzerPanel >= 0;
    currentSite = site;
    selectedWireGroup = -1;
    knockedDownWalker = 0;
    knockdownTick = -1;
    timer = {};
    charges = {};
    shockWaves = {};
    airstrike = {};
    strikeDraft = {};
    airCommandOpen = false;
    wiring = {};
    surplus = {};
    bombMotion = {};
    previousVehicle = 0;
    impactRandom.seed(static_cast<uint32_t>(GetTickCount64()));
    spools = {};
    howitzers = {};
    looseRounds = {};
    howitzerShots = {};
    lastHowitzerAimTick = -1;
    PublishHowitzerModelPoses();
    howitzerPanel = -1;
    howitzerMapSlot = -1;
    carried = {};
    atStation = false;
    spareSpoolRequested = false;
    bombCarryStage = BombCarryStage::Idle;
    bombLift = 0;
    boxObject = {};
    parkedBoxes = {};
    supplyCrates = {};
    openCrate = -1;
    supplyRequest = Supply::None;
    supplyPlacement = Placement::Surface;
    truckUnload = {};
    activeBoxSlot = -1;
    carrySensor = {};
    setDownObject = {};
    lastGearScan = -60;
    ClearWorldWires();
    available = false;
    hasPosition = false;
    if (captured) loader->FreeMouse(modId, 0);
    open = false;
    boxOpenedFromWorld = false;
    cabTerminalRequested.store(false, std::memory_order_relaxed);
}

bool AtTruckPanel(const blasting::SceneGear& truck, const double (&player)[3]) {
    if (!truck.name[0]) return false;
    const auto local = TruckLocalPoint(truck, blasting::Vec3{player[0], player[1], player[2]});
    return local.x >= 1.08 && local.x <= 2.43 && local.z >= -3.23 && local.z <= -2.24
        && local.y >= -.80 && local.y <= 2.18;
}

bool InTruckCab(uintptr_t site) {
    const auto& truck = ConsoleTruck();
    if (!site || !truck.name[0]) return false;
    const auto vehicle = loader->Controlled(site);
    if (!vehicle) return false;
    char name[sizeof truck.name]{};
    return loader->MachineName(vehicle, name, sizeof name) && std::strcmp(name, truck.name) == 0;
}

bool ActiveBoxInReach(const double (&player)[3]) {
    if (!wiring.boxPlaced) return false;
    return activeBoxSlot == truckDetonator ? AtTruckPanel(boxObject, player) : wiring.AtBox(player);
}

bool CanOperateBox(uintptr_t site, const double (&player)[3], bool positionValid) {
    if (activeBoxSlot == truckDetonator && InTruckCab(site)) return wiring.boxPlaced;
    return positionValid && blasting::native::OnFoot(site, loader->game) && ActiveBoxInReach(player);
}

bool AtBox() {
    return CanOperateBox(currentSite, playerPosition, hasPosition);
}

int BoxInReach(const double (&player)[3]) {
    int slot = ActiveBoxInReach(player) ? activeBoxSlot : -1;
    double best = slot >= 0 ? blasting::Wiring::DistanceSquared(wiring.boxPosition, player)
                            : std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < parkedBoxes.size(); ++i) {
        const auto& candidate = parkedBoxes[i].wiring;
        if (!candidate.boxPlaced || (i == truckDetonator ? !AtTruckPanel(parkedBoxes[i].object, player)
                                                          : !candidate.AtBox(player))) continue;
        const auto distance = blasting::Wiring::DistanceSquared(candidate.boxPosition, player);
        if (distance <= best) {
            best = distance;
            slot = static_cast<int>(i);
        }
    }
    return slot;
}

bool SelectBox(int slot) {
    if (slot == activeBoxSlot) return true;
    if (slot < 0 || static_cast<size_t>(slot) >= parkedBoxes.size() || !parkedBoxes[slot].object.name[0]
        || timer.Busy() || carried.kind == blasting::GearKind::Box) return false;
    if (activeBoxSlot >= 0) {
        timer.armed = false;
        parkedBoxes[activeBoxSlot] = {boxObject, timer, wiring};
    }
    boxObject = parkedBoxes[slot].object;
    timer = parkedBoxes[slot].timer;
    wiring = parkedBoxes[slot].wiring;
    parkedBoxes[slot] = {};
    activeBoxSlot = slot;
    return true;
}

void OpenCabTerminal(uintptr_t site) {
    if (!InTruckCab(site) || !SelectBox(truckDetonator) || !wiring.boxPlaced) return;
    openCrate = -1;
    howitzerPanel = -1;
    open = true;
    boxOpenedFromWorld = true;
}

int FindDetonator(const char* name) {
    if (activeBoxSlot >= 0 && std::strcmp(name, boxObject.name) == 0) return activeBoxSlot;
    for (int i = 0; i < static_cast<int>(parkedBoxes.size()); ++i) {
        if (i != activeBoxSlot && std::strcmp(name, parkedBoxes[i].object.name) == 0) return i;
    }
    return -1;
}

int FreePortableDetonator() {
    for (int i = 0; i < static_cast<int>(parkedBoxes.size()); ++i) {
        if (i != truckDetonator && i != activeBoxSlot && !parkedBoxes[i].object.name[0]) return i;
    }
    return -1;
}

void RegisterDetonator(int slot, const blasting::SceneGear& object, blasting::Box kind) {
    blasting::Wiring placement;
    const auto anchor = slot == truckDetonator ? object.Point(blasting::truckConsoleAnchor) : object.origin;
    const double position[]{anchor.x, anchor.y, anchor.z};
    placement.SetBox(position);
    if (activeBoxSlot < 0) {
        activeBoxSlot = slot;
        boxObject = object;
        timer.box = kind;
        wiring.boxPosition = placement.boxPosition;
        wiring.boxPlaced = true;
        for (auto& spool : spools) {
            if (spool.id && spool.row >= 0 && spool.boxSlot < 0) spool.boxSlot = slot;
        }
    } else {
        auto& box = parkedBoxes[slot];
        box = {object, {}, placement};
        box.timer.box = kind;
    }
}

void ResetDetonatorLeads(int slot) {
    for (auto& spool : spools) {
        if (spool.boxSlot != slot) continue;
        spool.boxSlot = -1;
        spool.row = -1;
        spool.order = 0;
    }
    for (auto& span : spans) if (span.boxSlot == slot) span.row = -1;
}

bool WiredElsewhere(blasting::ChargeId id) {
    return std::any_of(parkedBoxes.begin(), parkedBoxes.end(), [&](const auto& box) { return box.timer.Row(id) >= 0; });
}

bool CrateInReach(int index, const double (&player)[3]) {
    return index >= 0 && static_cast<size_t>(index) < supplyCrates.size() && supplyCrates[index].name[0]
        && blasting::Wiring::DistanceSquared({supplyCrates[index].origin.x, supplyCrates[index].origin.y,
                                              supplyCrates[index].origin.z}, player) <= 3.3 * 3.3;
}

blasting::Vec3 GearPosition(double range, double rise) {
    const float yaw = blasting::native::CameraYaw(currentSite);
    return {playerPosition[0] + range * std::sin(yaw), playerPosition[1] + rise,
            playerPosition[2] - range * std::cos(yaw)};
}

bool GroundPosition(double range, double (&position)[3]) {
    const auto point = GearPosition(range, 0);
    const auto ground = blasting::native::GroundFor(loader->game, currentSite);
    double floor = 0;
    if (!ground(point.x, point.z, floor) || std::abs(floor - point.y) >= 2) return false;
    position[0] = point.x;
    position[1] = floor;
    position[2] = point.z;
    return true;
}

#include "scene_actions.inl"
#include "howitzer_actions.inl"

bool SendDueRows(uintptr_t site) {
    std::array<const blasting::Charge*, blasting::SiteCharges::limit> targets{};
    std::array<bool, blasting::Timer::lineCount> due{};
    std::array<int, blasting::Timer::lineCount> counts{};
    for (size_t row = 0; row < due.size(); ++row) {
        due[row] = timer.pending[row] && timer.elapsedTicks >= timer.DelayTicks(row);
    }
    size_t count = 0;
    for (size_t i = 0; i < charges.count; ++i) {
        const int row = timer.Row(charges.charges[i].id);
        if (row >= 0 && due[row]) {
            ++counts[row];
            targets[count++] = &charges.charges[i];
        }
    }
    if (count) {
        std::array<const blasting::Charge*, blasting::SiteCharges::stockLimit> stock{};
        size_t stockCount = 0;
        for (size_t i = 0; i < count; ++i) {
            if (targets[i]->kind == ChargeKind::Stock) stock[stockCount++] = targets[i];
        }
        if (stockCount && !blasting::native::Queue(site, charges, stock.data(), stockCount)) {
            timer.Stop(blasting::Outcome::Unavailable);
            return false;
        }
        for (size_t i = 0; i < count; ++i) {
            const auto& target = *targets[i];
            if (target.kind == ChargeKind::Stock) continue;
            const auto found = std::find_if(surplus.begin(), surplus.end(), [&](const auto& charge) { return charge.id == target.id; });
            if (found == surplus.end() || !FireBomb(site, *found)) {
                timer.Stop(blasting::Outcome::Unavailable);
                return false;
            }
        }
    }
    for (size_t row = 0; row < due.size(); ++row) {
        if (!due[row]) continue;
        timer.pending[row] = false;
        timer.sent[row] = counts[row];
        if (counts[row]) loader->Log(modId, "site tick %d: %s sent %d charge(s) to the game",
                                    charges.tick, timer.lines[row].label, counts[row]);
    }
    return true;
}

void OnTick(uintptr_t site) {
    StateLock guard;
    if (!guard.held) return;
    if (!blasting::native::SinglePlayer(site) || loader->Session(nullptr)) {
        if (currentSite) ResetSite(0);
        return;
    }
    if (site != currentSite) ResetSite(site);
    if (!supported) return;
    const int previousTick = charges.tick;
    if (!blasting::native::Snapshot(site, charges)) {
        charges = {};
        available = false;
        if (timer.Busy()) timer.Stop(blasting::Outcome::Unavailable);
        return;
    }
    if (charges.tick < previousTick) {
        shockWaves = {};
        airstrike = {};
        strikeDraft = {};
        airCommandOpen = false;
        if (truckUnload.item.name[0] && !truckUnload.released)
            blasting::native::RemoveSceneGear(*loader, site, truckUnload.item);
        truckUnload = {};
        knockedDownWalker = 0;
        knockdownTick = -1;
        timer = {};
        wiring = {};
        surplus = {};
        bombMotion = {};
        previousVehicle = 0;
        boxObject = {};
        parkedBoxes = {};
        supplyCrates = {};
        openCrate = -1;
        supplyRequest = Supply::None;
        supplyPlacement = Placement::Surface;
        activeBoxSlot = -1;
        setDownObject = {};
        lastGearScan = -60;
        spools = {};
        howitzers = {};
        looseRounds = {};
        howitzerShots = {};
        lastHowitzerAimTick = -1;
        PublishHowitzerModelPoses();
        howitzerPanel = -1;
        howitzerMapSlot = -1;
        selectedWireGroup = -1;
        carried = {};
        spareSpoolRequested = false;
        bombCarryStage = BombCarryStage::Idle;
    }
    available = true;
    if (knockedDownWalker && charges.tick - knockdownTick >= 126) {
        if (knockedDownWalker == blasting::native::CarryFigure(loader->game, site))
            blasting::native::RequestRagdollRecovery(knockedDownWalker);
        knockedDownWalker = 0;
    }
    UpdateSceneGear(site);
    UpdateAirstrike(site);
    UpdateHowitzers(site);
    timer.Prune(charges);
    for (auto& parked : parkedBoxes) parked.timer.Prune(charges);
    UpdateWorldWires(site, charges.tick);
    if (timer.requested) {
        double position[3]{};
        const bool positioned = loader->PlayerPos(site, position) != 0;
        if ((activeBoxSlot == truckDetonator && !timer.armed) || !CanOperateBox(site, position, positioned)) {
            timer.Stop(blasting::Outcome::Unavailable);
            return;
        }
        timer.Start(charges);
    }
    if (!timer.Update(charges.tick)) return;

    if (!SendDueRows(site)) return;
    if (std::none_of(timer.pending.begin(), timer.pending.end(), [](bool due) { return due; })) {
        timer.Stop(blasting::Outcome::Complete);
    }
}

void RunRockStep(uintptr_t site) {
    OnTick(site);
    stockRockStep(site);
}

void ApplyHeldGearPose(uintptr_t walker) {
    using blasting::GearKind;
    const blasting::SceneGear* object = &boxObject;
    bool across = false;
    if (carried.kind == GearKind::Round) {
        object = &looseRounds[carried.index];
        blasting::native::PoseCarryArms(walker, object->origin + object->up * .10,
                                       object->Point({0, .03, -.16}), object->Point({0, .03, .17}));
        return;
    } else if (carried.kind == GearKind::Spool) {
        object = &spools[carried.index].object;
        blasting::native::PoseCarryArms(walker, object->origin, object->Point(blasting::SpoolHandGrip(true)),
                                       object->Point(blasting::SpoolHandGrip(false)));
        return;
    } else if (carried.kind == GearKind::Bomb) {
        if (bombCarryStage == BombCarryStage::Raising && bombLift < 0.75) return;
        object = &bombMotion[carried.index].object;
        across = true;
    }
    if (across) {
        const auto kind = surplus[carried.index].kind;
        const auto leftGrip = blasting::BombHandGrip(kind, true);
        const auto rightGrip = blasting::BombHandGrip(kind, false);
        const auto leftNormal = object->right * leftGrip.normal.x + object->up * leftGrip.normal.y;
        const auto rightNormal = object->right * rightGrip.normal.x + object->up * rightGrip.normal.y;
        blasting::native::PoseCarryArms(walker, object->origin, object->Point(leftGrip.point),
                                       object->Point(rightGrip.point), leftNormal, rightNormal);
    } else {
        blasting::native::PoseCarryArms(walker, object->origin, object->Point({-0.25, 0.065, 0.13}),
                                       object->Point({0.25, 0.065, 0.13}));
    }
}

void SolveAvatarPose(uintptr_t walker, uintptr_t rig, float step) {
    {
        StateLock guard;
        if (guard.held && currentSite && carried.kind != blasting::GearKind::None && carrySensor.name[0]
            && blasting::native::LocalCarryPose(loader->game, currentSite, walker)) ApplyHeldGearPose(walker);
    }
    stockAvatarPose(walker, rig, step);
}

bool Pressed(const char* setting, const char* defaultName, ImGuiKey key) {
    const bool polled = loader->KeyPressed(modId, setting) != 0;
    const auto& io = ImGui::GetIO();
    const bool usesCtrl = std::strncmp(defaultName, "Ctrl+", 5) == 0;
    const bool buffered = io.KeyCtrl == usesCtrl && !io.KeyAlt && !io.WantTextInput && ImGui::IsKeyPressed(key, false);
    if (!polled && !buffered) return false;
    char bind[24]{};
    loader->KeyName(modId, setting, bind, sizeof bind);
    return std::strcmp(bind, defaultName) == 0 ? buffered : polled;
}

bool CabComputerKeyPressed(const ImGuiIO& io) {
    static bool wasDown = false;
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    const bool focused = foregroundPid == GetCurrentProcessId();
    const bool down = focused && (GetAsyncKeyState('K') & 0x8000);
    const bool pressed = down && !wasDown;
    wasDown = down;
    return focused && !io.KeyMods && !io.WantTextInput
        && (pressed || ImGui::IsKeyPressed(ImGuiKey_K, false));
}

#include "field_actions.inl"
#include "box_ui.inl"
#include "truck_ui.inl"
#include "howitzer_ui.inl"
#include "boulder_bridge.inl"

void FieldConnection(bool attach) {
    if (open || !available || !hasPosition || !HoldingSpool() || timer.Busy() || !blasting::native::OnFoot(currentSite, loader->game)) return;
    if (boulderControlsReady && !attach) return;
    const auto& spool = spools[carried.index];
    if (wiring.lead < 0 || spool.row != wiring.lead || spool.boxSlot != activeBoxSlot) {
        if (attach && CanCaptureSpoolClick(currentSite)) {
            if (const auto* charge = WireTarget(playerPosition)) WireByClick(*charge);
            return;
        }
        if (!AtBox()) return;
        char binding[16]{};
        loader->KeyName(modId, toggleSetting, binding, sizeof binding);
        MLCard card{};
        card.title = "Wire spool";
        card.state = "Open the box and choose Take on a row";
        card.keys = 1;
        card.key[0] = binding;
        card.what[0] = "Open blasting box";
        loader->Card(&card);
        return;
    }
    const auto* nearest = wiring.Nearby(charges, playerPosition);
    const auto extension = NearbySpool(playerPosition, true);
    const bool splice = extension.kind == GearKind::Spool && (!nearest ||
        blasting::Wiring::DistanceSquared(spools[extension.index].pos, playerPosition)
            < blasting::Wiring::DistanceSquared(nearest->pos, playerPosition));
    const auto& line = timer.lines[wiring.lead];
    char status[100];
    snprintf(status, sizeof status, "%s wire - %s", wireNames[static_cast<int>(line.wire)], line.label);
    char binding[16]{};
    loader->KeyName(modId, connectSetting, binding, sizeof binding);
    const int targetRow = nearest ? timer.Row(nearest->id) : -1;
    MLCard card{};
    card.title = "Field lead";
    card.state = status;
    if (splice) {
        card.keys = 1;
        card.key[0] = binding;
        card.what[0] = "Join next spool";
        if (attach && ExtendLead(extension)) loader->Toast("Spools joined. Continue with the free end.");
    } else if (nearest) {
        card.keys = 1;
        card.key[0] = binding;
        char action[64]{};
        snprintf(action, sizeof action, "%s %s", targetRow == wiring.lead ? "Detach from" : "Connect to",
                 blasting::ChargeName(nearest->kind));
        card.what[0] = action;
        if (attach) ConnectCharge(*nearest, true);
        loader->Card(&card);
        return;
    } else {
        card.hint = "Walk up to a charge or a spare spool. Return to the box to plug in.";
    }
    loader->Card(&card);
}

void OnFrame(uintptr_t site) {
    StateLock guard;
    if (!guard.held) return;
    sirenHeldThisFrame = false;
    if (!blasting::native::SinglePlayer(site) || site != currentSite || loader->Session(nullptr)) {
        cabParkingStatus = -1;
        cabTerminalRequested.store(false, std::memory_order_relaxed);
        warningSiren.SetHeld(false);
        return;
    }
    MLImGui frame{};
    if (!loader->ImGui(&frame)) {
        warningSiren.SetHeld(false);
        return;
    }
    paper::Begin(frame);
    cabParkingStatus = truckParkingReady && InTruckCab(site) ? TruckParkingBrakeSet(site, ConsoleTruck()) : -1;
    const auto& io = ImGui::GetIO();
    wireAim = {};
    const auto& viewport = *ImGui::GetMainViewport();
    if (viewport.Size.x > 0 && viewport.Size.y > 0) {
        wireViewAspect = viewport.Size.x / viewport.Size.y;
        const ImVec2 cursor{io.MousePos.x - viewport.Pos.x, io.MousePos.y - viewport.Pos.y};
        if (!io.WantCaptureMouse && cursor.x >= 0 && cursor.y >= 0 && cursor.x < viewport.Size.x && cursor.y < viewport.Size.y)
            wireAim = {2 * cursor.x / viewport.Size.x - 1, 1 - 2 * cursor.y / viewport.Size.y};
    }
    hasPosition = loader->PlayerPos(site, playerPosition) != 0
        && std::isfinite(playerPosition[0]) && std::isfinite(playerPosition[1]) && std::isfinite(playerPosition[2]);
    blasting::Vec3 station;
    atStation = open && hasPosition && blasting::native::NearbyStation(*loader, site, playerPosition, station);
    if (open && boxOpenedFromWorld && !AtBox()) open = false;
    if (openCrate >= 0 && (!hasPosition || !CrateInReach(openCrate, playerPosition)
        || !blasting::native::OnFoot(site, loader->game))) openCrate = -1;
    if (howitzerPanel >= 0 && (!hasPosition || !NearbyHowitzerPanel(site, howitzerPanel, playerPosition)
        || !blasting::native::OnFoot(site, loader->game))) howitzerPanel = -1;
    const bool cabKey = CabComputerKeyPressed(io);
    const bool cabRequest = cabTerminalRequested.exchange(false, std::memory_order_relaxed);
    if ((cabKey || cabRequest) && InTruckCab(site)) {
        if (!open && !io.WantTextInput) OpenCabTerminal(site);
    } else if (Pressed(toggleSetting, "Ctrl+K", ImGuiKey_K)) {
        openCrate = -1;
        howitzerPanel = -1;
        open = !open;
        boxOpenedFromWorld = false;
        if (open && InTruckCab(site)) {
            open = SelectBox(truckDetonator);
            boxOpenedFromWorld = open;
        } else if (open && hasPosition && blasting::native::OnFoot(site, loader->game)) {
            SelectBox(BoxInReach(playerPosition));
        }
        if (open && activeBoxSlot == truckDetonator) {
            open = AtBox();
            boxOpenedFromWorld = open;
        }
    }
    if (CanCaptureSpoolClick(site) && !io.WantTextInput) {
        if (Pressed(wireGroupSetting, "Tab", ImGuiKey_Tab)) CycleWireGroup();
        ShowWireGroup();
    }
    if (!open || activeBoxSlot != truckDetonator) airCommandOpen = false;
    HandleFieldClick(site, io);
    FieldConnection(Pressed(connectSetting, "Ctrl+L", ImGuiKey_L));
    if (howitzerPanel >= 0) {
        DrawHowitzerControls();
    } else if (openCrate >= 0) {
        const float scale = paper::S();
        ImGui::SetNextWindowSize(ImVec2(480 * scale, 170 * scale), ImGuiCond_Always);
        if (ImGui::Begin("##dirt_town_supply_crate", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                         | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) DrawCrate();
        ImGui::End();
    } else if (open) {
        const float scale = paper::S();
        constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking;
        if (activeBoxSlot == truckDetonator) {
            ImGui::SetNextWindowSize(ImVec2(808 * scale, 630 * scale), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSizeConstraints(ImVec2(715 * scale, 540 * scale), ImVec2(1020 * scale, 740 * scale));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(28, 34, 27, 255));
            ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(74, 82, 65, 255));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * scale, 14 * scale));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * scale);
            if (ImGui::Begin("##dirt_town_m923_console", nullptr, flags)) DrawTruckConsole();
            ImGui::End();
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(2);
        } else if (timer.box == blasting::Box::Plunger) {
            ImGui::SetNextWindowSize(ImVec2(410 * scale, 424 * scale), ImGuiCond_Always);
            if (ImGui::Begin("##dirt_town_blasting_plunger", nullptr, flags | ImGuiWindowFlags_NoResize)) DrawPlunger();
            ImGui::End();
        } else {
            ImGui::SetNextWindowSize(ImVec2(715 * scale, 508 * scale), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSizeConstraints(ImVec2(660 * scale, 495 * scale), ImVec2(1000 * scale, 720 * scale));
            if (ImGui::Begin("##dirt_town_blasting_panel", nullptr, flags)) DrawDigitalDetonator();
            ImGui::End();
        }
    }
    DrawWorldWires(site);
    DrawHowitzerFlight();
    if (!open && activeBoxSlot == truckDetonator && !timer.requested) timer.armed = false;
    warningSiren.SetHeld(open && sirenHeldThisFrame);
    loader->FreeMouse(modId, open || openCrate >= 0 || howitzerPanel >= 0);
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    loader = MLBind();
    if (loader && loader->version >= 5) {
        supported = loader->game_id && std::strcmp(loader->game_id, "8bc760ee0dcf") == 0
            && blasting::native::Matches(loader->game);
        worldWiresReady = supported && blasting::native::WorldViewMatches(loader->game);
        solidRayReady = worldWiresReady && blasting::native::SolidRayMatches(loader->game);
        const bool frame = loader->Subscribe(modId, ML_FRAME, reinterpret_cast<void*>(&OnFrame)) != 0;
        void* original = nullptr;
        const bool rockStep = supported && frame
            && loader->HookCall(modId, 0x11b402c, 0xda0920, reinterpret_cast<void*>(&RunRockStep), &original);
        stockRockStep = reinterpret_cast<RockStep>(original);
        supported = rockStep;
        void* avatar = nullptr;
        const bool arms = supported && worldWiresReady && blasting::native::SceneGearMatches(loader->game)
            && loader->HookCall(modId, 0xdd03a6, 0x640c00, reinterpret_cast<void*>(&SolveAvatarPose), &avatar);
        stockAvatarPose = reinterpret_cast<AvatarPoseStep>(avatar);
        sceneGearReady = arms;
        supplyQuotaReady = sceneGearReady && HookSupplyQuota();
        truckAnimationReady = sceneGearReady && HookTruckAnimation();
        truckParkingReady = sceneGearReady && TruckParkingMatches(loader->game);
        const bool cabControlClick = truckAnimationReady && HookTruckControlClick();
        truckAugerReady = truckAnimationReady && blasting::native::AugerMatches(loader->game);
        surplusReady = sceneGearReady && blasting::native::SurplusMatches(loader->game);
        bodyKickReady = surplusReady && blasting::native::BodyKickMatches(loader->game);
        ragdollReady = surplusReady && blasting::native::RagdollMatches(loader->game);
        boulderControlsReady = surplusReady && HookBoulderControls();
        howitzerReady = boulderControlsReady && truckAnimationReady && worldWiresReady;
        towAttachReady = supported && blasting::native::TowAttachMatches(loader->game) && HookTowInput();
        const bool mouseWiring = boulderControlsReady && HookSpoolMouse();
        const bool treeShock = surplusReady && HookTreeShock();
        strikeMapReady = surplusReady && worldWiresReady && HookStrikeMap();
        loader->Log(modId, supported ? "live charge adapter ready" : "live charge adapter unavailable");
        loader->Log(modId, worldWiresReady ? "world cable camera and terrain bindings ready"
                                         : "world cable camera and terrain bindings unavailable");
        loader->Log(modId, solidRayReady ? "world cable solid-body occlusion ready" : "world cable solid-body occlusion unavailable");
        loader->Log(modId, towAttachReady ? "native tow chain mouse routing ready" : "native tow chain mouse routing unavailable");
        loader->Log(modId, sceneGearReady ? "native field gear binding ready" : "native field gear binding unavailable");
        loader->Log(modId, supplyQuotaReady ? "loose supply depot exemption ready" : "loose supply depot exemption unavailable");
        loader->Log(modId, truckAugerReady ? "truck auger terrain and crane bindings ready"
                                           : "truck auger terrain and crane bindings unavailable");
        loader->Log(modId, cabControlClick ? "truck controls click binding ready" : "truck controls click binding unavailable");
        loader->Log(modId, truckParkingReady ? "native truck parking brake readout ready" : "native truck parking brake readout unavailable");
        loader->Log(modId, surplusReady ? "surplus surface blast binding ready" : "surplus surface blast binding unavailable");
        loader->Log(modId, bodyKickReady ? "blast body launch ready" : "blast body launch unavailable");
        loader->Log(modId, treeShock ? "shock wave tree rendering ready" : "shock wave tree rendering unavailable");
        loader->Log(modId, strikeMapReady ? "Escape map flyover planning ready" : "Escape map flyover planning unavailable");
        loader->Log(modId, ragdollReady ? "blast walker ragdoll ready" : "blast walker ragdoll unavailable");
        loader->Log(modId, boulderControlsReady ? "stock boulder action bridge ready" : "stock boulder action bridge unavailable");
        loader->Log(modId, mouseWiring ? "stock left-click wiring ready" : "stock left-click wiring unavailable");
    }
    return TRUE;
}
