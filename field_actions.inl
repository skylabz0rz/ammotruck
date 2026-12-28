using blasting::Gear;
using blasting::GearKind;

bool HoldingSpool() { return carried.kind == GearKind::Spool; }

bool CanTakeLead(size_t row) {
    if (!HoldingSpool()) return false;
    const auto& spool = spools[carried.index];
    return spool.row < 0 || (spool.boxSlot == activeBoxSlot && spool.row == static_cast<int>(row));
}

void TakeLead(size_t row) {
    if (!CanTakeLead(row)) return;
    for (auto& spool : spools) {
        if (spool.boxSlot == activeBoxSlot && spool.row == static_cast<int>(row) && !spool.order) spool.row = -1;
    }
    spools[carried.index].row = static_cast<int>(row);
    spools[carried.index].boxSlot = activeBoxSlot;
    wiring.TakeLead(timer, row);
}

void PlugLead(size_t row) {
    for (auto& spool : spools) {
        if (spool.boxSlot == activeBoxSlot && spool.row == static_cast<int>(row) && !spool.order) spool.row = -1;
    }
    wiring.PlugLead(timer, row);
}

bool FreeWireGroup(int group, const std::array<int, blasting::Timer::lineCount>& counts) {
    return !counts[group] && !timer.lines[group].connected
        && std::none_of(spools.begin(), spools.end(), [group](const auto& spool) {
            return spool.id && spool.boxSlot == activeBoxSlot && spool.row == group;
        });
}

int AvailableWireRow() {
    const auto& held = spools[carried.index];
    if (held.row >= 0) return held.boxSlot == activeBoxSlot ? held.row : -1;
    const auto counts = timer.Counts(charges);
    if (selectedWireGroup >= 0 && FreeWireGroup(selectedWireGroup, counts)) return selectedWireGroup;
    for (int group = 0; group < static_cast<int>(counts.size()); ++group)
        if (FreeWireGroup(group, counts)) return group;
    return -1;
}

void CycleWireGroup() {
    if (timer.Busy()) return;
    auto& held = spools[carried.index];
    if (held.row >= 0 && held.boxSlot != activeBoxSlot && !SelectBox(held.boxSlot)) return;
    const auto counts = timer.Counts(charges);
    const int total = static_cast<int>(counts.size());
    const int current = AvailableWireRow();
    for (int step = 1; step <= total; ++step) {
        const int next = (current + step) % total;
        if (!FreeWireGroup(next, counts)) continue;
        if (held.row >= 0) {
            const int previous = held.row;
            if (!timer.MoveLooseLead(previous, next)) continue;
            for (auto& spool : spools)
                if (spool.id && spool.boxSlot == activeBoxSlot && spool.row == previous) spool.row = next;
            for (auto& span : spans)
                if (span.boxSlot == activeBoxSlot && span.row == previous) span.row = next;
            wiring.lead = next;
        }
        selectedWireGroup = next;
        return;
    }
    loader->Toast("All other wire groups are in use.");
}

void ShowWireGroup() {
    const auto& spool = spools[carried.index];
    const int row = spool.row >= 0 ? spool.row : AvailableWireRow();
    const auto& state = spool.boxSlot >= 0 && spool.boxSlot != activeBoxSlot ? parkedBoxes[spool.boxSlot].timer : timer;
    char status[96]{}, key[24]{};
    if (row >= 0) {
        const auto& line = state.lines[row];
        snprintf(status, sizeof status, "%d / %zu  %s (%s)", row + 1, state.lines.size(),
                 line.label, wireNames[static_cast<int>(line.wire)]);
    } else {
        snprintf(status, sizeof status, "All wire groups in use");
    }
    loader->KeyName(modId, wireGroupSetting, key, sizeof key);
    MLCard card{};
    card.title = "Wire group";
    card.state = status;
    if (key[0]) {
        card.keys = 1;
        card.key[0] = key;
        card.what[0] = "Next group";
    }
    loader->Card(&card);
}

bool ConnectCharge(const blasting::Charge& charge, bool allowDetach) {
    if (WiredElsewhere(charge.id)) {
        loader->Toast("This charge is wired to the other detonator.");
        return false;
    }
    const int assigned = timer.Row(charge.id);
    if (assigned == wiring.lead) {
        if (!allowDetach) return false;
        timer.Assign(charge.id, -1);
        loader->Toast("Lead detached.");
        return true;
    }
    if (assigned >= 0 && timer.lines[assigned].connected) {
        loader->Toast("Unplug this charge's current lead at the box first.");
        return false;
    }
    timer.Assign(charge.id, wiring.lead);
    loader->Toast("Lead attached. Plug it in at the box when the row is wired.");
    return true;
}

