std::array<double, 3> PointArray(blasting::Vec3 point) { return {point.x, point.y, point.z}; }

void DeploySpareSpool(uintptr_t site) {
    if (!spareSpoolRequested) return;
    spareSpoolRequested = false;
    double player[3]{};
    blasting::Vec3 station;
    if (timer.Busy() || !blasting::native::OnFoot(site, loader->game) || !loader->PlayerPos(site, player)
        || !blasting::native::NearbyStation(*loader, site, player, station)) return;
    auto free = std::find_if(spools.begin(), spools.end(), [](const auto& spool) { return !spool.id; });
    if (free == spools.end()) {
        loader->Toast("The site already has as many spools as it can hold.");
        return;
    }
    const auto ground = blasting::native::GroundFor(loader->game, site);
    for (const double forward : {1.6, 3.2}) {
        for (const double side : {0.0, -0.9, 0.9, -1.8, 1.8}) {
            auto point = blasting::InPlayerFrame(blasting::Vec3{player[0], player[1], player[2]},
                                                 blasting::native::CameraYaw(site), forward, side);
            if (!ground(point.x, point.z, point.y) || std::abs(point.y - player[1]) > 1.25
                || !blasting::GearSpace(point, station, 2.35)) continue;
            const auto clears = [&](const auto& gear, double gap) {
                return !gear.name[0] || blasting::GearSpace(point, gear.origin, gap);
            };
            if (!clears(boxObject, 0.9) || std::any_of(parkedBoxes.begin(), parkedBoxes.end(), [&](const auto& box) { return !clears(box.object, 0.9); })
                || std::any_of(spools.begin(), spools.end(), [&](const auto& spool) { return !clears(spool.object, 0.8); })
                || std::any_of(bombMotion.begin(), bombMotion.end(), [&](const auto& bomb) { return !clears(bomb.object, 1.25); }))
                continue;
            blasting::SceneGear item;
            uint64_t id = lastSpoolId;
            do {
                std::snprintf(item.name, sizeof item.name, "dtb_spool_%04u", static_cast<unsigned>(++id % 10000));
            } while (blasting::native::UpdateSceneGear(*loader, site, item));
            point.y += 0.035;
            if (blasting::native::SpawnSceneGear(*loader, site, "dtb_spool", item, point, -blasting::native::CameraYaw(site))) {
                lastSpoolId = id;
                free->id = id;
                free->object = item;
                free->pos = PointArray(item.origin);
                loader->Toast("Spare spool deployed.");
                return;
            }
            break;
        }
    }
    loader->Toast("The Forward Station needs a clear patch of ground.");
}

bool TrackHowitzerGear(uintptr_t site, blasting::SceneGear& candidate, std::string_view tag) {
    if (tag == "dtb_howitzer" || tag.starts_with("dtb_howitzer_")) {
        const auto known = std::find_if(howitzers.begin(), howitzers.end(), [&](const auto& gun) {
            return std::strcmp(gun.trailer.name, candidate.name) == 0;
        });
        if (known == howitzers.end()) {
            const auto slot = std::find_if(howitzers.begin(), howitzers.end(), [](const auto& gun) { return !gun.trailer.name[0]; });
            if (slot != howitzers.end() && blasting::native::GearPose(*loader, site, candidate.index, candidate)) {
                *slot = {};
                slot->trailer = candidate;
                slot->stillSince = charges.tick;
            }
        }
        return true;
    }
    if (tag == "dtb_round" || tag.starts_with("dtb_round_")) {
        const auto known = std::find_if(looseRounds.begin(), looseRounds.end(), [&](const auto& round) {
            return std::strcmp(round.name, candidate.name) == 0;
        });
        if (known == looseRounds.end()) {
            const auto slot = std::find_if(looseRounds.begin(), looseRounds.end(), [](const auto& round) { return !round.name[0]; });
            if (slot != looseRounds.end() && blasting::native::GearPose(*loader, site, candidate.index, candidate)) *slot = candidate;
        }
        return true;
    }
    return false;
}

