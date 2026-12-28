using blasting::native::BoulderAction;
using blasting::native::ContextAction;
using blasting::native::ContextActions;
using blasting::native::GameString;
using blasting::native::FieldAction;

using FindActions = ContextActions* (*)(ContextActions*, uintptr_t);
using DoAction = bool (*)(uintptr_t, const ContextAction*);
using CarryHint = GameString* (*)(GameString*, uintptr_t, const GameString*);
FindActions stockFindActions = nullptr;
DoAction stockDoAction = nullptr;
CarryHint stockCarryHint = nullptr;
using ToolCheck = bool (*)(uintptr_t);
ToolCheck stockMouseToolCheck = nullptr;
ToolCheck stockBoundToolCheck = nullptr;
ToolCheck stockBoundTowCheck = nullptr;
std::atomic<uintptr_t> stockTowInputSite{0};
float wireViewAspect = 16.0f / 9.0f;
ImVec2 wireAim{};
bool spoolClickQueued = false;
bool spoolMouseWasDown = false;
bool towAttachReady = false;

bool CanUseBombAction(uintptr_t site) {
    const auto selected = blasting::native::SelectedStockTool(site);
    if (selected == blasting::native::StockTool::Stakes || selected == blasting::native::StockTool::Flags) return false;
    return boulderControlsReady && available && site == currentSite && !open && openCrate < 0 && howitzerPanel < 0
        && blasting::native::SinglePlayer(site) && !loader->Session(nullptr)
        && blasting::native::OnFoot(site, loader->game) && !blasting::native::StockBoulderHeld(site)
        && !blasting::native::StockTowAction(site);
}

bool CanCaptureSpoolClick(uintptr_t site) {
    if (!HoldingSpool()) return false;
    const auto selected = blasting::native::SelectedStockTool(site);
    return (selected == blasting::native::StockTool::None || selected == blasting::native::StockTool::Dynamite)
        && CanUseBombAction(site) && blasting::native::Read<int>(site + 0x23e4) < 0;
}

size_t AimBomb(uintptr_t site) {
    double player[3]{};
    if (!loader->PlayerPos(site, player)) return surplus.size();
    const float yaw = blasting::native::CameraYaw(site);
    const blasting::Vec3 front{std::sin(yaw), 0, -std::cos(yaw)};
    size_t best = surplus.size();
    double score = 3.0;
    for (size_t i = 0; i < surplus.size(); ++i) {
        if (!surplus[i].id.key || bombMotion[i].dropTick >= 0) continue;
        const auto& p = surplus[i].pos;
        const blasting::Vec3 offset{p[0] - player[0], 0, p[2] - player[2]};
        const double distance = offset.Length();
        const double along = offset.x * front.x + offset.z * front.z;
        const double radius = blasting::GearRadius(GearKind::Bomb, surplus[i].kind);
        if (distance > 1.45 + radius || std::abs(p[1] - player[1]) > 1.1
            || (distance > radius && along < distance * 0.68)) continue;
        const double candidate = distance - radius + (distance - along) * 2;
        if (candidate < score) {
            score = candidate;
            best = i;
        }
    }
    return best;
}

size_t BombForAction(const ContextAction& action) {
    const auto entry = std::find_if(surplus.begin(), surplus.end(), [&](const auto& bomb) {
        return bomb.id.key && static_cast<int32_t>(bomb.id.key) == action.object;
    });
    return static_cast<size_t>(entry - surplus.begin());
}

ContextAction FieldOption(FieldAction action) {
    return {BoulderAction::PickUp, {}, {-1, -1, -1}, -1, static_cast<int32_t>(action)};
}

const blasting::Charge* WireTarget(const double (&player)[3]) {
    const blasting::Charge* nearest = nullptr;
    double range = blasting::Wiring::reachSquared;
    for (size_t i = 0; i < charges.count; ++i) {
        const auto& charge = charges.charges[i];
        const int assigned = timer.Row(charge.id);
        if (assigned >= 0 || WiredElsewhere(charge.id)) continue;
        const double distance = blasting::Wiring::DistanceSquared(charge.pos, player);
        if (distance <= range) {
            nearest = &charge;
            range = distance;
        }
    }
    return nearest;
}

struct PlugTarget {
    int slot = -1;
    int row = -1;
};

