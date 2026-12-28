bool NearbyHowitzerPanel(uintptr_t, size_t slot, const double (&player)[3]) {
    if (!howitzerReady || slot >= howitzers.size() || !howitzers[slot].trailer.name[0]) return false;
    const auto& trailer = howitzers[slot].trailer;
    const auto local = TruckLocalPoint(trailer, blasting::Vec3{player[0], player[1], player[2]});
    return std::abs(local.x) >= .74 && std::abs(local.x) <= 2.05
        && local.z >= -.32 && local.z <= 1.22 && std::abs(local.y) <= 1.55;
}

int NearestHowitzerPanel(uintptr_t site, const double (&player)[3]) {
    for (size_t i = 0; i < howitzers.size(); ++i)
        if (NearbyHowitzerPanel(site, i, player)) return static_cast<int>(i);
    return -1;
}

bool RoundLoading(size_t slot) {
    return std::any_of(howitzers.begin(), howitzers.end(), [&](const auto& gun) {
        return gun.round == static_cast<int>(slot);
    });
}

int NearbyRound(const double (&player)[3]) {
    if (!howitzerReady) return -1;
    double best = 1.75 * 1.75;
    int target = -1;
    for (size_t i = 0; i < looseRounds.size(); ++i) {
        const auto& round = looseRounds[i];
        if (!round.name[0] || RoundLoading(i)) continue;
        const auto point = round.Point({0, .13, 0});
        const double distance = (point - blasting::Vec3{player[0], player[1], player[2]}).Length();
        if (distance * distance < best) {
            best = distance * distance;
            target = static_cast<int>(i);
        }
    }
    return target;
}

bool BeginHowitzerLoad(uintptr_t site, size_t slot, const double (&player)[3]) {
    if (!NearbyHowitzerPanel(site, slot, player) || carried.kind != blasting::GearKind::Round) return false;
    auto& gun = howitzers[slot];
    if (gun.loaded || gun.round >= 0 || !gun.Still(charges.tick) || !gun.Laid() || gun.Recovering(charges.tick)) return false;
    auto& round = looseRounds[carried.index];
    if (!round.name[0] || !blasting::native::SetGearSensor(*loader, site, round, true)) return false;
    gun.round = static_cast<int>(carried.index);
    gun.loadStart = round.origin;
    gun.loadStartTick = charges.tick;
    carried = {};
    carrySensor = {};
    return true;
}

void FinishHowitzerLoad(uintptr_t site, blasting::Howitzer& gun, bool completed) {
    if (gun.round < 0) return;
    auto& round = looseRounds[gun.round];
    if (completed && blasting::native::RemoveSceneGear(*loader, site, round)) {
        round = {};
        gun.loaded = true;
        loader->Toast("Quarry round loaded.");
    } else {
        blasting::native::SetGearSensor(*loader, site, round, false);
        loader->Toast("Loading interrupted. Pick up the round to try again.");
    }
    gun.round = -1;
    gun.loadStartTick = -1;
}

