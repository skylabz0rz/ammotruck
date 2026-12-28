// The truck render script samples both tools from the simulation's unload cycle.
constexpr uintptr_t luaPushNumber = 0x191f300;
constexpr uintptr_t luaCheckNumber = 0x1923660;
constexpr uintptr_t luaSetField = 0x191da10;
constexpr uintptr_t luaPushClosure = 0x191f6a0;
using ScriptSandbox = void (*)(void*);
ScriptSandbox stockScriptSandbox = nullptr;

const blasting::SceneGear& ConsoleTruck() {
    return activeBoxSlot == truckDetonator ? boxObject : parkedBoxes[truckDetonator].object;
}

bool TruckParkingMatches(const uint8_t* game) {
    // The native brake command reads this latch and logs it as released when it is 1.
    constexpr uint8_t read[]{0x0f, 0xb6, 0x81, 0xe9, 0x05, 0x00, 0x00};
    constexpr uint8_t toggle[]{0x88, 0x81, 0xe9, 0x05, 0x00, 0x00, 0x75, 0x32};
    return std::memcmp(game + 0x3d8029, read, sizeof read) == 0
        && std::memcmp(game + 0x3d8098, toggle, sizeof toggle) == 0;
}

bool TruckParkingBrakeSet(uintptr_t site, const blasting::SceneGear& truck) {
    if (!truckParkingReady || !site || !truck.name[0]) return false;
    __try {
        if (truck.index >= blasting::native::MachineCount(site)) return false;
        const auto machine = blasting::native::MachineAt(site, truck.index);
        char name[sizeof truck.name]{};
        return blasting::native::GearRoot(*loader, machine) && loader->MachineName(machine, name, sizeof name)
            && std::strcmp(name, truck.name) == 0 && blasting::native::Read<uint8_t>(machine + 0x5e9) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int TruckDoorOpening(void* state) {
    const auto number = reinterpret_cast<double (*)(void*, int)>(loader->game + luaCheckNumber);
    const double x = number(state, 1);
    const double z = number(state, 2);
    StateLock guard;
    if (!guard.held) return 0;
    blasting::HoistPose pose;
    blasting::AugerPose auger;
    if (truckUnload.order != Supply::None
        && std::hypot(x - truckUnload.truck.origin.x, z - truckUnload.truck.origin.z) < .55) {
        pose = truckUnload.pose;
        auger = truckUnload.auger;
    }
    const auto push = reinterpret_cast<void (*)(void*, double)>(loader->game + luaPushNumber);
    push(state, pose.opening);
    push(state, pose.travel);
    push(state, pose.payout);
    push(state, auger.reach);
    push(state, auger.fold);
    push(state, auger.plunge);
    push(state, auger.spin);
    return 7;
}

int RequestCabTerminal(void*) {
    cabTerminalRequested.store(true, std::memory_order_relaxed);
    return 0;
}

void PublishHowitzerModelPoses() {
    AcquireSRWLockExclusive(&howitzerModelLock);
    for (size_t i = 0; i < howitzers.size(); ++i) {
        const auto& gun = howitzers[i];
        howitzerModelPoses[i] = {gun.trailer.origin, gun.barrelTraverse, gun.RenderLoft(charges.tick),
                                 gun.RecoilStroke(charges.tick), gun.trailer.name[0] != 0};
    }
    ReleaseSRWLockExclusive(&howitzerModelLock);
}

bool FindHowitzerModelPose(blasting::Vec3 origin, HowitzerModelPose& out) {
    double nearest = 1.45;
    AcquireSRWLockShared(&howitzerModelLock);
    for (const auto& pose : howitzerModelPoses) {
        if (!pose.present) continue;
        const auto offset = origin - pose.origin;
        const double distance = std::hypot(offset.x, offset.z) + .42 * std::abs(offset.y);
        if (!std::isfinite(distance) || distance >= nearest) continue;
        nearest = distance;
        out = pose;
    }
    ReleaseSRWLockShared(&howitzerModelLock);
    return out.present;
}

int ReadHowitzerPose(void* state) {
    const auto number = reinterpret_cast<double (*)(void*, int)>(loader->game + luaCheckNumber);
    const blasting::Vec3 origin{number(state, 1), number(state, 2), number(state, 3)};
    HowitzerModelPose pose;
    if (!FindHowitzerModelPose(origin, pose)) return 0;
    const auto push = reinterpret_cast<void (*)(void*, double)>(loader->game + luaPushNumber);
    push(state, pose.yaw);
    push(state, pose.pitch);
    push(state, pose.stroke);
    return 3;
}

void InstallTruckScriptBindings(void* state) {
    using PushClosure = void (*)(void*, int (*)(void*), const char*, int, void*);
    const auto push = reinterpret_cast<PushClosure>(loader->game + luaPushClosure);
    const auto set = reinterpret_cast<void (*)(void*, int, const char*)>(loader->game + luaSetField);
    push(state, &TruckDoorOpening, "dtb_truck_door_opening", 0, nullptr);
    set(state, ML_LUA_GLOBALSINDEX, "dtb_truck_door_opening");
    push(state, &RequestCabTerminal, "dtb_truck_open_terminal", 0, nullptr);
    set(state, ML_LUA_GLOBALSINDEX, "dtb_truck_open_terminal");
    push(state, &ReadHowitzerPose, "dtb_howitzer_pose", 0, nullptr);
    set(state, ML_LUA_GLOBALSINDEX, "dtb_howitzer_pose");
    stockScriptSandbox(state);
}

bool HookTruckAnimation() {
    const auto* image = loader->game;
    constexpr uint8_t check[]{0x56, 0x53, 0x48, 0x83, 0xec, 0x38};
    constexpr uint8_t push[]{0x48, 0x83, 0xec, 0x38, 0x4c, 0x8b, 0x49, 0x20};
    constexpr uint8_t closure[]{0x55, 0x57, 0x56, 0x53, 0x48, 0x83, 0xec, 0x48};
    constexpr uint8_t set[]{0x57, 0x56, 0x53, 0x48, 0x83, 0xec, 0x30};
    if (std::memcmp(image + luaCheckNumber, check, sizeof check) || std::memcmp(image + luaPushNumber, push, sizeof push)
        || std::memcmp(image + luaPushClosure, closure, sizeof closure) || std::memcmp(image + luaSetField, set, sizeof set)) return false;
    void* original = nullptr;
    const bool attached = loader->HookCall(modId, 0x42b61d, 0x1933c30,
                                           reinterpret_cast<void*>(&InstallTruckScriptBindings), &original) != 0;
    stockScriptSandbox = reinterpret_cast<ScriptSandbox>(original);
    return attached;
}