PlugTarget HeldLeadSocket(const double (&player)[3], int preferred = -1) {
    if (!HoldingSpool() || timer.Busy()) return {};
    const auto& spool = spools[carried.index];
    if (spool.row < 0 || static_cast<size_t>(spool.row) >= timer.lines.size()
        || spool.boxSlot >= static_cast<int>(parkedBoxes.size())) return {};
    const auto& source = spool.boxSlot < 0 || spool.boxSlot == activeBoxSlot ? timer : parkedBoxes[spool.boxSlot].timer;
    if (source.Busy() || source.lines[spool.row].connected || !source.Counts(charges)[spool.row]) return {};
    const int slot = preferred >= 0 ? preferred : BoxInReach(player);
    if (slot < 0 || slot >= static_cast<int>(parkedBoxes.size())) return {};
    if (slot == activeBoxSlot) {
        if (!ActiveBoxInReach(player)) return {};
    } else {
        const auto& box = parkedBoxes[slot];
        if (!box.wiring.boxPlaced || (slot == truckDetonator ? !AtTruckPanel(box.object, player)
                                                            : !box.wiring.AtBox(player))) return {};
    }
    if (slot == spool.boxSlot) return {slot, spool.row};
    const auto& target = slot == activeBoxSlot ? timer : parkedBoxes[slot].timer;
    if (target.Busy()) return {};
    const auto counts = target.Counts(charges);
    auto free = [&](int row) {
        return !counts[row] && !target.lines[row].connected && std::none_of(spools.begin(), spools.end(),
            [&](const auto& candidate) { return candidate.id && candidate.row == row && candidate.boxSlot == slot; });
    };
    if (free(spool.row)) return {slot, spool.row};
    for (int row = 0; row < static_cast<int>(target.lines.size()); ++row) {
        if (target.lines[row].wire == source.lines[spool.row].wire && free(row)) return {slot, row};
    }
    for (int row = 0; row < static_cast<int>(target.lines.size()); ++row) {
        if (free(row)) return {slot, row};
    }
    return {};
}

bool PlugHeldLead(const double (&player)[3], int preferred = -1) {
    const auto target = HeldLeadSocket(player, preferred);
    if (target.slot < 0) return false;
    const auto held = spools[carried.index];
    if (held.boxSlot != target.slot) {
        struct Link { uint64_t order; blasting::ChargeId charge; size_t spoolIndex; };
        std::array<Link, blasting::SiteCharges::limit + spools.size()> links{};
        size_t count = 0;
        auto& source = held.boxSlot < 0 || held.boxSlot == activeBoxSlot ? timer : parkedBoxes[held.boxSlot].timer;
        for (size_t i = 0; i < charges.count; ++i) {
            const auto id = charges.charges[i].id;
            if (source.Row(id) == held.row) links[count++] = {source.Order(id), id, spools.size()};
        }
        for (size_t i = 0; i < spools.size(); ++i) {
            const auto& spool = spools[i];
            if (spool.id && spool.row == held.row && spool.boxSlot == held.boxSlot)
                links[count++] = {spool.order, {}, i};
        }
        std::sort(links.begin(), links.begin() + count, [](const Link& a, const Link& b) { return a.order < b.order; });
        auto& destination = target.slot == activeBoxSlot ? timer : parkedBoxes[target.slot].timer;
        for (size_t i = 0; i < count; ++i) {
            const auto& link = links[i];
            if (link.spoolIndex == spools.size()) {
                source.Assign(link.charge, -1);
                destination.Assign(link.charge, target.row);
            } else {
                auto& spool = spools[link.spoolIndex];
                spool.boxSlot = target.slot;
                spool.row = target.row;
                if (spool.order) spool.order = destination.NextConnectionOrder();
            }
        }
        auto& oldWiring = held.boxSlot < 0 || held.boxSlot == activeBoxSlot ? wiring : parkedBoxes[held.boxSlot].wiring;
        if (oldWiring.lead == held.row) oldWiring.lead = -1;
        for (auto& span : spans) {
            if (span.boxSlot == held.boxSlot && span.row == held.row) {
                span.boxSlot = target.slot;
                span.row = target.row;
            }
        }
    }
    if (!SelectBox(target.slot)) return false;
    PlugLead(static_cast<size_t>(target.row));
    char confirmation[80]{};
    snprintf(confirmation, sizeof confirmation, "Lead plugged into group %d (%s).",
             target.row + 1, timer.lines[target.row].label);
    loader->Toast(confirmation);
    loader->Log(modId, "wired row %d plugged into detonator", target.row + 1);
    return true;
}

