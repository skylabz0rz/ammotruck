struct StrikeMapProjection {
    ImVec2 origin, size;
    blasting::Vec3 worldOrigin;
    double metersPerPixel = 0;

    ImVec2 Pixel(blasting::Vec3 point) const {
        return {origin.x + static_cast<float>((point.x - worldOrigin.x) / metersPerPixel),
                origin.y + static_cast<float>((point.z - worldOrigin.z) / metersPerPixel)};
    }
    blasting::Vec3 World(ImVec2 point) const {
        return worldOrigin + blasting::Vec3{(point.x - origin.x) * metersPerPixel, 0,
                                           (point.y - origin.y) * metersPerPixel};
    }
};

bool ReadStrikeMap(uintptr_t site, StrikeMapProjection& projection) {
    // Escape's map uses the playable rectangle and keeps its X/Z scale uniform.
    using blasting::native::Read;
    __try {
        const double cell = Read<float>(site + blasting::native::terrainCellSize);
        const int w = Read<int>(site + 0x2c28), h = Read<int>(site + 0x2c2c);
        if (!(cell > .01 && cell < 25 && w > 0 && w <= 16384 && h > 0 && h <= 16384)
            || !(projection.size.x >= 96 && projection.size.y >= 96)
            || !std::isfinite(projection.origin.x + projection.origin.y + projection.size.x + projection.size.y)) return false;
        projection.worldOrigin = {Read<int>(site + 0x2c20) * cell, 0, Read<int>(site + 0x2c24) * cell};
        projection.metersPerPixel = std::max(w * cell / projection.size.x, h * cell / projection.size.y);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void DrawStrikeRoute(ImDrawList& draw, const blasting::native::GroundQuery& ground, const StrikeMapProjection& projection) {
    auto& draft = strikeDraft;
    const ImVec2 min = projection.origin;
    const ImVec2 max{min.x + projection.size.x, min.y + projection.size.y};
    const float s = std::min(paper::S(), (projection.size.x - 12) / 314.f);
    const ImVec2 mouse = ImGui::GetMousePos();
    const ImRect map{min, max};
    const ImRect panel{{min.x + 6 * s, min.y + 6 * s}, {min.x + 314 * s, min.y + 76 * s}};
    const bool blocked = ImGui::GetTopMostPopupModal() != nullptr;
    const bool clicked = !blocked && ImGui::IsMouseClicked(ImGuiMouseButton_Left, false);
    const int frame = ImGui::GetFrameCount();
    if ((draft.frame != frame - 1 && draft.frame != frame) || blocked) draft.drawing = false;
    draft.frame = frame;
    if (clicked && map.Contains(mouse) && !panel.Contains(mouse)) {
        draft.route = {};
        draft.drawing = true;
        draft.invalid = false;
    }
    if (draft.drawing && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const auto point = projection.World({std::clamp(mouse.x, min.x, max.x), std::clamp(mouse.y, min.y, max.y)});
        double floor = 0;
        if (ground(point.x, point.z, floor)) draft.route.Add(point);
    } else {
        draft.drawing = false;
    }

    draw.PushClipRect(min, max, false);
    if (draft.route.count > 1) {
        ImVec2 pixels[blasting::AirRoute::maxPoints];
        for (size_t i = 0; i < draft.route.count; ++i) pixels[i] = projection.Pixel(draft.route.points[i]);
        draw.AddPolyline(pixels, static_cast<int>(draft.route.count), IM_COL32(42, 45, 26, 245), 0, 5 * s);
        draw.AddPolyline(pixels, static_cast<int>(draft.route.count), IM_COL32(211, 250, 148, 255), 0, 2 * s);
        for (int i = 0; i < draft.count; ++i) {
            const auto p = projection.Pixel(draft.route.PointAt(draft.route.DropDistance(i, draft.count)));
            draw.AddCircleFilled(p, 4.5f * s, IM_COL32(47, 38, 21, 255));
            draw.AddCircleFilled(p, 3 * s, IM_COL32(251, 188, 80, 255));
        }
    }
    draw.AddRectFilled(panel.Min, panel.Max, IM_COL32(235, 218, 163, 255), 2 * s);
    draw.AddRect(panel.Min, panel.Max, paper::kRule, 2 * s);
    char summary[64];
    snprintf(summary, sizeof summary, "FLYOVER  /  %d x %d lb", draft.count,
             draft.kind == ChargeKind::Surplus500 ? 500 : 100);
    draw.AddText(paper::fBold, 15 * s, {panel.Min.x + 8 * s, panel.Min.y + 4 * s}, paper::kInk, summary);
    draw.AddText(paper::fLabel, 13 * s, {panel.Min.x + 8 * s, panel.Min.y + 22 * s}, paper::kInk,
                 draft.invalid ? "Keep the route on the mapped terrain." : "Hold left mouse and drag across the map.");
    const auto button = [&](float x, float width, const char* label, bool enabled) {
        const ImVec2 a{panel.Min.x + x * s, panel.Min.y + 43 * s};
        const ImRect bounds{a, {a.x + width * s, a.y + 21 * s}};
        const bool hover = enabled && !blocked && bounds.Contains(mouse);
        const auto bg = hover ? IM_COL32(192, 176, 111, 255) : IM_COL32(218, 199, 142, 255);
        draw.AddRectFilled(bounds.Min, bounds.Max, bg, 2 * s);
        draw.AddRect(bounds.Min, bounds.Max, paper::kRule, 2 * s);
        draw.AddText(paper::fBold, 13 * s, {a.x + 6 * s, a.y + 3 * s}, enabled ? paper::kInk : paper::kMuted, label);
        return clicked && hover;
    };
    const bool requested = button(8, 115, "Request flyover", !draft.drawing && draft.route.Length() >= 5 && !airstrike.Active());
    const bool clear = button(130, 75, "Clear path", draft.route.count > 0);
    const bool cancel = button(212, 65, "Cancel", true);
    draw.PopClipRect();
    if (requested) {
        if (blasting::PlanAirstrike(airstrike, draft.route, draft.kind, draft.count, charges.tick, ground)) {
            loader->Toast("Flyover queued. Close the map to watch.");
            loader->Log(modId, "site tick %d: Escape map requested flyover with %d drops", charges.tick, draft.count);
            draft = {};
        } else {
            draft.invalid = true;
        }
    } else if (clear) {
        draft.route = {};
        draft.invalid = false;
    } else if (cancel) {
        draft = {};
    }
}

using EscapeMap = int (*)(ImDrawList*, uintptr_t, uintptr_t, uint64_t, uint64_t, uintptr_t);
EscapeMap stockEscapeMap = nullptr;

void DrawQuarryMapMarker(ImDrawList& draw, const blasting::native::GroundQuery& ground, const StrikeMapProjection& projection) {
    auto& gun = howitzers[howitzerMapSlot];
    const auto min = projection.origin;
    const ImVec2 max{min.x + projection.size.x, min.y + projection.size.y};
    const float scale = std::min(paper::S(), (projection.size.x - 10) / 305.f);
    const ImRect title{{min.x + 6 * scale, min.y + 6 * scale}, {min.x + 304 * scale, min.y + 58 * scale}};
    const ImRect cancel{{title.Max.x - 69 * scale, title.Min.y + 4 * scale},
                        {title.Max.x - 5 * scale, title.Min.y + 24 * scale}};
    const auto mouse = ImGui::GetMousePos();
    const bool hover = cancel.Contains(mouse);
    draw.PushClipRect(min, max, false);
    const auto muzzle = projection.Pixel(gun.trailer.origin);
    draw.AddCircleFilled(muzzle, 3.4f * scale, IM_COL32(233, 236, 187, 255));
    if (gun.target.set) {
        const auto mark = projection.Pixel(gun.target.point);
        draw.AddCircle(mark, 6 * scale, IM_COL32(255, 204, 99, 255), 16, 2 * scale);
    }
    draw.AddRectFilled(title.Min, title.Max, paper::kPaper, 2 * scale);
    draw.AddRect(title.Min, title.Max, paper::kRule, 2 * scale);
    draw.AddText(paper::fBold, 15 * scale, {title.Min.x + 8 * scale, title.Min.y + 6 * scale}, paper::kInk,
                 "HOWITZER MARKER");
    draw.AddText(paper::fLabel, 13 * scale, {title.Min.x + 8 * scale, title.Min.y + 28 * scale}, paper::kInk,
                 "Click the site to place a marker.");
    draw.AddRectFilled(cancel.Min, cancel.Max, hover ? IM_COL32(192, 176, 111, 255) : paper::kPaperBot, 2 * scale);
    draw.AddText(paper::fLabel, 13 * scale, {cancel.Min.x + 8 * scale, cancel.Min.y + 3 * scale}, paper::kInk, "Cancel");
    draw.PopClipRect();
    if (ImGui::GetTopMostPopupModal() || !ImGui::IsMouseClicked(ImGuiMouseButton_Left, false)) return;
    if (hover) {
        howitzerMapSlot = -1;
    } else if (ImRect(min, max).Contains(mouse) && !title.Contains(mouse)
        && MarkQuarryTarget(gun, projection.World(mouse), ground)) {
        howitzerMapSlot = -1;
        loader->Toast("Marker placed. Close the map and return to the howitzer controls.");
    }
}

int EscapeMapWithStrikeRoute(ImDrawList* draw, uintptr_t site, uintptr_t texture, uint64_t origin,
                             uint64_t size, uintptr_t options) {
    const int result = stockEscapeMap(draw, site, texture, origin, size, options);
    StateLock guard;
    if (!guard.held || (!strikeDraft.count && howitzerMapSlot < 0) || site != currentSite || !available || !draw
        || !blasting::native::SinglePlayer(site) || loader->Session(nullptr)) return result;
    StrikeMapProjection projection{};
    std::memcpy(&projection.origin, &origin, sizeof origin);
    std::memcpy(&projection.size, &size, sizeof size);
    MLImGui frame{};
    if (ReadStrikeMap(site, projection) && loader->ImGui(&frame)) {
        paper::Begin(frame);
        const auto ground = blasting::native::GroundFor(loader->game, site);
        if (howitzerMapSlot >= 0 && howitzers[howitzerMapSlot].trailer.name[0])
            DrawQuarryMapMarker(*draw, ground, projection);
        else if (strikeDraft.count) DrawStrikeRoute(*draw, ground, projection);
    }
    return result;
}

bool HookStrikeMap() {
    void* original = nullptr;
    const bool hooked = loader->HookCall(modId, 0x12b8150, 0x12ed490, reinterpret_cast<void*>(&EscapeMapWithStrikeRoute), &original);
    stockEscapeMap = reinterpret_cast<EscapeMap>(original);
    return hooked;
}