void FindSavedGear(uintptr_t site) {
    __try {
        const size_t count = blasting::native::MachineCount(site);
        for (size_t i = 0; i < count; ++i) {
            blasting::SceneGear candidate;
            if (!loader->MachineName(blasting::native::MachineAt(site, i), candidate.name, sizeof candidate.name)) continue;
            if (truckUnload.item.name[0] && std::strcmp(candidate.name, truckUnload.item.name) == 0) continue;
            candidate.index = i;
            const char* tag = candidate.name;
            if (std::strncmp(tag, "delivered_", 10) == 0) tag += 10;
            if (howitzerReady && TrackHowitzerGear(site, candidate, tag)) continue;
            if (std::strncmp(tag, "dtb_cr100", 9) == 0 || std::strncmp(tag, "dtb_cr500", 9) == 0) {
                auto& crate = supplyCrates[tag[6] == '5' ? 1 : 0];
                if (!crate.name[0] && blasting::native::GearPose(*loader, site, i, candidate)) crate = candidate;
                continue;
            }
            const bool isTruck = std::strncmp(tag, "dtb_m923", 8) == 0;
            const bool isDigital = std::strncmp(tag, "dtb_digital", 11) == 0;
            const bool isPlunger = std::strncmp(tag, "dtb_box", 7) == 0;
            if (isTruck || isDigital || isPlunger) {
                if (FindDetonator(candidate.name) >= 0) continue;
                const int slot = isTruck ? truckDetonator : FreePortableDetonator();
                if (slot >= 0 && slot != activeBoxSlot && !parkedBoxes[slot].object.name[0]
                    && blasting::native::GearPose(*loader, site, i, candidate)) {
                    RegisterDetonator(slot, candidate, isPlunger ? blasting::Box::Plunger : blasting::Box::Digital);
                }
                continue;
            }
            if (std::strncmp(tag, "dtb_spool", 9) == 0) {
                if (std::any_of(spools.begin(), spools.end(), [&](const auto& spool) {
                        return spool.id && std::strcmp(spool.object.name, candidate.name) == 0;
                    })) continue;
                auto free = std::find_if(spools.begin(), spools.end(), [](const auto& spool) { return !spool.id; });
                if (free != spools.end()) {
                    free->id = ++lastSpoolId;
                    free->object = candidate;
                }
            }
            const bool large = std::strncmp(tag, "dtb500", 6) == 0;
            if (!large && std::strncmp(tag, "dtb100", 6) != 0) continue;
            if (std::any_of(bombMotion.begin(), bombMotion.end(), [&](const auto& bomb) {
                    return std::strcmp(bomb.object.name, candidate.name) == 0;
                })) continue;
            const auto free = std::find_if(surplus.begin(), surplus.end(), [](const auto& charge) { return !charge.id.key; });
            if (free != surplus.end()) {
                auto& motion = bombMotion[free - surplus.begin()];
                motion = {};
                motion.object = candidate;
                *free = {{++lastSurplusId, -2}, {}, 0, large ? ChargeKind::Surplus500 : ChargeKind::Surplus100};
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

bool DetonateSurplusAt(uintptr_t site, blasting::Vec3 position, ChargeKind kind) {
    if (!blasting::native::FireSurplus(loader->game, site, position, kind)) return false;
    auto wave = std::min_element(shockWaves.begin(), shockWaves.end(), [](const auto& a, const auto& b) {
        return a.tick < b.tick;
    });
    *wave = {position, kind, charges.tick};
    if (bodyKickReady) {
        const auto moved = blasting::native::KickBlastBodies(loader->game, site, position, kind);
        if (moved) loader->Log(modId, "site tick %d: blast applied lift and spin to %zu physical bodies", charges.tick, moved);
    }
    if (ragdollReady && blasting::native::OnFoot(site, loader->game)) {
        double player[3]{};
        if (loader->PlayerPos(site, player)) {
            const blasting::Vec3 feet{player[0], player[1], player[2]};
            const auto kick = blasting::BlastKick(kind, feet - position, true);
            if (kick.y >= 1.1) {
                const auto walker = blasting::native::CarryFigure(loader->game, site);
                if (blasting::native::CanRagdollWalker(walker) && (carried.kind == blasting::GearKind::None || DropGear())
                    && blasting::native::KnockDownWalker(loader->game, site, walker, feet, kick)) {
                    knockedDownWalker = walker;
                    knockdownTick = charges.tick;
                    loader->Log(modId, "site tick %d: blast knocked the player down", charges.tick);
                }
            }
        }
    }
    loader->Log(modId, "site tick %d: fired %s", charges.tick, blasting::ChargeName(kind));
    return true;
}

bool FireBomb(uintptr_t site, blasting::Charge& charge) {
    const size_t index = &charge - surplus.data();
    auto& motion = bombMotion[index];
    if (!blasting::native::RemoveSceneGear(*loader, site, motion.object)) return false;
    const auto kind = charge.kind;
    const auto position = blasting::Vec3::From(charge.pos);
    if (carried == blasting::Gear{blasting::GearKind::Bomb, index}) carried = {};
    charge = {};
    motion = {};
    return DetonateSurplusAt(site, position, kind);
}

bool AirDropImpact(uintptr_t site, const blasting::native::GroundQuery& ground, blasting::Vec3 from,
                   blasting::Vec3 to, blasting::Vec3& hit, int sweepSteps) {
    double fraction = 1;
    const bool terrain = blasting::SweepAirTerrain(from, to, ground, hit, fraction, sweepSteps);
    blasting::Vec3 objectHit;
    if (solidRayReady && blasting::native::CastSolid(loader->game, site, from, to, objectHit)
        && (!terrain || (objectHit - from).Length() < fraction * (to - from).Length())) {
        hit = objectHit;
        return true;
    }
    return terrain;
}

bool ProjectileContact(uintptr_t site, const blasting::native::GroundQuery& ground,
                       const blasting::AirDrop& from, const blasting::AirDrop& to, double length, blasting::Vec3& hit,
                       double scale = 1) {
    const int sweepSteps = scale > 1 ? 192 : 24;
    return AirDropImpact(site, ground, from.Nose(length), to.Nose(length), hit, sweepSteps)
        || AirDropImpact(site, ground, from.position, to.position, hit, sweepSteps);
}

void AdvanceProjectile(uintptr_t site, const blasting::native::GroundQuery& ground, blasting::AirDrop& drop,
                       ChargeKind kind, double length) {
    if (drop.finished || drop.release < 0) return;
    const int deadline = drop.release + blasting::Airstrike::dropTimeoutTicks;
    while (drop.updated < charges.tick && drop.updated < deadline) {
        const auto previous = drop;
        blasting::StepAirDrop(drop);
        blasting::Vec3 hit;
        if (ProjectileContact(site, ground, previous, drop, length, hit)) {
            DetonateSurplusAt(site, hit, kind);
            drop.finished = true;
            return;
        }
    }
    if (drop.updated >= deadline) drop.finished = true;
}

void UpdateAirstrike(uintptr_t site) {
    if (!airstrike.Active()) return;
    const auto ground = blasting::native::GroundFor(loader->game, site);
    bool anyPending = false;
    for (size_t i = 0; i < airstrike.count; ++i) {
        auto& drop = airstrike.drops[i];
        AdvanceProjectile(site, ground, drop, airstrike.kind, blasting::BombBodyLength(airstrike.kind));
        anyPending |= !drop.finished;
    }
    if (!anyPending && charges.tick >= airstrike.ReleaseTick(airstrike.route.Length()) + blasting::Airstrike::exitTicks) {
        airstrike = {};
        loader->Toast("Flyover complete.");
    }
}

bool FindTruckDrop(uintptr_t site, const blasting::native::GroundQuery& ground,
                   const blasting::SceneGear& source, double radius,
                   Placement placement, ChargeKind kind, TruckUnload& hoist) {
    using namespace blasting;
    const bool drill = placement == Placement::Drill;
    if (source.up.y <= 0) return false;
    for (const double extra : {0., .9, 1.8}) {
        const double travel = 4.06 + radius + .38 + extra - 1.52;
        if (travel > hoistMaxTravel) break;
        const double height = hoist.hangByNose ? BombSlingDrop(hoist.height, kind) : hoist.height;
        const double clearance = drill ? buriedNoseHeight
            : placement == Placement::Hole ? BombTail(kind) + .5 * BombBodyLength(kind) + .05 : .035;
        const auto start = TruckHoistLoad(source, travel, hoistHomePayout, height);
        double payout = hoistHomePayout;
        auto point = start;
        double floor = 0;
        bool valid = true;
        for (int step = 0; step < 6; ++step) {
            if (!ground(point.x, point.z, floor)) {
                valid = false;
                break;
            }
            payout += (point.y - floor - clearance) / source.up.y;
            point = TruckHoistLoad(source, travel, payout, height);
        }
        if (!valid || payout < hoistHomePayout
            || !ground(point.x, point.z, floor) || std::abs(point.y - floor - clearance) > .04) continue;
        if (drill) {
            const auto augerTip = source.Point({0, augerStowedTip, augerPivotZ - AugerTravelForHoist(travel)});
            double toGround = 0;
            auto contact = augerTip;
            double rim = floor;
            for (int step = 0; step < 6; ++step) {
                if (!ground(contact.x, contact.z, rim)) {
                    valid = false;
                    break;
                }
                toGround = std::max(0.0, toGround + (contact.y - rim) / source.up.y);
                contact = augerTip - source.up * toGround;
            }
            const double boreRadius = std::max(hoist.bore.radius, .35 + 1.55 * ground.cell);
            if (!valid || toGround + hoist.bore.depth / source.up.y > augerMaxPlunge
                || contact.x - boreRadius < ground.minX || contact.x + boreRadius >= ground.maxX
                || contact.z - boreRadius < ground.minZ || contact.z + boreRadius >= ground.maxZ
                || !ground(contact.x, contact.z, rim)) continue;
            hoist.bore.rim = {contact.x, rim, contact.z};
            hoist.bore.toGround = toGround;
            hoist.bore.radius = boreRadius;
        } else if (solidRayReady) {
            // Occupied ground stays a valid destination. Set the load onto
            // what is already beneath it so repeated drops can pile up.
            Vec3 support;
            const auto end = TruckHoistLoad(source, travel, std::min(payout, hoistMaxPayout), height);
            if (native::CastSolid(loader->game, site, start, end - source.up * (clearance + .1), support)) {
                payout = std::clamp(hoistHomePayout + (start.y - support.y - clearance) / source.up.y,
                                    hoistHomePayout, payout);
            }
        }
        if (payout > hoistMaxPayout) continue;
        hoist.reach = travel;
        hoist.payout = payout;
        return true;
    }
    return false;
}

bool FindCrateDrop(uintptr_t site, const blasting::SceneGear& source, const double (&player)[3],
                   double radius, blasting::Vec3& result) {
    using namespace blasting;
    const auto ground = native::GroundFor(loader->game, site);
    const Vec3 feet{player[0], player[1], player[2]};
    auto away = feet - source.origin;
    away.y = 0;
    const double heading = away.Length() > 0.1 ? std::atan2(away.x, -away.z) : native::CameraYaw(site);
    std::array<Vec3, 96> obstacles{};
    size_t count = 0;
    const auto walker = native::LocalWalker(site);
    for (size_t i = 0, end = native::MachineCount(site); i < end && count < obstacles.size(); ++i) {
        const auto machine = native::MachineAt(site, i);
        Vec3 point;
        if (machine != walker && native::MachinePosition(machine, point) && (point - feet).Length() < 12)
            obstacles[count++] = point;
    }
    const auto clear = [&](Vec3 point) {
        return GearSpace(point, feet, .85 + radius)
            && std::none_of(obstacles.begin(), obstacles.begin() + count, [&](Vec3 other) {
                const double clearance = !GearSpace(other, source.origin, 1.4) ? 1.35 : 2.75;
                return !GearSpace(point, other, clearance + radius);
            });
    };
    for (const double distance : {2.9, 4.1, 5.3, 6.5}) {
        for (const double side : {0.0, -1.5, 1.5, -3.0, 3.0}) {
            auto point = InPlayerFrame(source.origin, heading, distance, side);
            if (!ground(point.x, point.z, point.y) || std::abs(point.y - feet.y) > 1.6
                || !GearSpace(point, source.origin, 2.3 + radius) || !clear(point)) continue;
            result = point + Vec3{0, 0.035, 0};
            return true;
        }
    }
    return false;
}

double SupplyLiftHeight(Supply order) {
    switch (order) {
    case Supply::SmallBomb: return .41;
    case Supply::LargeBomb: return .58;
    case Supply::Plunger: return .58;
    case Supply::Digital: return .32;
    case Supply::Spool: return .25;
    case Supply::Round: return .27;
    default: return 0;
    }
}

bool SupplyIsBomb(Supply order) {
    return order == Supply::SmallBomb || order == Supply::LargeBomb;
}

bool SupplyIsDetonator(Supply order) {
    return order == Supply::Plunger || order == Supply::Digital;
}

const char* SupplyClass(Supply order) {
    if (order == Supply::SmallBomb) return "dtb100";
    if (order == Supply::LargeBomb) return "dtb500";
    if (order == Supply::Spool) return "dtb_spool";
    if (order == Supply::Round) return "dtb_round";
    return order == Supply::Digital ? "dtb_digital" : "dtb_box";
}

bool SupplyAvailable(Supply order) {
    const bool bomb = SupplyIsBomb(order);
    const auto freeBomb = std::find_if(surplus.begin(), surplus.end(), [](const auto& charge) { return !charge.id.key; });
    const auto freeSpool = std::find_if(spools.begin(), spools.end(), [](const auto& spool) { return !spool.id; });
    if ((bomb && freeBomb == surplus.end()) || (order == Supply::Spool && freeSpool == spools.end())) {
        loader->Toast(bomb ? "The site has 16 surplus bombs out already." : "The site has 16 spools out already.");
        return false;
    }
    if (order == Supply::Round && (!howitzerReady || std::none_of(looseRounds.begin(), looseRounds.end(),
                                                                 [](const auto& round) { return !round.name[0]; }))) {
        loader->Toast("Howitzer rounds are unavailable or the site limit has been reached.");
        return false;
    }
    if (SupplyIsDetonator(order) && FreePortableDetonator() < 0) {
        loader->Toast("The site has 16 portable detonators out already.");
        return false;
    }
    return true;
}

bool SpawnSupply(uintptr_t site, Supply order, blasting::SceneGear& item, blasting::Vec3 position, float yaw) {
    const char* className = SupplyClass(order);
    do {
        std::snprintf(item.name, sizeof item.name, "%s_%03u", className, ++nextSupplyName % 1000);
    } while (blasting::native::UpdateSceneGear(*loader, site, item));
    return blasting::native::SpawnSceneGear(*loader, site, className, item, position, yaw);
}

bool FinishSupply(uintptr_t site, Supply order, const blasting::SceneGear& item, bool fromTruck,
                  Placement placement = Placement::Surface, bool earlyStrike = false) {
    if (!SupplyAvailable(order) || !blasting::native::KeepSuppliedGear(site, item.index)) return false;
    if (SupplyIsBomb(order)) {
        const auto freeBomb = std::find_if(surplus.begin(), surplus.end(), [](const auto& charge) { return !charge.id.key; });
        auto& motion = bombMotion[freeBomb - surplus.begin()];
        motion = {};
        motion.object = item;
        const auto chargeKind = order == Supply::LargeBomb ? ChargeKind::Surplus500 : ChargeKind::Surplus100;
        *freeBomb = {{++lastSurplusId, -2}, PointArray(item.origin), 0, chargeKind};
    } else if (order == Supply::Spool) {
        const auto freeSpool = std::find_if(spools.begin(), spools.end(), [](const auto& spool) { return !spool.id; });
        freeSpool->id = ++lastSpoolId;
        freeSpool->object = item;
        freeSpool->pos = PointArray(item.origin);
    } else if (order == Supply::Round) {
        *std::find_if(looseRounds.begin(), looseRounds.end(), [](const auto& round) { return !round.name[0]; }) = item;
    } else {
        RegisterDetonator(FreePortableDetonator(), item,
                          order == Supply::Digital ? blasting::Box::Digital : blasting::Box::Plunger);
    }
    loader->Toast(earlyStrike ? "The bomb caught the ground and slipped out of the slings."
        : placement == Placement::Drill ? "Bomb lowered into the bore. Connect the exposed nose."
        : placement == Placement::Hole ? "Bomb lowered into the existing hole."
        : fromTruck ? "Supply unloaded behind the tailgate." : "Supply delivered beside you.");
    loader->Log(modId, "%s %s %s", fromTruck ? "Ammo truck" : "Supply crate",
                placement == Placement::Surface ? "dispensed" : "lowered", item.name);
    return true;
}

void CancelTruckUnload(uintptr_t site, const char* message) {
    if (truckUnload.item.name[0] && !truckUnload.released
        && !blasting::native::RemoveSceneGear(*loader, site, truckUnload.item))
        blasting::native::SetGearSensor(*loader, site, truckUnload.item, false);
    truckUnload = {};
    loader->Log(modId, "Ammo truck: %s", message);
    loader->Toast(message);
}

void StowTruckUnload(uintptr_t site, const char* message) {
    auto& cycle = truckUnload;
    if (cycle.item.name[0] && !cycle.released && !blasting::native::RemoveSceneGear(*loader, site, cycle.item))
        blasting::native::SetGearSensor(*loader, site, cycle.item, false);
    cycle.abortTick = charges.tick;
    cycle.abortHoist = cycle.pose;
    cycle.abortAuger = cycle.auger;
    if (message) {
        loader->Log(modId, "Ammo truck: %s", message);
        loader->Toast(message);
    }
}

void AdvanceTruckUnload(uintptr_t site) {
    using namespace blasting;
    auto& cycle = truckUnload;
    if (cycle.order == Supply::None) return;
    auto parked = cycle.truck;
    if (!native::UpdateSceneGear(*loader, site, parked)) {
        CancelTruckUnload(site, "The ammo truck is unavailable.");
        return;
    }
    if (cycle.abortTick < 0 && (!TruckParkingBrakeSet(site, parked)
        || (parked.origin - cycle.truck.origin).Length() > .38 || (parked.front - cycle.truck.front).Length() > .13)) {
        StowTruckUnload(site, "Truck moved or parking brake released. Stowing the equipment.");
    }
    if (cycle.abortTick >= 0) {
        cycle.truck = parked;
        const int t = charges.tick - cycle.abortTick;
        const double raise = 1 - Phase(t, 0, 56);
        const double retract = 1 - Phase(t, 56, 109);
        cycle.pose = {cycle.abortHoist.opening * (1 - Phase(t, 109, 148)),
                      cycle.abortHoist.travel * retract,
                      hoistHomePayout + (cycle.abortHoist.payout - hoistHomePayout) * raise};
        const int raiseDone = cycle.abortAuger.plunge > 0 ? 56 : 0;
        const int foldDone = raiseDone + static_cast<int>(108 * cycle.abortAuger.fold);
        cycle.auger = {cycle.abortAuger.reach * (1 - Phase(t, foldDone, foldDone + 65)),
                       cycle.abortAuger.fold * (1 - Phase(t, raiseDone, std::max(raiseDone + 1, foldDone))),
                       cycle.abortAuger.plunge * raise, cycle.abortAuger.spin};
        const int done = cycle.abortAuger.reach > 0 ? std::max(148, foldDone + 65) : 148;
        if (t >= done) cycle = {};
        return;
    }
    int tick = charges.tick - cycle.startTick;
    const bool drilled = cycle.bore.depth > 0;
    double tip = 0;
    if (drilled) {
        if (tick <= augerStowedTick) {
            const auto next = TruckAugerPose(tick, AugerTravelForHoist(cycle.reach), cycle.bore.toGround,
                                            cycle.bore.depth / cycle.truck.up.y);
            const auto ground = native::GroundFor(loader->game, site);
            if (tick <= augerSpinStartTick && AugerTouchesGround(cycle.truck, next, ground)) {
                StowTruckUnload(site, "The auger touched the ground before spinning. Returning to the roof.");
                return;
            }
            cycle.auger = next;
            if (tick > augerContactTick && !cycle.boreFinished
                && (cycle.lastCutTick < 0 || tick - cycle.lastCutTick >= 18 || tick >= augerDepthTick)) {
                const auto depth = cycle.bore.depth * Phase(tick, augerContactTick, augerDepthTick);
                if (!native::CutBore(loader->game, site, ground, cycle.bore, depth)) {
                    StowTruckUnload(site, "The auger could not cut this ground. Returning to the roof.");
                    return;
                }
                cycle.lastCutTick = tick;
                cycle.boreFinished = tick >= augerDepthTick;
            }
            return;
        }
        cycle.auger = {};
        tick -= augerStowedTick;
    }
    if (cycle.hangByNose && tick >= hoistExtendTick) {
        tip = Phase(tick, hoistExtendTick, hoistExtendTick + hoistTipTicks);
        tick = std::max(hoistExtendTick, tick - hoistTipTicks);
    }
    const auto previousHoist = cycle.pose;
    cycle.pose = TruckHoistPose(tick, cycle.reach, cycle.payout);
    if (tick < hoistOpenTicks) return;
    if (cycle.released) {
        if (tick >= hoistDoneTick + 2 * ExtraHoistTicks(cycle.payout)) cycle = {};
        return;
    }
    if (drilled && !cycle.item.name[0]) {
        double floor = 0;
        const auto ground = native::GroundFor(loader->game, site);
        const auto& bore = cycle.bore;
        if (!cycle.boreFinished || !ground(bore.rim.x, bore.rim.z, floor) || floor > bore.rim.y - bore.depth + .075) {
            CancelTruckUnload(site, "The bore is too shallow for the crane to lower the bomb.");
            return;
        }
    }
    const auto hook = TruckHoistLoad(cycle.truck, cycle.pose.travel, cycle.pose.payout, 0);
    const auto point = hook - cycle.truck.up * cycle.height;
    const bool bomb = SupplyIsBomb(cycle.order);
    const auto kind = cycle.order == Supply::LargeBomb ? ChargeKind::Surplus500 : ChargeKind::Surplus100;
    const double extended = Phase(tick, hoistOpenTicks, hoistExtendTick);
    auto load = bomb ? SuspendedBomb(cycle.truck, hook, cycle.yaw, cycle.height, kind,
                                    cycle.hangByNose, extended, tip) : SuspendedBombPose{};
    HoistGroundStrike strike{};
    bool touched = false;
    if (bomb) {
        const auto ground = native::GroundFor(loader->game, site);
        if (cycle.item.name[0]) {
            touched = SweepHoistedBomb(cycle.previousBomb, load, cycle.yaw, kind, ground, strike);
        } else if (HoistedBombTouches(load, cycle.yaw, kind, ground, strike.point)) {
            StowTruckUnload(site, "The ground obstructs the hoist. Stowing the equipment.");
            return;
        }
        if (touched) {
            load = strike.pose;
            cycle.pose.travel = std::lerp(previousHoist.travel, cycle.pose.travel, strike.fraction);
            cycle.pose.payout = std::lerp(previousHoist.payout, cycle.pose.payout, strike.fraction);
        }
    }
    if (!cycle.item.name[0]) {
        if (!SpawnSupply(site, cycle.order, cycle.item, bomb ? load.origin : point, cycle.yaw)
            || !native::SetGearSensor(*loader, site, cycle.item, true)) {
            CancelTruckUnload(site, "Dirt Town could not start unloading the supply.");
            return;
        }
    }
    const bool placed = cycle.hangByNose ? native::PlaceSuspendedBomb(*loader, site, cycle.item, load, cycle.yaw)
        : native::PlaceSceneGear(*loader, site, cycle.item, bomb ? load.origin : point, cycle.yaw);
    if (!placed) {
        CancelTruckUnload(site, "The truck could not move the supply.");
        return;
    }
    if (bomb) {
        cycle.sling = {hook, load.nose, load.tail};
        cycle.previousBomb = load;
    }
    if (touched || tick >= hoistReleaseTick + ExtraHoistTicks(cycle.payout)) {
        const bool early = touched && (tick <= hoistExtendTick || cycle.payout - cycle.pose.payout > .12);
        const auto placement = early ? Placement::Surface
            : drilled ? Placement::Drill : cycle.hangByNose ? Placement::Hole : Placement::Surface;
        if (!native::SetGearSensor(*loader, site, cycle.item, false)
            || !FinishSupply(site, cycle.order, cycle.item, true, placement, early)) {
            CancelTruckUnload(site, "Dirt Town could not finish unloading the supply.");
            return;
        }
        cycle.released = true;
        if (early) {
            if (bodyKickReady) native::SetStrikeMotion(*loader, site, cycle.item, strike.point);
            if (surplusReady && std::uniform_int_distribution<int>{1, 100}(impactRandom) <= 4) {
                const auto charge = std::find_if(surplus.begin(), surplus.end(), [](const auto& entry) {
                    return entry.id.key == lastSurplusId;
                });
                if (charge != surplus.end() && FireBomb(site, *charge))
                    loader->Toast("The bomb went off after it hit the ground.");
            }
        }
        if (touched) StowTruckUnload(site, nullptr);
    }
}

void DeploySupply(uintptr_t site) {
    const auto order = supplyRequest;
    if (order == Supply::None) return;
    supplyRequest = Supply::None;
    const auto placement = supplyPlacement;
    supplyPlacement = Placement::Surface;
    double player[3]{};
    if (truckUnload.order != Supply::None || timer.Busy()) return;
    const bool positioned = loader->PlayerPos(site, player) != 0;
    const bool fromTruck = supplySource == truckDetonator;
    if (placement != Placement::Surface && (!fromTruck || !SupplyIsBomb(order) || !truckAugerReady)) return;
    if (fromTruck) {
        if (activeBoxSlot != truckDetonator || !CanOperateBox(site, player, positioned)) return;
        if (!TruckParkingBrakeSet(site, boxObject)) {
            loader->Toast("Set the truck's parking brake before unloading.");
            return;
        }
    } else if (!positioned || !blasting::native::OnFoot(site, loader->game) || !CrateInReach(supplySource, player)
               || order != (supplySource == 0 ? Supply::SmallBomb : Supply::LargeBomb)) return;
    if (fromTruck && !truckAnimationReady) {
        loader->Toast("Truck unloading animation is unavailable on this build.");
        return;
    }
    if (!SupplyAvailable(order)) return;
    const auto& source = fromTruck ? boxObject : supplyCrates[supplySource];
    const auto kind = order == Supply::LargeBomb ? ChargeKind::Surplus500 : ChargeKind::Surplus100;
    const double radius = blasting::GearRadius(SupplyIsBomb(order) ? blasting::GearKind::Bomb : blasting::GearKind::Box, kind);
    TruckUnload next;
    next.height = SupplyLiftHeight(order);
    next.hangByNose = placement != Placement::Surface;
    if (placement == Placement::Drill) {
        next.bore.depth = blasting::BurialDepth(kind);
        next.bore.radius = kind == ChargeKind::Surplus500 ? .90 : .72;
    }
    if (fromTruck) {
        const auto ground = blasting::native::GroundFor(loader->game, site);
        if (!FindTruckDrop(site, ground, source, radius, placement, kind, next)) {
            loader->Toast(placement == Placement::Drill ? "The auger cannot reach the ground from this position."
                                                         : "The crane cannot reach the ground at this angle.");
            return;
        }
        timer.armed = false;
        next.order = order;
        next.truck = source;
        next.startTick = charges.tick;
        next.yaw = static_cast<float>(std::atan2(-source.front.x, -source.front.z));
        truckUnload = next;
        return;
    }
    blasting::Vec3 drop;
    if (!FindCrateDrop(site, source, player, radius, drop)) {
        loader->Toast("Move the supplies beside a clear patch of ground.");
        return;
    }
    blasting::SceneGear item;
    if (!SpawnSupply(site, order, item, drop, -blasting::native::CameraYaw(site))
        || !FinishSupply(site, order, item, false)) {
        blasting::native::RemoveSceneGear(*loader, site, item);
        loader->Toast("Dirt Town could not deliver that supply.");
    }
}

void UpdateSceneGear(uintptr_t site) {
    using blasting::Gear;
    using blasting::GearKind;
    if (!sceneGearReady) return;
    if (charges.tick - lastGearScan >= 30) {
        FindSavedGear(site);
        lastGearScan = charges.tick;
    }
    if (boulderControlsReady) AdvanceBombCarry(site);
    if (setDownObject.name[0]) {
        blasting::native::PlaceSceneGear(*loader, site, setDownObject, setDownAt, setDownYaw);
        setDownObject = {};
    }

    double position[3]{};
    const bool hasPlayer = loader->PlayerPos(site, position);
    const bool onFoot = blasting::native::OnFoot(site, loader->game);
    const blasting::Vec3 player{position[0], position[1], position[2]};
    if (carried.kind != GearKind::None && (!onFoot || !hasPlayer)) carried = {};
    blasting::SceneGear* heldObject = nullptr;
    ChargeKind heldBomb = ChargeKind::Stock;
    if (carried.kind == GearKind::Box) heldObject = &boxObject;
    if (carried.kind == GearKind::Spool) heldObject = &spools[carried.index].object;
    if (carried.kind == GearKind::Round) heldObject = &looseRounds[carried.index];
    if (carried.kind == GearKind::Bomb) {
        heldObject = &bombMotion[carried.index].object;
        heldBomb = surplus[carried.index].kind;
    }
    if (bombCarryStage == BombCarryStage::Raising && bombLift <= 0.02) heldObject = nullptr;
    if (carrySensor.name[0] && (!heldObject || std::strcmp(carrySensor.name, heldObject->name) != 0)) {
        blasting::native::SetGearSensor(*loader, site, carrySensor, false);
        carrySensor = {};
    }
    if (heldObject) {
        const float carryHeading = blasting::native::EquipmentCarryHeading(site);
        auto point = blasting::CarryPosition(player, carryHeading, carried.kind, heldBomb);
        const float across = heldBomb != ChargeKind::Stock || carried.kind == GearKind::Round ? 1.57079633f : 0;
        float yaw = across - carryHeading;
        if (bombCarryStage == BombCarryStage::Raising) {
            point = liftStart.origin + (point - liftStart.origin) * bombLift;
            const auto startYaw = std::atan2(liftStart.front.x, liftStart.front.z);
            yaw = static_cast<float>(startYaw + std::remainder(yaw - startYaw, 6.283185307) * bombLift);
        }
        if (blasting::native::SetGearSensor(*loader, site, *heldObject, true)) {
            carrySensor = *heldObject;
            if (!blasting::native::PlaceSceneGear(*loader, site, *heldObject, point, yaw)) carried = {};
        } else {
            carried = {};
            loader->Toast("Could not lift this gear.");
        }
    }
    const bool hadBox = boxObject.name[0] != '\0';
    if (blasting::native::UpdateSceneGear(*loader, site, boxObject)) {
        wiring.boxPosition = PointArray(activeBoxSlot == truckDetonator
            ? boxObject.Point(blasting::truckConsoleAnchor) : boxObject.origin);
        wiring.boxPlaced = carried.kind != GearKind::Box;
    } else {
        if (carried.kind == GearKind::Box) carried = {};
        boxObject = {};
        if (hadBox || wiring.boxPlaced) {
            ResetDetonatorLeads(activeBoxSlot);
            wiring = {};
            timer = {};
            activeBoxSlot = -1;
        }
    }
    for (size_t slot = 0; slot < parkedBoxes.size(); ++slot) {
        auto& parked = parkedBoxes[slot];
        if (blasting::native::UpdateSceneGear(*loader, site, parked.object)) {
            parked.wiring.boxPosition = PointArray(slot == truckDetonator
                ? parked.object.Point(blasting::truckConsoleAnchor) : parked.object.origin);
            parked.wiring.boxPlaced = true;
        } else if (parked.object.name[0]) {
            ResetDetonatorLeads(static_cast<int>(slot));
            parked = {};
        }
    }
    for (auto& crate : supplyCrates) {
        if (crate.name[0] && !blasting::native::UpdateSceneGear(*loader, site, crate)) crate = {};
    }

    for (size_t i = 0; i < spools.size(); ++i) {
        auto& spool = spools[i];
        if (!spool.id) continue;
        const bool held = carried == Gear{GearKind::Spool, i};
        if (blasting::native::UpdateSceneGear(*loader, site, spool.object)) {
            spool.pos = PointArray(spool.object.origin);
        } else {
            if (spool.row >= 0) {
                if (spool.boxSlot == activeBoxSlot) timer.DisconnectAfter(spool.row, spool.order);
                else if (spool.boxSlot >= 0) parkedBoxes[spool.boxSlot].timer.DisconnectAfter(spool.row, spool.order);
            }
            if (held) carried = {};
            spool = {};
        }
    }

    const auto vehicle = onFoot ? uintptr_t{0} : loader->Controlled(site);
    const bool driving = vehicle && hasPlayer;
    const blasting::Vec3 vehiclePosition{position[0], position[1], position[2]};
    const double travel = (vehiclePosition - lastVehiclePosition).Length();
    const bool moving = driving && previousVehicle == vehicle && travel > 0.015 && travel < 5;
    const auto chance = [](int percent) { return std::uniform_int_distribution<int>{1, 100}(impactRandom) <= percent; };
    const auto ground = blasting::native::GroundFor(loader->game, site);
    for (size_t i = 0; i < surplus.size(); ++i) {
        auto& charge = surplus[i];
        auto& motion = bombMotion[i];
        if (!charge.id.key) continue;
        const bool held = carried == Gear{GearKind::Bomb, i};
        if (!blasting::native::UpdateSceneGear(*loader, site, motion.object)) {
            if (held) carried = {};
            charge = {};
            motion = {};
            continue;
        }
        const auto point = motion.object.origin;
        charge.pos = PointArray(point);
        if (held || !surplusReady) continue;
        if (motion.dropTick >= 0) {
            double floor = 0;
            const bool onGround = ground(point.x, point.z, floor) && point.y <= floor + 0.16;
            if (onGround || charges.tick - motion.dropTick >= 90) {
                motion.dropTick = -1;
                if (onGround && motion.releaseY - point.y > 0.28 && chance(12) && FireBomb(site, charge)) {
                    loader->Toast("A dropped surplus bomb went off.");
                    continue;
                }
            }
        } else if (charge.kind == ChargeKind::Surplus500) {
            // A chain can lift the heavy bomb. A fall from the chain uses the same ground-impact check.
            double floor = 0;
            if (ground(point.x, point.z, floor)) {
                const double rest = motion.object.front.y < -.70
                    ? motion.object.Point({0, blasting::BombBodyRadius(charge.kind), blasting::BombTail(charge.kind)}).y
                    : point.y;
                const double clearance = rest - floor;
                if (clearance > 0.55) motion.releaseY = std::max(motion.releaseY, clearance);
                else if (clearance <= 0.16) {
                    const bool fell = motion.releaseY > 0.55;
                    motion.releaseY = 0;
                    if (fell && chance(12) && FireBomb(site, charge)) {
                        loader->Toast("A dropped surplus bomb went off.");
                        continue;
                    }
                }
            }
        }
        const double footprint = 1.1 + blasting::BombBodyRadius(charge.kind);
        const bool contact = driving && blasting::VehicleCrossed(moving ? lastVehiclePosition : vehiclePosition,
            vehiclePosition, point, footprint);
        const bool ranOver = moving && contact && !motion.underVehicle;
        motion.underVehicle = contact;
        if (ranOver && chance(35) && FireBomb(site, charge)) {
            loader->Toast("A surplus bomb went off under the vehicle.");
            continue;
        }
        if (charge.id.key) charges.charges[charges.count++] = charge;
    }
    previousVehicle = driving ? vehicle : 0;
    lastVehiclePosition = vehiclePosition;
    DeploySpareSpool(site);
    AdvanceTruckUnload(site);
    DeploySupply(site);
}