double WireAimScore(const blasting::native::WorldView& view, const blasting::Charge& charge, double aspect, ImVec2 aim) {
    using blasting::Vec3;
    double best = 1.0;
    const auto score = [&](Vec3 point, double radius) {
        const auto projected = view.Project(point);
        if (projected.w <= 0.09) return;
        const double tolerance = std::max(0.037, radius / projected.w);
        const double distance = std::hypot((projected.x / projected.w - aim.x) * aspect,
                                           projected.y / projected.w - aim.y);
        best = std::min(best, distance / tolerance);
    };
    if (charge.kind == ChargeKind::Stock) {
        score(Vec3::From(charge.pos) + Vec3{0, 0.08, 0}, 0.15);
    } else {
        const auto bomb = std::find_if(surplus.begin(), surplus.end(), [&](const auto& item) { return item.id == charge.id; });
        if (bomb == surplus.end()) return best;
        const auto& object = bombMotion[bomb - surplus.begin()].object;
        const double radius = blasting::BombBodyRadius(charge.kind);
        const double length = blasting::BombBodyLength(charge.kind);
        score(blasting::BombNose(object, charge.kind), radius);
        for (double along : {-0.45, -0.22, 0.0, 0.23, 0.46}) {
            score(object.Point({0, radius, length * along}), radius * 1.45);
        }
    }
    return best;
}

const blasting::Charge* AimWireTarget(const blasting::native::WorldView& view, const double (&player)[3],
                                     double aspect, ImVec2 aim) {
    const blasting::Charge* closest = nullptr;
    double best = 1;
    for (size_t i = 0; i < charges.count; ++i) {
        const auto& charge = charges.charges[i];
        if (blasting::Wiring::DistanceSquared(charge.pos, player) > blasting::Wiring::reachSquared) continue;
        const double score = WireAimScore(view, charge, aspect, aim);
        if (score < best) {
            best = score;
            closest = &charge;
        }
    }
    return closest;
}

bool WireByClick(const blasting::Charge& charge) {
    if (!HoldingSpool() || timer.Busy()) return false;
    const auto& spool = spools[carried.index];
    if (spool.row >= 0 && spool.boxSlot != activeBoxSlot) return false;
    if (WiredElsewhere(charge.id)) return false;
    const int assigned = timer.Row(charge.id);
    if (assigned >= 0) return false;
    if (wiring.lead < 0 || spool.row != wiring.lead) {
        const int row = AvailableWireRow();
        if (row < 0) {
            loader->Toast("No free lead. Choose a row at the detonator.");
            return false;
        }
        TakeLead(static_cast<size_t>(row));
    }
    if (!ConnectCharge(charge, false)) return false;
    loader->Log(modId, "wired %s to row %d", blasting::ChargeName(charge.kind), wiring.lead + 1);
    return true;
}

bool MouseToolWithSpool(uintptr_t site) {
    StateLock guard;
    if (!guard.held || !CanCaptureSpoolClick(site)) return stockMouseToolCheck(site);
    spoolClickQueued = true;
    return false;
}

bool BoundToolWithSpool(uintptr_t site) {
    StateLock guard;
    if (guard.held && CanCaptureSpoolClick(site)) {
        spoolClickQueued = true;
        return false;
    }
    return stockBoundToolCheck(site);
}

bool TrackBoundTowInput(uintptr_t site) {
    const bool stockTow = stockBoundTowCheck(site);
    if (stockTow) stockTowInputSite.store(site, std::memory_order_relaxed);
    return stockTow;
}

