namespace {

using blasting::Vec3;
using blasting::ChargeId;

enum class EndKind { Box, Charge, Spool, Hand };

struct Anchor {
    Vec3 position;
    EndKind kind;
    ChargeId id{};
};

struct Span {
    blasting::CableSpan cable;
    blasting::SurfaceCable surface;
    int row = -1;
    int boxSlot = -1;
    ImU32 color = 0;
    Anchor first{}, last{};
    bool seen = false;
};

constexpr size_t maxSpans = blasting::SiteCharges::limit + spools.size() + parkedBoxes.size() * blasting::Timer::lineCount;
std::array<Span, maxSpans> spans;
bool visualBoxPlaced = false;
bool worldWiresReady = false;
int lastCableTick = -1;

void ClearWorldWires() {
    for (auto& span : spans) span.row = -1;
    visualBoxPlaced = false;
    lastCableTick = -1;
}

bool SameEndpoint(const Anchor& a, const Anchor& b) {
    return a.kind == b.kind && a.id == b.id;
}

bool FreeCableEnd(const Anchor& endpoint) {
    return endpoint.kind == EndKind::Hand || endpoint.kind == EndKind::Spool;
}

void StepSpan(int boxSlot, int row, ImU32 color, const Anchor& a, const Anchor& b, int tick,
              const blasting::native::GroundQuery& ground, bool movingBox = false) {
    Span* slot = nullptr;
    Span* continuing = nullptr;
    for (auto& entry : spans) {
        if (entry.row == row && entry.boxSlot == boxSlot && SameEndpoint(entry.first, a)) {
            if (SameEndpoint(entry.last, b)) {
                slot = &entry;
                continuing = nullptr;
                break;
            }
            if (!entry.seen && ((FreeCableEnd(entry.last) && b.kind == EndKind::Box)
                || (entry.last.kind == EndKind::Box && FreeCableEnd(b))
                || (FreeCableEnd(entry.last) && FreeCableEnd(b) && entry.last.id == b.id))) {
                continuing = &entry;
            }
        }
        if (entry.row < 0 && !slot) slot = &entry;
    }
    if (continuing) slot = continuing;
    if (!slot) return;
    if (slot->row < 0) slot->cable.count = 0;
    slot->row = row;
    slot->boxSlot = boxSlot;
    slot->color = color;
    slot->first = a;
    slot->last = b;
    slot->seen = true;
    slot->cable.Step(a.position, b.position, b.kind == EndKind::Hand || movingBox, tick, ground);
    slot->surface.Trace(slot->cable, ground.cell, ground);
}

void TraceBoxWires(const blasting::SceneGear* box, const blasting::Timer& controller, int boxSlot,
                   int tick, const blasting::native::GroundQuery& ground, bool movingBox = false) {
    struct Link { Anchor anchor; int row; uint64_t order; };
    std::array<Link, blasting::SiteCharges::limit + spools.size()> ordered{};
    size_t nordered = 0;
    for (size_t i = 0; i < charges.count; ++i) {
        const auto& charge = charges.charges[i];
        const int row = controller.Row(charge.id);
        if (row < 0) continue;
        Vec3 collar = Vec3::From(charge.pos) + Vec3{0, 0.07, 0};
        if (charge.kind != ChargeKind::Stock) {
            const auto bomb = std::find_if(surplus.begin(), surplus.end(), [&](const auto& item) { return item.id == charge.id; });
            if (bomb == surplus.end()) continue;
            const auto& pose = bombMotion[bomb - surplus.begin()].object;
            collar = blasting::BombNose(pose, charge.kind);
        }
        double floor = 0;
        if (ground(collar.x, collar.z, floor)) collar.y = std::max(collar.y, floor + 0.085);
        ordered[nordered++] = {{collar, EndKind::Charge, charge.id}, row, controller.Order(charge.id)};
    }
    for (size_t i = 0; i < spools.size(); ++i) {
        const auto& spool = spools[i];
        if (!spool.id || spool.row < 0 || spool.boxSlot != boxSlot) continue;
        const bool inHand = carried == blasting::Gear{blasting::GearKind::Spool, i};
        const Vec3 connector = spool.object.Point({0, 0.23, 0});
        const auto order = spool.order ? spool.order : std::numeric_limits<uint64_t>::max();
        ordered[nordered++] = {{connector, inHand ? EndKind::Hand : EndKind::Spool, {spool.id, -3}}, spool.row, order};
    }
    std::sort(ordered.begin(), ordered.begin() + nordered, [](const Link& a, const Link& b) { return a.order < b.order; });
    for (size_t row = 0; row < controller.lines.size(); ++row) {
        const auto color = wireColors[static_cast<int>(controller.lines[row].wire)];
        Anchor previous{};
        bool hasPrevious = false;
        for (size_t i = 0; i < nordered; ++i) {
            const auto& link = ordered[i];
            if (link.row != static_cast<int>(row)) continue;
            if (hasPrevious) StepSpan(boxSlot, static_cast<int>(row), color, previous, link.anchor, tick, ground);
            previous = link.anchor;
            hasPrevious = true;
        }
        if (hasPrevious && box && controller.lines[row].connected) {
            auto socket = box->Point(boxSlot == truckDetonator
                ? blasting::TruckConsoleSocket(row)
                : Vec3{(static_cast<double>(row) - 2.5) * 0.079, 0.25, -0.247});
            double floor = 0;
            if (ground(socket.x, socket.z, floor)) socket.y = std::max(socket.y, floor + 0.09);
            StepSpan(boxSlot, static_cast<int>(row), color, previous, {socket, EndKind::Box}, tick, ground, movingBox);
        }
    }

}

void UpdateWorldWires(uintptr_t site, int tick) {
    if (!worldWiresReady) {
        if (visualBoxPlaced) ClearWorldWires();
        return;
    }
    if (lastCableTick == tick) return;
    if (lastCableTick > tick) ClearWorldWires();
    lastCableTick = tick;
    const auto ground = blasting::native::GroundFor(loader->game, site);
    visualBoxPlaced = true;
    for (auto& span : spans) span.seen = false;
    const bool heldBox = carried.kind == blasting::GearKind::Box && boxObject.name[0];
    TraceBoxWires(wiring.boxPlaced || heldBox ? &boxObject : nullptr, timer, activeBoxSlot, tick, ground,
                  heldBox || activeBoxSlot == truckDetonator);
    for (size_t i = 0; i < parkedBoxes.size(); ++i) {
        const auto& parked = parkedBoxes[i];
        if (parked.wiring.boxPlaced) TraceBoxWires(&parked.object, parked.timer, static_cast<int>(i), tick, ground,
                                                 i == truckDetonator);
    }
    for (auto& span : spans) if (!span.seen) span.row = -1;
}

ImVec2 ScreenPoint(blasting::ClipPoint p, const ImGuiViewport& viewport) {
    return ImVec2(viewport.Pos.x + static_cast<float>((p.x / p.w + 1) * 0.5 * viewport.Size.x),
                  viewport.Pos.y + static_cast<float>((1 - p.y / p.w) * 0.5 * viewport.Size.y));
}

bool VisiblePoint(blasting::ClipPoint p) {
    return p.w > 0.09 && std::abs(p.x) <= p.w && std::abs(p.y) <= p.w;
}

Vec3 TruckLocalPoint(const blasting::SceneGear& truck, Vec3 point) {
    const auto d = point - truck.origin;
    const auto project = [&](Vec3 axis) { return axis.x * d.x + axis.y * d.y + axis.z * d.z; };
    return {project(truck.right), project(truck.up), project(truck.front)};
}

bool solidRayReady = false;

bool ShockWaveActive(const ShockWave& wave) {
    return wave.Active(charges.tick);
}

template<class Visible>
void DrawShockFront(ImDrawList& draw, const ImGuiViewport& viewport, const blasting::native::WorldView& view,
                    const blasting::native::GroundQuery& ground, const Visible& visible, const ShockWave& wave,
                    int sectors) {
    constexpr double turn = 6.283185307179586;
    const double age = static_cast<double>(charges.tick - wave.tick) / ShockWave::frontTicks;
    if (age >= 1) return;
    const double radius = wave.Radius(age);
    const double fade = (1 - age) * (1 - age);
    const auto dust = IM_COL32(214, 174, 121, static_cast<int>(70 * fade));
    const auto rim = IM_COL32(241, 218, 175, static_cast<int>(158 * fade));
    blasting::ClipPoint previous{};
    bool previousVisible = false;
    for (int sector = 0; sector <= sectors; ++sector) {
        const double angle = turn * sector / sectors;
        const double x = wave.position.x + radius * std::cos(angle);
        const double z = wave.position.z + radius * std::sin(angle);
        double floor = 0;
        const bool sampled = ground(x, z, floor);
        const Vec3 point{x, floor + .26 + .35 * age, z};
        auto projected = view.Project(point);
        const bool shown = sampled && projected.w > .09 && std::abs(projected.x) < 1.15 * projected.w
            && std::abs(projected.y) < 1.15 * projected.w && visible(point);
        auto a = previous;
        auto b = projected;
        if (previousVisible && shown && blasting::ClipCable(a, b)) {
            const auto from = ScreenPoint(a, viewport);
            const auto to = ScreenPoint(b, viewport);
            const float width = std::clamp(static_cast<float>(viewport.Size.y * (wave.Large() ? .11 : .086) / (a.w + b.w)), 1.3f, 17.f);
            draw.AddLine(from, to, dust, width * 2.5f);
            draw.AddLine(from, to, rim, width * .60f);
        }
        previous = projected;
        previousVisible = shown;
    }
}

template<class Visible>
void DrawShockWaves(ImDrawList& draw, const ImGuiViewport& viewport, const blasting::native::WorldView& view,
                    const blasting::native::GroundQuery& ground, const Visible& visible) {
    const auto active = static_cast<unsigned>(std::count_if(shockWaves.begin(), shockWaves.end(), ShockWaveActive));
    if (!active) return;
    for (const auto& wave : shockWaves) {
        if (!ShockWaveActive(wave)) continue;
        DrawShockFront(draw, viewport, view, ground, visible, wave, std::clamp(190 / static_cast<int>(active), 18, 72));
        const unsigned count = std::min(wave.Large() ? 108u : 48u, 288 / active);
        for (unsigned i = 0; i < count; ++i) {
            blasting::SweptDirt dirt{};
            if (!blasting::SampleSweptDirt(wave, charges.tick, i, dirt)) continue;
            auto point = wave.position + dirt.offset;
            double floor = 0;
            if (!ground(point.x, point.z, floor)) continue;
            point.y = floor + dirt.offset.y;
            const auto projected = view.Project(point);
            if (!VisiblePoint(projected) || !visible(point)) continue;
            const auto at = ScreenPoint(projected, viewport);
            const float size = std::clamp(static_cast<float>(viewport.Size.y * dirt.size / projected.w), 1.f, 42.f);
            if (dirt.clod) {
                draw.AddTriangleFilled({at.x - size, at.y + .2f * size}, {at.x + .2f * size, at.y - .7f * size},
                                       {at.x + .8f * size, at.y + .6f * size},
                                       IM_COL32(142, 97, 62, static_cast<int>(235 * dirt.opacity)));
            } else {
                const int alpha = static_cast<int>(55 * dirt.opacity);
                draw.AddCircleFilled(at, size, IM_COL32(186, 140, 95, alpha / 2), 9);
                draw.AddCircleFilled(at, size * .58f, IM_COL32(222, 180, 128, alpha), 8);
            }
        }
    }
}

template<class Visible>
void DrawQuarryAim(ImDrawList& draw, const ImGuiViewport& viewport, const blasting::native::WorldView& view,
                   const Visible& visible) {
    const auto& target = howitzers[howitzerPanel].target;
    const auto& path = target.preview;
    constexpr auto ink = IM_COL32(192, 242, 137, 218);
    bool lastShown = false;
    blasting::ClipPoint last{};
    for (size_t i = 0; i < path.count; ++i) {
        const auto point = path.points[i];
        const auto clip = view.Project(point);
        const bool shown = clip.w > .09 && std::abs(clip.x) < 1.15 * clip.w
            && std::abs(clip.y) < 1.15 * clip.w && visible(point);
        auto a = last, b = clip;
        if (shown && lastShown && i % 2 && blasting::ClipCable(a, b))
            draw.AddLine(ScreenPoint(a, viewport), ScreenPoint(b, viewport), ink, 2.0f);
        last = clip;
        lastShown = shown;
    }
    const auto marker = [&](Vec3 point, ImU32 color, double radius) {
        point.y += .12;
        const auto clip = view.Project(point);
        if (!VisiblePoint(clip) || !visible(point)) return;
        const auto screen = ScreenPoint(clip, viewport);
        const float r = std::clamp(static_cast<float>(viewport.Size.y * radius / clip.w), 5.f, 20.f);
        draw.AddCircle(screen, r, color, 18, 1.5f);
        draw.AddLine({screen.x - r * 1.35f, screen.y}, {screen.x + r * 1.35f, screen.y}, color);
        draw.AddLine({screen.x, screen.y - r * 1.35f}, {screen.x, screen.y + r * 1.35f}, color);
    };
    if (target.set) marker(target.point, IM_COL32(252, 211, 115, 242), .29);
    if (path.hit) marker(path.impact, ink, .22);
}

void DrawSoftSmoke(ImDrawList& draw, ImVec2 center, float radius, ImU32 color) {
    constexpr int sides = 14;
    const auto uv = draw._Data->TexUvWhitePixel;
    draw.PrimReserve(sides * 3, sides + 1);
    const auto base = static_cast<ImDrawIdx>(draw._VtxCurrentIdx);
    const ImU32 edge = color & ~IM_COL32_A_MASK;
    draw.PrimWriteVtx(center, uv, color);
    for (int i = 0; i < sides; ++i) {
        const float angle = 6.2831853f * i / sides;
        const auto ring = static_cast<ImDrawIdx>(base + i + 1);
        draw.PrimWriteVtx({center.x + radius * std::cos(angle), center.y + radius * .83f * std::sin(angle)}, uv, edge);
        draw.PrimWriteIdx(base);
        draw.PrimWriteIdx(ring);
        draw.PrimWriteIdx(static_cast<ImDrawIdx>(base + (i + 1) % sides + 1));
    }
}

template<class Visible, class TerrainVisible>
void DrawHowitzerEffects(ImDrawList& draw, const ImGuiViewport& viewport, const blasting::native::WorldView& view,
                         const Visible& visible, const TerrainVisible& terrainVisible) {
    for (const auto& shot : howitzerShots) {
        if (!shot.Visible(charges.tick)) continue;
        const int age = charges.tick - shot.projectile.release;
        if (age < blasting::QuarryShot::smokeTicks) {
            for (unsigned i = 0; i < 24; ++i) {
                blasting::QuarryPuff puff;
                if (!blasting::SampleQuarrySmoke(shot, charges.tick, i, puff)) continue;
                const auto clip = view.Project(puff.position);
                if (!VisiblePoint(clip) || !terrainVisible(puff.position)) continue;
                const float radius = std::clamp(static_cast<float>(viewport.Size.y * puff.radius / clip.w), 2.f, 150.f);
                const int light = static_cast<int>(94 + 104 * puff.shade);
                DrawSoftSmoke(draw, ScreenPoint(clip, viewport), radius,
                              IM_COL32(light + 13, light + 10, light + 6, static_cast<int>(255 * puff.opacity)));
            }
        }
        if (age >= 0 && age < 14) {
            const Vec3 flash = shot.muzzle + shot.direction * (.47 + age * .064);
            const auto clip = view.Project(flash);
            if (VisiblePoint(clip) && terrainVisible(flash)) {
                const auto screen = ScreenPoint(clip, viewport);
                const float width = std::clamp(static_cast<float>(viewport.Size.y * (.72 + .044 * age) / clip.w), 6.f, 125.f);
                DrawSoftSmoke(draw, screen, width, IM_COL32(255, 155, 49, 252 - age * 17));
                draw.AddCircleFilled(screen, width * .32f, IM_COL32(255, 237, 174, 248 - age * 17), 12);
            }
        }

        blasting::ClipPoint previous{};
        bool lastShown = false;
        for (size_t i = 0; i < shot.count; ++i) {
            const auto& node = shot.trail[(shot.first + i) % shot.trail.size()];
            const int life = charges.tick - node.tick;
            if (life >= blasting::QuarryShot::trailTicks) continue;
            const auto here = view.Project(node.position);
            const bool shown = here.w > .09 && std::abs(here.x) <= here.w * 1.15
                && std::abs(here.y) <= here.w * 1.15 && visible(node.position);
            auto a = previous, b = here;
            if (shown && lastShown && blasting::ClipCable(a, b)) {
                const auto from = ScreenPoint(a, viewport), to = ScreenPoint(b, viewport);
                const float width = std::clamp(static_cast<float>(viewport.Size.y * .35 / (a.w + b.w)), 3.5f, 12.f);
                const auto opacity = 1 - static_cast<float>(life) / blasting::QuarryShot::trailTicks;
                draw.AddLine(from, to, IM_COL32(214, 198, 162, static_cast<int>(112 * opacity)), width * 2.1f);
                draw.AddLine(from, to, IM_COL32(255, 227, 163, static_cast<int>(231 * opacity * opacity)), width * .72f);
            }
            previous = here;
            lastShown = shown;
        }
        if (!shot.projectile.finished) {
            const auto tip = shot.projectile.Nose(blasting::quarryRoundLength);
            const auto head = view.Project(tip);
            if (!VisiblePoint(head) || !visible(tip)) continue;
            const auto p = ScreenPoint(head, viewport);
            const float r = std::clamp(static_cast<float>(viewport.Size.y * .16 / head.w), 3.2f, 13.f);
            DrawSoftSmoke(draw, p, r * 2.45f, IM_COL32(255, 176, 68, 212));
            draw.AddCircleFilled(p, r, IM_COL32(255, 231, 158, 255), 8);
        } else if (shot.landed && charges.tick - shot.stopped < 75) {
            const float life = static_cast<float>(charges.tick - shot.stopped) / 75.f;
            const auto puff = shot.impact + Vec3{0, .7 + 3 * life, 0};
            const auto clip = view.Project(puff);
            if (!VisiblePoint(clip) || !terrainVisible(puff)) continue;
            const auto p = ScreenPoint(clip, viewport);
            const float radius = std::clamp(static_cast<float>(viewport.Size.y * (1.4 + 3 * life) / clip.w), 5.f, 180.f);
            DrawSoftSmoke(draw, p, radius, IM_COL32(190, 141, 96, static_cast<int>(210 * (1 - life))));
            if (life < .22f) draw.AddCircleFilled(p, radius * .45f, IM_COL32(255, 199, 104, 235), 14);
        }
    }
}

void DrawHowitzerFlight() {
    const blasting::QuarryShot* latest = nullptr;
    for (const auto& shot : howitzerShots)
        if (shot.Visible(charges.tick) && (!latest || shot.projectile.release > latest->projectile.release)) latest = &shot;
    if (!latest || latest->projectile.release > charges.tick) return;
    const auto& shot = *latest;
    const auto& viewport = *ImGui::GetMainViewport();
    const float s = paper::S();
    const ImVec2 top{viewport.Pos.x + (viewport.Size.x - 324 * s) * .5f, viewport.Pos.y + 71 * s};
    const ImVec2 bottom{top.x + 324 * s, top.y + 86 * s};
    auto& draw = *ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
    draw.AddRectFilled(top, bottom, IM_COL32(21, 34, 26, 230), 5 * s);
    const auto point = shot.landed ? shot.impact : shot.projectile.position;
    const double traveled = blasting::QuarryMiss(shot.muzzle, point);
    char status[74]{};
    const char* state = shot.landed ? "Impact" : shot.projectile.finished ? "Flight ended"
        : charges.tick - shot.projectile.release < 8 ? "Launched" : "In flight";
    std::snprintf(status, sizeof status, "Howitzer  |  %s  |  %.0f m", state, traveled);
    draw.AddText({top.x + 12 * s, top.y + 7 * s}, IM_COL32(233, 238, 218, 255), status);
    double range = std::max(10., traveled), high = std::max(shot.muzzle.y + 5, point.y + 2);
    double low = std::min(shot.muzzle.y - 2, point.y - 2);
    for (size_t i = 0; i < shot.plan.count; ++i) {
        const auto p = shot.plan.points[i];
        range = std::max(range, blasting::QuarryMiss(shot.muzzle, p));
        high = std::max(high, p.y + 2);
        low = std::min(low, p.y - 2);
    }
    const auto pixel = [&](Vec3 p) {
        return ImVec2{top.x + static_cast<float>(12 + 300 * blasting::QuarryMiss(shot.muzzle, p) / range) * s,
                      bottom.y - static_cast<float>(10 + 48 * (p.y - low) / (high - low)) * s};
    };
    for (size_t i = 1; i < shot.plan.count; ++i)
        draw.AddLine(pixel(shot.plan.points[i - 1]), pixel(shot.plan.points[i]), IM_COL32(138, 172, 129, 215), 1.5f * s);
    const auto dot = pixel(point);
    const ImU32 ink = shot.landed ? IM_COL32(255, 167, 92, 255) : IM_COL32(255, 232, 156, 255);
    draw.AddCircleFilled(dot, 3.8f * s, ink, 12);
    if (shot.landed) draw.AddCircle(dot, 7 * s, ink, 16, 1.4f * s);
}

template<class Visible>
void DrawFlyover(ImDrawList& draw, const ImGuiViewport& viewport, const blasting::native::WorldView& view,
                 const Visible& visible) {
    const auto plane = airstrike.Plane(charges.tick);
    const auto forward = airstrike.Forward(charges.tick);
    const Vec3 right{forward.z, 0, -forward.x};
    const auto center = view.Project(plane);
    if (charges.tick <= airstrike.ReleaseTick(airstrike.route.Length()) + blasting::Airstrike::exitTicks
        && center.w > .09 && std::abs(center.x) < center.w * 1.3 && std::abs(center.y) < center.w * 1.3
        && visible(plane)) {
        const auto panel = [&](const std::initializer_list<Vec3>& vertices, ImU32 color) {
            ImVec2 points[8]{};
            int count = 0;
            for (const auto v : vertices) {
                const auto clip = view.Project(plane + right * v.x + Vec3{0, v.y, 0} + forward * v.z);
                if (clip.w <= .09) return;
                points[count++] = ScreenPoint(clip, viewport);
            }
            float area = 0;
            for (int i = 0; i < count; ++i) {
                const auto& a = points[i];
                const auto& b = points[(i + 1) % count];
                area += a.x * b.y - a.y * b.x;
            }
            if (area < 0) std::reverse(points, points + count);
            draw.AddConvexPolyFilled(points, count, color);
        };
        constexpr auto wing = IM_COL32(102, 112, 98, 255);
        constexpr auto body = IM_COL32(67, 78, 72, 255);
        panel({{-1, .2, 2}, {-10, .55, -.6}, {-10, .55, -1.8}, {-1, .2, -.9}}, wing);
        panel({{1, .2, 2}, {10, .55, -.6}, {10, .55, -1.8}, {1, .2, -.9}}, wing);
        panel({{-3.4, .8, -4.4}, {3.4, .8, -4.4}, {2.7, .8, -5.9}, {-2.7, .8, -5.9}}, wing);
        panel({{0, -.8, 6.5}, {1.15, -.55, 4.6}, {1.05, -.65, -3.6}, {.39, 0, -6.7},
               {-.39, 0, -6.7}, {-1.05, -.65, -3.6}, {-1.15, -.55, 4.6}}, body);
        for (const double x : {-6., -3., 3., 6.}) {
            panel({{x - .38, -.36, 1.1}, {x + .38, -.36, 1.1}, {x + .25, -.35, -1.75},
                   {x - .25, -.35, -1.75}}, body);
        }
    }
    for (size_t i = 0; i < airstrike.count; ++i) {
        const auto& drop = airstrike.drops[i];
        if (drop.finished || charges.tick < drop.release) continue;
        const auto point = drop.Nose(airstrike.kind);
        const auto clip = view.Project(point);
        if (!VisiblePoint(clip) || !visible(point)) continue;
        const auto head = ScreenPoint(clip, viewport);
        const auto tail = view.Project(drop.position * 2 - point);
        if (tail.w <= .09) continue;
        const auto end = ScreenPoint(tail, viewport);
        const float width = std::clamp(static_cast<float>(viewport.Size.y * .24 / clip.w), 1.f, 13.f);
        draw.AddLine(head, end, IM_COL32(58, 66, 43, 255), width);
        draw.AddCircleFilled(head, .5f * width, IM_COL32(105, 104, 61, 255));
    }
}

void DrawWorldWires(uintptr_t site) {
    const bool slingVisible = (truckUnload.order == Supply::SmallBomb || truckUnload.order == Supply::LargeBomb)
        && truckUnload.item.name[0] && !truckUnload.released && truckUnload.abortTick < 0;
    const bool waveVisible = std::any_of(shockWaves.begin(), shockWaves.end(), ShockWaveActive);
    const bool shotsVisible = std::any_of(howitzerShots.begin(), howitzerShots.end(),
        [](const auto& shot) { return shot.Visible(charges.tick); });
    const bool aiming = howitzerPanel >= 0 && howitzers[howitzerPanel].target.showPath;
    if (!worldWiresReady || (!visualBoxPlaced && !slingVisible && !waveVisible && !airstrike.Active() && !shotsVisible && !aiming)) return;
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    if (viewport.Size.x < 1 || viewport.Size.y < 1) return;
    blasting::native::WorldView view{};
    if (!blasting::native::CurrentView(loader->game, site, viewport.Size.x / viewport.Size.y, view)) return;
    const auto ground = blasting::native::GroundFor(loader->game, site);
    const auto terrainVisible = [&](Vec3 point) {
        return blasting::CableTerrainVisible(view.eye, point, ground.cell, ground);
    };
    const auto visibleFromCamera = [&](Vec3 point) {
        return terrainVisible(point)
            && (!solidRayReady || !blasting::native::SolidBetween(loader->game, site, view.eye, point));
    };
    auto& draw = *ImGui::GetBackgroundDrawList(ImGui::GetMainViewport());
    if (waveVisible) DrawShockWaves(draw, viewport, view, ground, visibleFromCamera);
    if (airstrike.Active()) DrawFlyover(draw, viewport, view, visibleFromCamera);
    if (shotsVisible) DrawHowitzerEffects(draw, viewport, view, visibleFromCamera, terrainVisible);
    if (aiming) DrawQuarryAim(draw, viewport, view, visibleFromCamera);
    const auto drawSection = [&](Vec3 from, Vec3 to, bool visibleFrom, bool visibleTo, ImU32 color) {
        if (!visibleFrom && !visibleTo) return;
        if (visibleFrom != visibleTo) {
            Vec3 visible = visibleFrom ? from : to;
            Vec3 hidden = visibleFrom ? to : from;
            for (int step = 0; step < 5; ++step) {
                const Vec3 middle = (visible + hidden) * .5;
                if (visibleFromCamera(middle)) visible = middle;
                else hidden = middle;
            }
            if (visibleFrom) to = visible;
            else from = visible;
        }
        auto a = view.Project(from);
        auto b = view.Project(to);
        if (!blasting::ClipCable(a, b)) return;
        const auto screenA = ScreenPoint(a, viewport);
        const auto screenB = ScreenPoint(b, viewport);
        const float thickness = std::clamp(static_cast<float>(viewport.Size.y * .035 / (a.w + b.w)), 1.55f, 5.f);
        draw.AddLine(screenA, screenB, IM_COL32(30, 29, 21, 230), thickness + 1.4f);
        draw.AddLine(screenA, screenB, color, thickness);
    };
    if (slingVisible) {
        const auto& [hook, nose, tail] = truckUnload.sling;
        for (const Vec3 lug : {nose, tail}) {
            auto from = hook;
            bool visible = visibleFromCamera(from);
            for (int step = 1; step <= 10; ++step) {
                const auto to = hook + (lug - hook) * (step / 10.0);
                const bool nextVisible = visibleFromCamera(to);
                drawSection(from, to, visible, nextVisible, IM_COL32(146, 141, 116, 255));
                from = to;
                visible = nextVisible;
            }
        }
    }
    if (!visualBoxPlaced) return;
    for (const auto& span : spans) {
        if (span.row < 0 || span.surface.count < 2) continue;
        const ImU32 color = span.color;
        int previousVisibility = -1;
        for (size_t i = 1; i < span.surface.count; ++i) {
            const auto& start = span.surface.points[i - 1];
            const auto& stop = span.surface.points[i];
            const int startVisibility = previousVisibility;
            previousVisibility = -1;
            auto a = view.Project(start.position);
            auto b = view.Project(stop.position);
            if (!blasting::ClipCable(a, b)) continue;
            const bool visibleA = startVisibility < 0 ? visibleFromCamera(start.position) : startVisibility != 0;
            const bool visibleB = visibleFromCamera(stop.position);
            previousVisibility = visibleB;
            const auto middle = (start.position + stop.position) * .5;
            if (visibleA == visibleB && visibleFromCamera(middle) != visibleA) {
                drawSection(start.position, middle, visibleA, !visibleA, color);
                drawSection(middle, stop.position, !visibleA, visibleB, color);
            } else {
                drawSection(start.position, stop.position, visibleA, visibleB, color);
            }
        }
        const auto drawConnector = [&](Vec3 position) {
            const auto end = view.Project(position);
            if (!VisiblePoint(end) || !visibleFromCamera(position)) return;
            const ImVec2 p = ScreenPoint(end, viewport);
            const float radius = std::clamp(static_cast<float>(viewport.Size.y * 0.017 / end.w), 2.15f, 7.0f);
            draw.AddCircleFilled(p, radius + 1.1f, IM_COL32(30, 29, 21, 255));
            draw.AddCircleFilled(p, radius, color);
        };
        drawConnector(span.surface.points[span.surface.count - 1].position);
        const bool startsLead = std::none_of(spans.begin(), spans.end(), [&](const Span& other) {
            return other.row == span.row && other.boxSlot == span.boxSlot && SameEndpoint(other.last, span.first);
        });
        if (startsLead) drawConnector(span.surface.points.front().position);
    }

}

} // namespace