Gear NearbySpool(const double (&player)[3], bool spareOnly = false) {
    Gear result;
    const float yaw = blasting::native::CameraYaw(currentSite);
    const blasting::Vec3 ahead{std::sin(yaw), 0, -std::cos(yaw)};
    double best = blasting::Wiring::reachSquared;
    auto consider = [&](Gear gear, const std::array<double, 3>& pos) {
        if (gear == carried) return;
        const double distance = blasting::Wiring::DistanceSquared(pos, player);
        if (distance > blasting::Wiring::reachSquared) return;
        const double look = (pos[0] - player[0]) * ahead.x + (pos[2] - player[2]) * ahead.z;
        const double score = distance - 0.4 * look;
        if (score >= best) return;
        best = score;
        result = gear;
    };
    for (size_t i = 0; i < spools.size(); ++i) {
        const auto& spool = spools[i];
        if (spool.id && (!spareOnly || spool.row < 0)) consider({GearKind::Spool, i}, spool.pos);
    }
    return result;
}

void PickUpGear(Gear gear) {
    if (gear.kind == GearKind::Box) {
        if (gear.index == truckDetonator) return;
        if (!SelectBox(static_cast<int>(gear.index))) return;
        wiring.boxPlaced = false;
        timer.Clear();
    }
    if (gear.kind == GearKind::Bomb) {
        const auto id = surplus[gear.index].id;
        if (timer.Row(id) >= 0) timer.Assign(id, -1);
        for (auto& parked : parkedBoxes) if (parked.timer.Row(id) >= 0) parked.timer.Assign(id, -1);
    }
    if (gear.kind == GearKind::Spool && spools[gear.index].row >= 0) {
        auto& picked = spools[gear.index];
        if (!SelectBox(picked.boxSlot)) return;
        if (picked.order) {
            timer.DisconnectAfter(picked.row, picked.order);
            for (auto& spool : spools) {
                if (spool.boxSlot == activeBoxSlot && spool.row == picked.row && (!spool.order || spool.order > picked.order)) {
                    spool.row = -1;
                    spool.order = 0;
                }
            }
            picked.order = 0;
        }
        wiring.TakeLead(timer, static_cast<size_t>(picked.row));
    }
    carried = gear;
}

bool DropGear() {
    const bool droppingBomb = carried.kind == GearKind::Bomb;
    const bool droppingBox = carried.kind == GearKind::Box;
    const bool droppingRound = carried.kind == GearKind::Round;
    const auto kind = droppingBomb ? surplus[carried.index].kind : ChargeKind::Stock;
    double position[3]{};
    if (droppingBomb || droppingBox || droppingRound) {
        double player[3]{};
        if (!loader->PlayerPos(currentSite, player)) return false;
        const auto heading = blasting::native::EquipmentCarryHeading(currentSite);
        auto landing = blasting::InPlayerFrame({player[0], player[1], player[2]}, heading, 0.94, 0);
        const auto ground = blasting::native::GroundFor(loader->game, currentSite);
        if (!ground(landing.x, landing.z, landing.y) || std::abs(landing.y - player[1]) >= 2) return false;
        position[0] = landing.x;
        position[1] = landing.y;
        position[2] = landing.z;
    } else if (!GroundPosition(blasting::GearRadius(carried.kind, kind) + 0.84, position)) {
        return false;
    }
    setDownObject = droppingBox ? boxObject : droppingBomb ? bombMotion[carried.index].object
                  : droppingRound ? looseRounds[carried.index] : spools[carried.index].object;
    setDownAt = {position[0], position[1] + 0.035, position[2]};
    setDownYaw = -blasting::native::CameraYaw(currentSite);
    if (droppingBox) setDownYaw = static_cast<float>(std::atan2(boxObject.front.x, boxObject.front.z));
    if (droppingBomb) {
        auto& motion = bombMotion[carried.index];
        setDownYaw = static_cast<float>(std::atan2(motion.object.front.x, motion.object.front.z));
        setDownAt.y = std::max(position[1] + 0.42, motion.object.origin.y);
        motion.releaseY = setDownAt.y;
        motion.dropTick = charges.tick;
        motion.underVehicle = false;
    }
    carried = {};
    return true;
}

bool ExtendLead(Gear gear) {
    if (!HoldingSpool() || gear.kind != GearKind::Spool || wiring.lead < 0) return false;
    const size_t previous = carried.index;
    if (!DropGear()) return false;
    auto& splice = spools[previous];
    splice.order = timer.NextConnectionOrder();
    spools[gear.index].row = wiring.lead;
    spools[gear.index].boxSlot = activeBoxSlot;
    carried = gear;
    return true;
}