void HandleFieldClick(uintptr_t site, const ImGuiIO& io) {
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    const bool mouseDown = foregroundPid == GetCurrentProcessId() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool mousePressed = mouseDown && !spoolMouseWasDown;
    const bool pressed = spoolClickQueued || mousePressed;
    const bool stockTowRouted = stockTowInputSite.exchange(0, std::memory_order_relaxed) == site;
    spoolMouseWasDown = mouseDown;
    spoolClickQueued = false;
    if (!pressed || foregroundPid != GetCurrentProcessId() || open || openCrate >= 0 || io.WantCaptureMouse
        || blasting::native::Read<int>(site + 0x23e4) >= 0) return;
    if (stockTowRouted || blasting::native::StockTowAction(site)) {
        if (towAttachReady && mousePressed && !stockTowRouted && blasting::native::OnFoot(site, loader->game)
            && blasting::native::AttachStockTow(loader->game, site))
            loader->Log(modId, "left click forwarded to native chain attachment");
        return;
    }
    if (!CanCaptureSpoolClick(site)) return;

    double player[3]{};
    if (!loader->PlayerPos(site, player)) return;
    const auto nearestPlug = HeldLeadSocket(player);
    const blasting::Charge* target = nullptr;
    blasting::native::WorldView view;
    if (blasting::native::CurrentView(loader->game, site, wireViewAspect, view)) {
        int aimedSlot = -1;
        double bestAim = 1;
        for (int slot = 0; slot < static_cast<int>(parkedBoxes.size()); ++slot) {
            if (HeldLeadSocket(player, slot).slot < 0) continue;
            const auto& box = slot == activeBoxSlot ? boxObject : parkedBoxes[slot].object;
            const auto screen = view.Project(box.Point(slot == truckDetonator
                ? blasting::truckConsoleAnchor : blasting::Vec3{0, 0.20, 0}));
            if (screen.w <= .09) continue;
            const double distance = std::hypot((screen.x / screen.w - wireAim.x) * wireViewAspect,
                                               screen.y / screen.w - wireAim.y) / std::max(.04, .38 / screen.w);
            if (distance < bestAim) {
                bestAim = distance;
                aimedSlot = slot;
            }
        }
        if (aimedSlot >= 0 && PlugHeldLead(player, aimedSlot)) return;
        target = AimWireTarget(view, player, wireViewAspect, wireAim);
    }
    if (target) {
        WireByClick(*target);
    } else if (nearestPlug.slot >= 0) {
        PlugHeldLead(player, nearestPlug.slot);
    } else if (const auto* nearby = WireTarget(player)) {
        const auto alone = std::count_if(charges.charges.begin(), charges.charges.begin() + charges.count, [&](const auto& charge) {
            return blasting::Wiring::DistanceSquared(charge.pos, player) <= blasting::Wiring::reachSquared;
        }) == 1;
        if (alone) WireByClick(*nearby);
    }
}

bool HookSpoolMouse() {
    void* mouse = nullptr;
    void* bound = nullptr;
    const bool direct = loader->HookCall(modId, 0x973631, 0x93ac50, reinterpret_cast<void*>(&MouseToolWithSpool), &mouse);
    stockMouseToolCheck = reinterpret_cast<ToolCheck>(mouse);
    const bool binding = loader->HookCall(modId, 0x9672b3, 0x93ac50, reinterpret_cast<void*>(&BoundToolWithSpool), &bound);
    stockBoundToolCheck = reinterpret_cast<ToolCheck>(bound);
    return direct && binding;
}

bool HookTowInput() {
    void* original = nullptr;
    if (!loader->HookCall(modId, 0x967281, 0xe19030, reinterpret_cast<void*>(&TrackBoundTowInput), &original)) return false;
    stockBoundTowCheck = reinterpret_cast<ToolCheck>(original);
    return true;
}

ContextAction WireOption(const double (&player)[3], uintptr_t site) {
    if (!HoldingSpool() || timer.Busy()) return {};
    auto plug = HeldLeadSocket(player, truckDetonator);
    if (plug.slot < 0) plug = HeldLeadSocket(player);
    if (plug.slot >= 0) {
        auto action = FieldOption(FieldAction::PlugWire);
        action.object = plug.slot;
        return action;
    }
    if (spools[carried.index].row >= 0 && spools[carried.index].boxSlot != activeBoxSlot) return {};
    const auto* charge = WireTarget(player);
    const bool hasLead = wiring.lead >= 0 && spools[carried.index].row == wiring.lead;
    if (!charge && !hasLead && blasting::native::DynamiteSlotSelected(site)) {
        const int row = AvailableWireRow();
        if (row < 0) return {};
        auto action = FieldOption(FieldAction::DeployWire);
        action.object = row;
        return action;
    }
    const auto splice = NearbySpool(player, true);
    if (hasLead && splice.kind == GearKind::Spool && (!charge ||
        blasting::Wiring::DistanceSquared(spools[splice.index].pos, player)
            < blasting::Wiring::DistanceSquared(charge->pos, player))) {
        auto action = FieldOption(FieldAction::JoinSpool);
        action.object = static_cast<int32_t>(splice.index);
        std::memcpy(action.other, &spools[splice.index].id, sizeof spools[splice.index].id);
        return action;
    }
    if (!charge) return {};
    auto action = FieldOption(FieldAction::AttachWire);
    std::memcpy(action.other, &charge->id.key, sizeof charge->id.key);
    action.other[2] = charge->id.serial;
    return action;
}