void UpdateHowitzers(uintptr_t site) {
    if (!howitzerReady) return;
    const int aimTicks = lastHowitzerAimTick < 0 ? 1 : std::clamp(charges.tick - lastHowitzerAimTick, 0, 12);
    lastHowitzerAimTick = charges.tick;
    const auto ground = blasting::native::GroundFor(loader->game, site);
    for (size_t i = 0; i < looseRounds.size(); ++i) {
        if (looseRounds[i].name[0] && !blasting::native::UpdateSceneGear(*loader, site, looseRounds[i])) {
            if (carried == blasting::Gear{blasting::GearKind::Round, i}) carried = {};
            looseRounds[i] = {};
        }
    }
    for (size_t i = 0; i < howitzers.size(); ++i) {
        auto& gun = howitzers[i];
        if (!gun.trailer.name[0]) continue;
        const auto previous = gun.trailer;
        if (!blasting::native::UpdateSceneGear(*loader, site, gun.trailer)) {
            FinishHowitzerLoad(site, gun, false);
            gun = {};
            if (howitzerPanel == static_cast<int>(i)) howitzerPanel = -1;
            if (howitzerMapSlot == static_cast<int>(i)) howitzerMapSlot = -1;
            continue;
        }
        if ((gun.trailer.origin - previous.origin).Length() > .008 || (gun.trailer.front - previous.front).Length() > .013) {
            gun.stillSince = charges.tick;
            if (gun.target.set) gun.target.pending = true;
        }
        gun.MoveBarrel(aimTicks);
        if (gun.round >= 0) {
            auto& round = looseRounds[gun.round];
            const int elapsed = charges.tick - gun.loadStartTick;
            const double travel = blasting::UnloadEase(static_cast<double>(elapsed) / blasting::Howitzer::loadTicks);
            const auto destination = gun.LoadPoint();
            const auto next = gun.loadStart + (destination - gun.loadStart) * travel
                + gun.trailer.up * (.18 * std::sin(3.14159265 * travel));
            const auto direction = gun.Direction();
            const float heading = static_cast<float>(std::atan2(-direction.x, -direction.z));
            if (!gun.Still(charges.tick) || !round.name[0]
                || !blasting::native::PlaceSceneGear(*loader, site, round, next, heading)) FinishHowitzerLoad(site, gun, false);
            else if (elapsed >= blasting::Howitzer::loadTicks) FinishHowitzerLoad(site, gun, true);
        }
        if (!std::exchange(gun.fireRequested, false)) continue;
        double player[3]{};
        if (!gun.loaded || !gun.Still(charges.tick) || !gun.Laid() || gun.Recovering(charges.tick)
            || (gun.target.set && (gun.target.pending || gun.target.noSolution))
            || !blasting::native::OnFoot(site, loader->game) || !loader->PlayerPos(site, player)
            || !NearbyHowitzerPanel(site, i, player)) continue;
        const auto free = std::find_if(howitzerShots.begin(), howitzerShots.end(),
            [](const auto& shot) { return !shot.Visible(charges.tick); });
        if (free == howitzerShots.end()) continue;
        if (!gun.target.set) blasting::SetManualQuarryRange(gun, ground);
        *free = {};
        free->projectile = blasting::LaunchQuarryRound(gun, charges.tick);
        free->rangeScale = gun.rangeScale;
        free->plan = gun.target.preview;
        free->muzzle = gun.Muzzle();
        free->direction = gun.Direction();
        const double turn = gun.traverse * .017453292519943295;
        free->right = gun.trailer.right * std::cos(turn) - gun.trailer.front * std::sin(turn);
        free->Track(free->muzzle, charges.tick);
        gun.loaded = false;
        gun.firedTick = charges.tick;
        if (howitzerPanel == static_cast<int>(i)) howitzerPanel = -1;
        loader->Log(modId, "site tick %d: field howitzer fired a quarry round, predicted %.0f game metres",
                    charges.tick, free->plan.hit ? blasting::QuarryMiss(free->muzzle, free->plan.impact) : 0.);
    }
    PublishHowitzerModelPoses();
    for (auto& shot : howitzerShots) {
        auto& round = shot.projectile;
        if (round.release < 0 || round.finished) continue;
        const int deadline = round.release + blasting::quarryFlightTicks;
        while (round.updated < charges.tick && round.updated < deadline && !round.finished) {
            const auto previous = round;
            blasting::StepQuarryRound(round, shot.rangeScale);
            if (ProjectileContact(site, ground, previous, round, blasting::quarryRoundLength, shot.impact, shot.rangeScale)) {
                shot.landed = true;
                round.finished = true;
                DetonateSurplusAt(site, shot.impact, ChargeKind::Surplus100);
                loader->Log(modId, "site tick %d: field howitzer impact %.0f game metres from muzzle",
                            charges.tick, blasting::QuarryMiss(shot.muzzle, shot.impact));
            }
            shot.Track(shot.landed ? shot.impact : round.Nose(blasting::quarryRoundLength), round.updated);
        }
        if (round.updated >= deadline) round.finished = true;
        if (round.finished) shot.stopped = charges.tick;
    }
}

bool MarkQuarryTarget(blasting::Howitzer& gun, blasting::Vec3 point, const blasting::native::GroundQuery& ground) {
    if (!ground(point.x, point.z, point.y)) return false;
    gun.target.point = point;
    gun.target.set = true;
    gun.target.pending = true;
    gun.target.noSolution = false;
    return true;
}

void RefreshQuarryPreview(uintptr_t site, blasting::Howitzer& gun, const blasting::native::GroundQuery& ground) {
    auto& target = gun.target;
    if (!target.set) blasting::SetManualQuarryRange(gun, ground);
    const auto& sampled = target.sampledPose;
    const bool moved = (gun.trailer.origin - sampled.origin).Length() > .06
        || (gun.trailer.front - sampled.front).Length() > .008 || (gun.trailer.up - sampled.up).Length() > .008;
    const bool changed = target.sampledTraverse != gun.traverse || target.sampledLoft != gun.loft
        || target.sampledPower != gun.power || target.sampledScale != gun.rangeScale;
    const auto contact = [&](const auto& from, const auto& to, blasting::Vec3& hit, double scale) {
        return ProjectileContact(site, ground, from, to, blasting::quarryRoundLength, hit, scale);
    };
    if (target.set && target.pending && gun.Still(charges.tick) && gun.round < 0 && !gun.Recovering(charges.tick)) {
        ground(target.point.x, target.point.z, target.point.y);
        target.noSolution = !blasting::SetQuarryArc(gun, target.point, target.arc, ground, contact);
        target.pending = false;
        target.previewTick = -1;
    }
    if (!changed && !moved && target.previewTick >= 0 && charges.tick - target.previewTick < 14) return;
    auto& preview = target.preview;
    preview.count = 0;
    const auto sample = [&](blasting::Vec3 point) {
        if (preview.count < preview.points.size()) preview.points[preview.count++] = point;
    };
    preview.hit = !(target.set && (target.noSolution || target.pending))
        && blasting::TraceQuarryShot(gun, [&](const auto& from, const auto& to, blasting::Vec3& hit) {
        return contact(from, to, hit, gun.rangeScale);
    }, sample, preview.impact, preview.ticks);
    target.sampledPose = gun.trailer;
    target.sampledTraverse = gun.traverse;
    target.sampledLoft = gun.loft;
    target.sampledPower = gun.power;
    target.sampledScale = gun.rangeScale;
    target.previewTick = charges.tick;
}