ContextActions* FindWithBombs(ContextActions* result, uintptr_t site) {
    ContextActions* actions = stockFindActions(result, site);
    StateLock guard;
    if (!guard.held || !CanUseBombAction(site) || !actions) return actions;
    const size_t originalCount = actions->count;
    if (originalCount > 64 || actions->capacity < originalCount || (originalCount && !actions->first)) return actions;
    const bool dropping = carried.kind == GearKind::Bomb;
    std::array<ContextAction, 7 + supplyCrates.size()> added{};
    size_t count = 0;
    double player[3]{};
    if (dropping) {
        if (bombCarryStage != BombCarryStage::Holding) return actions;
        added[count++] = {BoulderAction::Drop, {}, {-1, -1, -1},
                          static_cast<int32_t>(surplus[carried.index].id.key), blasting::native::bombCarryTag};
    } else if (loader->PlayerPos(site, player)) {
        const int gunSlot = NearestHowitzerPanel(site, player);
        if (gunSlot >= 0) {
            const auto& gun = howitzers[gunSlot];
            const bool loading = carried.kind == GearKind::Round && !gun.loaded && gun.round < 0
                && gun.Still(charges.tick) && gun.Laid() && !gun.Recovering(charges.tick);
            added[count] = FieldOption(loading ? FieldAction::LoadHowitzer : FieldAction::OpenHowitzer);
            added[count++].object = gunSlot;
        }
        const int nearbyBox = BoxInReach(player);
        const bool canOpenBox = nearbyBox >= 0 && carried.kind != GearKind::Box
            && (nearbyBox == activeBoxSlot || !timer.Busy());
        const auto wire = WireOption(player, site);
        if (blasting::native::IsFieldAction(wire.tag)) added[count++] = wire;
        if (carried.kind == GearKind::None && !timer.Busy() && bombCarryStage == BombCarryStage::Idle) {
            const auto target = AimBomb(site);
            const auto spool = NearbySpool(player);
            const int nearRound = NearbyRound(player);
            if (nearRound >= 0) {
                added[count] = FieldOption(FieldAction::PickUpRound);
                added[count++].object = nearRound;
            }
            if (target < surplus.size()) {
                added[count++] = {BoulderAction::PickUp, {}, {-1, -1, -1},
                                  static_cast<int32_t>(surplus[target].id.key), blasting::native::bombCarryTag};
            }
            if (spool.kind == GearKind::Spool) {
                auto pickup = FieldOption(FieldAction::PickUpSpool);
                pickup.object = static_cast<int32_t>(spool.index);
                std::memcpy(pickup.other, &spools[spool.index].id, sizeof spools[spool.index].id);
                added[count++] = pickup;
            }
            if (canOpenBox) {
                auto openBox = FieldOption(FieldAction::OpenBox);
                openBox.object = nearbyBox;
                const auto& position = nearbyBox == activeBoxSlot ? wiring.boxPosition : parkedBoxes[nearbyBox].wiring.boxPosition;
                const double boxDistance = blasting::Wiring::DistanceSquared(position, player);
                if (!count || (target == surplus.size() && spool.kind == GearKind::Spool
                    && boxDistance < blasting::Wiring::DistanceSquared(spools[spool.index].pos, player))) {
                    std::move_backward(added.begin(), added.begin() + count, added.begin() + count + 1);
                    added[0] = openBox;
                    ++count;
                } else {
                    added[count++] = openBox;
                }
                if (nearbyBox != truckDetonator) {
                    added[count] = FieldOption(FieldAction::PickUpBox);
                    added[count++].object = nearbyBox;
                }
            }
        } else {
            if (canOpenBox) {
                added[count] = FieldOption(FieldAction::OpenBox);
                added[count++].object = nearbyBox;
            }
            if (carried.kind == GearKind::Box || carried.kind == GearKind::Spool || carried.kind == GearKind::Round) {
                added[count] = FieldOption(FieldAction::SetDownGear);
                added[count].action = BoulderAction::Drop;
                added[count].other[0] = static_cast<int32_t>(carried.kind);
                added[count++].object = static_cast<int32_t>(carried.index);
            }
        }
        for (size_t i = 0; i < supplyCrates.size(); ++i) {
            if (CrateInReach(static_cast<int>(i), player)) {
                added[count] = FieldOption(FieldAction::OpenCrate);
                added[count++].object = static_cast<int>(i);
            }
        }
    }
    if (!count) return actions;
    const size_t kept = dropping ? 0 : originalCount;
    const size_t bytes = (kept + count) * sizeof(ContextAction);
    if (actions->capacity >= kept + count) {
        if (kept) std::memmove(actions->first + count, actions->first, kept * sizeof(ContextAction));
        std::memcpy(actions->first, added.data(), count * sizeof(ContextAction));
        actions->count = kept + count;
    } else {
        using Allocate = void* (*)(size_t);
        using Free = void (*)(void*);
        auto allocate = reinterpret_cast<Allocate>(loader->game + 0x1cfa9f0);
        auto release = reinterpret_cast<Free>(loader->game + 0x1cfa970);
        auto* entries = static_cast<ContextAction*>(allocate(bytes));
        if (!entries) return actions;
        std::memcpy(entries, added.data(), count * sizeof(ContextAction));
        if (kept) std::memcpy(entries + count, actions->first, kept * sizeof(ContextAction));
        if (actions->first) release(actions->first);
        *actions = {entries, kept + count, kept + count};
    }
    return actions;
}

bool DoFieldAction(uintptr_t site, const ContextAction& action) {
    double player[3]{};
    if (!loader->PlayerPos(site, player)) return false;
    const auto kind = static_cast<FieldAction>(action.tag);
    switch (kind) {
    case FieldAction::OpenHowitzer:
        if (!NearbyHowitzerPanel(site, action.object, player)) return false;
        howitzerPanel = action.object;
        howitzerMapSlot = -1;
        return true;
    case FieldAction::PickUpRound:
        if (carried.kind != GearKind::None || action.object < 0 || NearbyRound(player) != action.object) return false;
        carried = {GearKind::Round, static_cast<size_t>(action.object)};
        return true;
    case FieldAction::LoadHowitzer:
        return BeginHowitzerLoad(site, action.object, player);
    case FieldAction::OpenCrate:
        if (!CrateInReach(action.object, player)) return false;
        openCrate = action.object;
        return true;
    case FieldAction::OpenBox:
        if (action.object < 0 || action.object != BoxInReach(player) || carried.kind == GearKind::Bomb
            || carried.kind == GearKind::Box || !SelectBox(action.object)) return false;
        boxPage = BoxPage::Controls;
        boxOpenedFromWorld = true;
        open = true;
        return true;
    case FieldAction::PickUpBox:
        if (timer.Busy() || carried.kind != GearKind::None || action.object < 0 || action.object == truckDetonator
            || action.object != BoxInReach(player))
            return false;
        PickUpGear({GearKind::Box, static_cast<size_t>(action.object)});
        return carried.kind == GearKind::Box;
    case FieldAction::PickUpSpool: {
        const auto index = static_cast<size_t>(action.object);
        if (timer.Busy() || carried.kind != GearKind::None || index >= spools.size()) return false;
        const auto& spool = spools[index];
        if (!spool.id || std::memcmp(action.other, &spool.id, sizeof spool.id) != 0
            || blasting::Wiring::DistanceSquared(spool.pos, player) > blasting::Wiring::reachSquared) return false;
        PickUpGear({GearKind::Spool, index});
        return HoldingSpool();
    }
    case FieldAction::SetDownGear:
        if ((carried.kind != GearKind::Spool && carried.kind != GearKind::Box && carried.kind != GearKind::Round)
            || action.other[0] != static_cast<int32_t>(carried.kind)
            || action.object != static_cast<int32_t>(carried.index)) return false;
        if (DropGear()) return true;
        loader->Toast("Find a clear spot to set it down.");
        return false;
    default: break;
    }
    const auto current = WireOption(player, site);
    if (action.tag != current.tag || action.object != current.object
        || std::memcmp(action.other, current.other, sizeof action.other) != 0) return false;
    switch (static_cast<FieldAction>(action.tag)) {
    case FieldAction::DeployWire:
        TakeLead(static_cast<size_t>(action.object));
        loader->Toast("Wire deployed. Approach a charge to wire it.");
        return true;
    case FieldAction::AttachWire: {
        const auto* charge = WireTarget(player);
        return charge && WireByClick(*charge);
    }
    case FieldAction::PlugWire: return PlugHeldLead(player, action.object);
    case FieldAction::JoinSpool:
        if (!ExtendLead({GearKind::Spool, static_cast<size_t>(action.object)})) return false;
        loader->Toast("Spools joined. Continue with the free end.");
        return true;
    default: return false;
    }
}

bool DoBombAction(uintptr_t site, const ContextAction* action) {
    const bool field = blasting::native::IsFieldAction(action->tag);
    if (!field && action->tag != blasting::native::bombCarryTag) return stockDoAction(site, action);
    StateLock guard;
    if (!guard.held || !CanUseBombAction(site)) return false;
    if (field) return DoFieldAction(site, *action);
    const auto target = BombForAction(*action);
    if (target == surplus.size()) return false;
    if (action->action == BoulderAction::PickUp && carried.kind == GearKind::None
        && bombCarryStage == BombCarryStage::Idle && !timer.Busy()) {
        double player[3]{};
        if (!loader->PlayerPos(site, player)) return false;
        const auto& bomb = surplus[target];
        const auto from = blasting::Vec3::From(bomb.pos) - blasting::Vec3{player[0], player[1], player[2]};
        const double reach = 1.45 + blasting::GearRadius(GearKind::Bomb, bomb.kind);
        if (std::hypot(from.x, from.z) > reach || std::abs(from.y) > 1.1 || bombMotion[target].dropTick >= 0) return false;
        const float heading = static_cast<float>(std::atan2(-from.x, from.z));
        const bool animating = blasting::native::StartBoulderAnimation(loader->game, site, BoulderAction::PickUp, heading);
        if (bomb.kind == ChargeKind::Surplus500) {
            if (animating) bombCarryStage = BombCarryStage::Straining;
            else loader->Toast("Too heavy to carry. Hook a tow chain onto the top eye.");
            loader->Log(modId, "boulder lift refused: 500 lb bomb");
            return true;
        }
        liftStart = bombMotion[target].object;
        bombLift = animating ? 0 : 1;
        bombCarryStage = animating ? BombCarryStage::Raising : BombCarryStage::Holding;
        PickUpGear({GearKind::Bomb, target});
        loader->Log(modId, "boulder pickup: %s", blasting::ChargeName(surplus[target].kind));
        return true;
    }
    if (action->action == BoulderAction::Drop && carried == Gear{GearKind::Bomb, target}
        && bombCarryStage == BombCarryStage::Holding) {
        const float heading = blasting::native::WalkerHeading(site) - 3.14159265358979323846f;
        if (!blasting::native::StartBoulderAnimation(loader->game, site, BoulderAction::Drop, heading)) {
            if (!DropGear()) {
                loader->Toast("Find a clear spot to drop the bomb.");
                return false;
            }
            bombCarryStage = BombCarryStage::Idle;
            return true;
        }
        bombCarryStage = BombCarryStage::Lowering;
        loader->Log(modId, "boulder drop started");
        return true;
    }
    return false;
}

GameString* HintWithBombs(GameString* output, uintptr_t site, const GameString* key) {
    StateLock guard;
    if (!guard.held || !CanUseBombAction(site) || !key || !key->length) return stockCarryHint(output, site, key);
    const auto first = blasting::native::Read<uintptr_t>(site + 0x11398);
    const auto count = blasting::native::Read<size_t>(site + 0x113a0);
    const auto index = blasting::native::Read<uint64_t>(site + 0x113b0);
    if (!first || count > 64 || index >= count) return stockCarryHint(output, site, key);
    const auto action = blasting::native::Read<ContextAction>(first + index * sizeof(ContextAction));
    const auto boxHint = [&](const char* digital, const char* plunger) {
        if (action.object < 0 || static_cast<size_t>(action.object) >= parkedBoxes.size()) return plunger;
        const auto& box = action.object == activeBoxSlot ? timer : parkedBoxes[action.object].timer;
        return box.box == blasting::Box::Digital ? digital : plunger;
    };
    const char* format = nullptr;
    switch (static_cast<FieldAction>(action.tag)) {
    case FieldAction::OpenHowitzer: format = "{0}  Open howitzer controls"; break;
    case FieldAction::PickUpRound: format = "{0}  Pick up quarry round"; break;
    case FieldAction::LoadHowitzer: format = "{0}  Load quarry round"; break;
    case FieldAction::OpenBox:
        format = action.object == truckDetonator ? "{0}  Open ammo truck console"
                 : boxHint("{0}  Open det box", "{0}  Open blast plunger");
        break;
    case FieldAction::OpenCrate:
        format = action.object == 0 ? "{0}  Open 100 lb supply crate" : "{0}  Open 500 lb supply crate";
        break;
    case FieldAction::DeployWire: format = "{0}  Deploy wires"; break;
    case FieldAction::AttachWire: format = "{0}  Wire"; break;
    case FieldAction::JoinSpool: format = "{0}  Join wire spool"; break;
    case FieldAction::PlugWire:
        format = action.object == truckDetonator ? "{0}  Plug lead into truck" : "{0}  Plug lead into detonator";
        break;
    case FieldAction::PickUpBox:
        format = boxHint("{0}  Pick up det box", "{0}  Pick up blast plunger");
        break;
    case FieldAction::PickUpSpool: format = "{0}  Pick up wire spool"; break;
    case FieldAction::SetDownGear:
        format = carried.kind == GearKind::Round ? "{0}  Set down quarry round"
               : carried.kind == GearKind::Spool ? "{0}  Set down wire spool"
               : timer.box == blasting::Box::Digital ? "{0}  Set down det box" : "{0}  Set down blast plunger";
        break;
    default:
        if (action.tag != blasting::native::bombCarryTag) return stockCarryHint(output, site, key);
        const auto target = BombForAction(action);
        if (target == surplus.size()) return stockCarryHint(output, site, key);
        const bool large = surplus[target].kind == ChargeKind::Surplus500;
        const bool drop = action.action == BoulderAction::Drop;
        format = large ? "{0}  try to lift the 500 lb bomb"
                       : (drop ? "{0}  drop the 100 lb bomb" : "{0}  pick up the 100 lb bomb");
        break;
    }
    using FormatHint = GameString* (*)(GameString*, const char*, const char*, size_t);
    return reinterpret_cast<FormatHint>(loader->game + 0xe08240)(output, format, key->data, key->length);
}

void AdvanceBombCarry(uintptr_t site) {
    if (bombCarryStage == BombCarryStage::Straining) {
        const auto motion = blasting::native::ReadBoulderAnimation(loader->game, site);
        if (motion.kind != 1 || motion.progress >= 0.4f) {
            blasting::native::EndLiftAttempt(loader->game, site);
            bombCarryStage = BombCarryStage::Idle;
            loader->Toast("Too heavy to carry. Hook a tow chain onto the top eye.");
        }
        return;
    }
    if (carried.kind != GearKind::Bomb) {
        bombCarryStage = BombCarryStage::Idle;
        return;
    }
    const auto motion = blasting::native::ReadBoulderAnimation(loader->game, site);
    if (bombCarryStage == BombCarryStage::Raising) {
        if (motion.kind != 1 || motion.progress >= 0.999f) {
            bombLift = 1;
            bombCarryStage = BombCarryStage::Holding;
            loader->Log(modId, "boulder carry ready");
        } else {
            bombLift = std::clamp((static_cast<double>(motion.progress) - 0.22) / 0.78, 0.0, 1.0);
        }
    } else if (bombCarryStage == BombCarryStage::Lowering
               && (motion.kind != 2 || motion.time >= blasting::native::BoulderReleaseTime(site))) {
        if (DropGear()) {
            bombCarryStage = BombCarryStage::Idle;
            loader->Log(modId, "boulder release");
        }
        else {
            bombCarryStage = BombCarryStage::Holding;
            loader->Toast("Find a clear spot to drop the bomb.");
        }
    }
}

bool HookBoulderControls() {
    if (!blasting::native::BoulderBridgeMatches(loader->game)) return false;
    void* find = nullptr;
    void* dispatch = nullptr;
    void* hint = nullptr;
    const bool found = loader->HookCall(modId, 0x1250468, 0x124e200, reinterpret_cast<void*>(&FindWithBombs), &find);
    stockFindActions = reinterpret_cast<FindActions>(find);
    const bool handled = loader->HookCall(modId, 0x967b84, 0x124cdb0, reinterpret_cast<void*>(&DoBombAction), &dispatch);
    stockDoAction = reinterpret_cast<DoAction>(dispatch);
    const bool prompted = loader->HookCall(modId, 0x128abbe, 0xe119b0, reinterpret_cast<void*>(&HintWithBombs), &hint);
    stockCarryHint = reinterpret_cast<CarryHint>(hint);
    return found && handled && prompted;
}
