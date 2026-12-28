constexpr ImU32 quarryChartBg = IM_COL32(25, 41, 31, 255);
constexpr ImU32 quarryGrid = IM_COL32(127, 157, 115, 85);
constexpr ImU32 quarryPathColor = IM_COL32(186, 226, 135, 255);
constexpr ImU32 quarryMarkerColor = IM_COL32(252, 218, 134, 255);

double QuarrySiteSpan(const blasting::native::GroundQuery& ground) {
    return std::max(240., std::hypot(ground.maxX - ground.minX, ground.maxZ - ground.minZ) * 1.12);
}

void DrawQuarryCross(ImDrawList& draw, ImVec2 p, float size, ImU32 color) {
    draw.AddCircle(p, size, color, 16, 1.5f);
    draw.AddLine({p.x - size * 1.5f, p.y}, {p.x + size * 1.5f, p.y}, color);
    draw.AddLine({p.x, p.y - size * 1.5f}, {p.x, p.y + size * 1.5f}, color);
}

void DrawQuarryLocalMap(blasting::Howitzer& gun, const blasting::native::GroundQuery& ground, ImVec2 size) {
    const auto top = ImGui::GetCursorScreenPos();
    const ImVec2 bottom{top.x + size.x, top.y + size.y};
    const ImVec2 base{top.x + size.x * .5f, top.y + size.y * .5f};
    auto& map = gun.target.map;
    ImGui::InvisibleButton("##quarry_local_map", size, ImGuiButtonFlags_MouseButtonLeft
        | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const auto& io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    const bool panning = ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Right)
        || ImGui::IsMouseDragging(ImGuiMouseButton_Middle));
    if (ImGui::IsItemHovered()) {
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
        if (io.MouseWheel != 0)
            map.Zoom(io.MouseWheel, (mouse.x - base.x) / size.y, (mouse.y - base.y) / size.y, QuarrySiteSpan(ground));
    }
    if (panning) map.Pan(io.MouseDelta.x / size.y, io.MouseDelta.y / size.y);
    const double units = map.span / size.y;
    const double heading = std::atan2(gun.trailer.front.x, gun.trailer.front.z);
    const blasting::Vec3 right{std::cos(heading), 0, -std::sin(heading)};
    const blasting::Vec3 back{std::sin(heading), 0, std::cos(heading)};
    const auto world = [&](ImVec2 p) {
        return gun.trailer.origin + right * (map.x + (p.x - base.x) * units) + back * (map.z + (p.y - base.y) * units);
    };
    const auto screen = [&](blasting::Vec3 p) {
        const auto d = p - gun.trailer.origin;
        return ImVec2{base.x + static_cast<float>((d.x * right.x + d.z * right.z - map.x) / units),
                      base.y + static_cast<float>((d.x * back.x + d.z * back.z - map.z) / units)};
    };

    if (!panning && ImGui::IsItemClicked(ImGuiMouseButton_Left)) MarkQuarryTarget(gun, world(mouse), ground);
    auto& draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilled(top, bottom, quarryChartBg);
    draw.PushClipRect(top, bottom, true);
    constexpr int columns = 26, rows = 21;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const ImVec2 min{top.x + size.x * x / columns, top.y + size.y * y / rows};
            const ImVec2 max{top.x + size.x * (x + 1) / columns, top.y + size.y * (y + 1) / rows};
            const auto point = world({(min.x + max.x) * .5f, (min.y + max.y) * .5f});
            double floor = 0;
            if (!ground(point.x, point.z, floor)) continue;
            const int tint = static_cast<int>(std::clamp(25. + (floor - gun.trailer.origin.y) * 3, 4., 66.));
            const int contour = (static_cast<int>(std::floor(floor / 1.5)) % 2) ? 4 : 0;
            draw.AddRectFilled(min, max, IM_COL32(24 + tint / 2, 37 + tint + contour, 27 + tint / 2, 255));
        }
    }
    const double magnitude = std::pow(10., std::floor(std::log10(map.span / 6.)));
    const double normalized = map.span / (6. * magnitude);
    const double spacing = magnitude * (normalized < 2. ? 1. : normalized < 5. ? 2. : 5.);
    const double minX = map.x + (top.x - base.x) * units;
    const double maxX = map.x + (bottom.x - base.x) * units;
    const double minZ = map.z + (top.y - base.y) * units;
    const double maxZ = map.z + (bottom.y - base.y) * units;
    for (double line = std::ceil(minX / spacing) * spacing; line <= maxX; line += spacing) {
        const float x = base.x + static_cast<float>((line - map.x) / units);
        draw.AddLine({x, top.y}, {x, bottom.y}, quarryGrid);
    }
    for (double line = std::ceil(minZ / spacing) * spacing; line <= maxZ; line += spacing) {
        const float y = base.y + static_cast<float>((line - map.z) / units);
        draw.AddLine({top.x, y}, {bottom.x, y}, quarryGrid);
    }
    const auto& target = gun.target;
    const auto& path = target.preview;
    if (path.count > 1) {
        ImVec2 points[blasting::QuarryTrace::maxPoints];
        for (size_t i = 0; i < path.count; ++i) points[i] = screen(path.points[i]);
        draw.AddPolyline(points, static_cast<int>(path.count), quarryPathColor, 0, 1.8f);
    }
    const float scale = paper::S();
    if (path.hit) draw.AddCircleFilled(screen(path.impact), 3.2f * scale, quarryPathColor, 12);
    if (target.set) DrawQuarryCross(draw, screen(target.point), 5 * scale, quarryMarkerColor);
    const auto pin = screen(gun.trailer.origin);
    draw.AddTriangleFilled({pin.x, pin.y - 8 * scale}, {pin.x - 5 * scale, pin.y + 4 * scale},
                           {pin.x + 5 * scale, pin.y + 4 * scale}, IM_COL32(244, 240, 212, 255));
    const float barEnd = bottom.x - 12 * scale, barY = bottom.y - 14 * scale;
    const float barStart = barEnd - static_cast<float>(spacing / units);
    draw.AddLine({barStart, barY}, {barEnd, barY}, quarryPathColor, 2 * scale);
    char meters[16]{};
    std::snprintf(meters, sizeof meters, "%.0f m", spacing);
    draw.AddText({barStart, barY - 17 * scale}, quarryPathColor, meters);
    draw.PopClipRect();
    draw.AddRect(top, bottom, paper::kRule);
}

void DrawQuarryProfile(const blasting::Howitzer& gun, const blasting::native::GroundQuery& ground, ImVec2 size) {
    const auto top = ImGui::GetCursorScreenPos();
    const ImVec2 bottom{top.x + size.x, top.y + size.y};
    ImGui::Dummy(size);
    auto& draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilled(top, bottom, quarryChartBg);
    const auto& trace = gun.target.preview;
    if (trace.count < 2) return;

    auto along = gun.Direction();
    along.y = 0;
    along = along * (1 / std::max(.05, along.Length()));
    const auto base = gun.trailer.origin;
    const auto distance = [&](blasting::Vec3 p) { return (p.x - base.x) * along.x + (p.z - base.z) * along.z; };
    const double range = std::max({14., distance(trace.points[trace.count - 1]) + 3,
                                   gun.target.set ? distance(gun.target.point) + 3 : 0.});
    std::array<double, 49> levels{};
    double low = base.y, high = base.y + 4;
    for (size_t i = 0; i < levels.size(); ++i) {
        const auto point = base + along * (range * i / (levels.size() - 1));
        levels[i] = i ? levels[i - 1] : base.y;
        double floor = 0;
        if (ground(point.x, point.z, floor)) levels[i] = floor;
        low = std::min(low, levels[i] - .7);
        high = std::max(high, levels[i] + .7);
    }
    for (size_t i = 0; i < trace.count; ++i) high = std::max(high, trace.points[i].y + 1);
    const auto pixel = [&](double x, double y) {
        return ImVec2{top.x + static_cast<float>(x / range * size.x),
                      bottom.y - static_cast<float>((y - low) / (high - low) * size.y)};
    };
    draw.PushClipRect(top, bottom, true);
    for (int y = 1; y < 5; ++y) {
        const float at = top.y + size.y * y / 5;
        draw.AddLine({top.x, at}, {bottom.x, at}, quarryGrid);
    }
    for (size_t i = 1; i < levels.size(); ++i) {
        auto a = pixel(range * (i - 1) / (levels.size() - 1), levels[i - 1]);
        auto b = pixel(range * i / (levels.size() - 1), levels[i]);
        draw.AddQuadFilled(a, b, {b.x, bottom.y}, {a.x, bottom.y}, IM_COL32(88, 90, 57, 255));
        draw.AddLine(a, b, IM_COL32(157, 155, 103, 255));
    }
    for (size_t i = 1; i < trace.count; ++i) {
        const auto a = trace.points[i - 1], b = trace.points[i];
        draw.AddLine(pixel(distance(a), a.y), pixel(distance(b), b.y), quarryPathColor, 2.0f);
    }
    if (trace.hit) draw.AddCircleFilled(pixel(distance(trace.impact), trace.impact.y), 4 * paper::S(), quarryPathColor, 12);
    if (gun.target.set) {
        const auto point = gun.target.point;
        const auto to = base + along * distance(point);
        if (std::hypot(point.x - to.x, point.z - to.z) < 2.6)
            DrawQuarryCross(draw, pixel(distance(point), point.y), 4 * paper::S(), quarryMarkerColor);
    }
    draw.PopClipRect();
    draw.AddRect(top, bottom, paper::kRule);
}

void DrawHowitzerControls() {
    auto& gun = howitzers[howitzerPanel];
    auto& target = gun.target;
    const float scale = paper::S();
    const auto ground = blasting::native::GroundFor(loader->game, currentSite);
    RefreshQuarryPreview(currentSite, gun, ground);
    ImGui::SetNextWindowSize(ImVec2(738 * scale, 556 * scale), ImGuiCond_Always);
    constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollWithMouse
                         | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking;
    if (ImGui::Begin("##dirt_town_howitzer", nullptr, flags)) {
        paper::Sheet();
        if (paper::Title("Howitzer Targeting", "Close howitzer controls") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            howitzerPanel = -1;
            ImGui::End();
            return;
        }
        const bool steady = gun.Still(charges.tick);
        const bool recovering = gun.Recovering(charges.tick);
        const bool loading = gun.round >= 0;
        const bool canAdjust = steady && !loading && !recovering;
        paper::Font body(paper::fLabel, 16);
        ImGui::TextUnformatted(!steady ? "Let the carriage settle."
            : loading ? "Loading quarry round..."
            : recovering ? "Carriage settling..."
            : !gun.Laid() ? "Barrel moving into position..."
            : gun.loaded ? "Quarry round loaded."
            : "Empty. Unload a quarry round from the ammo truck.");

        const auto arc = [&](const char* label, blasting::QuarryArc mode) {
            if (paper::Button(label, ImVec2(), target.arc == mode)) {
                target.arc = mode;
                target.pending = target.set;
                target.noSolution = false;
            }
        };
        arc("Low arc", blasting::QuarryArc::Low);
        ImGui::SameLine();
        arc("High arc", blasting::QuarryArc::High);
        ImGui::SameLine();
        ImGui::BeginDisabled(!target.set);
        if (paper::Button("Clear marker", ImVec2(), false)) {
            target.set = target.pending = target.noSolution = false;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (strikeMapReady && paper::Button("Pick on Escape map", ImVec2(), false)) {
            howitzerMapSlot = howitzerPanel;
            howitzerPanel = -1;
            loader->Toast("Press Esc and click the site map to place a howitzer marker.");
            ImGui::End();
            return;
        }

        const float plotWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
        const ImVec2 plotSize{plotWidth, 183 * scale};
        ImGui::BeginGroup();
        ImGui::TextUnformatted("Terrain map");
        ImGui::SameLine();
        if (ImGui::SmallButton("Recenter")) target.map = {};
        ImGui::SameLine();
        if (ImGui::SmallButton("Fit site")) {
            const auto offset = blasting::Vec3{(ground.minX + ground.maxX) * .5, 0,
                                               (ground.minZ + ground.maxZ) * .5} - gun.trailer.origin;
            const double heading = std::atan2(gun.trailer.front.x, gun.trailer.front.z);
            const double c = std::cos(heading), s = std::sin(heading);
            target.map = {QuarrySiteSpan(ground), offset.x * c - offset.z * s, offset.x * s + offset.z * c};
        }
        DrawQuarryLocalMap(gun, ground, plotSize);
        ImGui::TextUnformatted("Click to mark  |  Wheel to zoom  |  Right-drag to pan");
        ImGui::EndGroup();
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextUnformatted("Flight profile");
        DrawQuarryProfile(gun, ground, plotSize);
        if (target.pending) ImGui::TextUnformatted("Calculating selected arc...");
        else if (target.set && target.noSolution) ImGui::TextUnformatted("Marker blocked. Try the other arc.");
        else if (target.preview.hit && target.set)
            ImGui::Text("Range %.0f m  |  Miss %.1f m", blasting::QuarryMiss(gun.trailer.origin, target.point),
                        blasting::QuarryMiss(target.point, target.preview.impact));
        else if (target.preview.hit)
            ImGui::Text("Range %.0f m  |  Flight %.1f s", blasting::QuarryMiss(gun.trailer.origin, target.preview.impact),
                        static_cast<double>(target.preview.ticks) / blasting::Airstrike::ticksPerSecond);
        else ImGui::TextUnformatted("No projected impact on the site.");
        ImGui::EndGroup();

        ImGui::BeginDisabled(!canAdjust);
        ImGui::PushItemWidth(228 * scale);
        const bool traverse = ImGui::SliderFloat("Traverse", &gun.traverse, -blasting::maxQuarryTraverse,
                                                blasting::maxQuarryTraverse, "%.1f deg");
        const bool elevation = ImGui::SliderFloat("Elevation", &gun.loft, blasting::minQuarryElevation,
                                                 blasting::maxQuarryElevation, "%.1f deg");
        if (target.set && (traverse || elevation)) gun.manualPower = gun.rangeScale > 1 ? blasting::quarryMapWide : gun.power;
        const bool power = ImGui::Combo(target.set ? "Manual power###quarry_power" : "Power###quarry_power",
                                       &gun.manualPower, blasting::quarryPowerNames,
                                       static_cast<int>(std::size(blasting::quarryPowerNames)));
        ImGui::PopItemWidth();
        if (traverse || elevation || power) {
            target.set = target.pending = target.noSolution = false;
            target.previewTick = -1;
        }
        ImGui::EndDisabled();
        ImGui::Checkbox("Show arc in world", &target.showPath);
        const bool holdingRound = carried.kind == blasting::GearKind::Round;
        ImGui::SameLine();
        if (holdingRound && !gun.loaded && !loading) {
            ImGui::BeginDisabled(!canAdjust || !gun.Laid());
            if (paper::Button("Load round", ImVec2(), false)) BeginHowitzerLoad(currentSite, howitzerPanel, playerPosition);
            ImGui::EndDisabled();
        } else {
            ImGui::BeginDisabled(!canAdjust || !gun.Laid() || !gun.loaded || gun.fireRequested
                                 || (target.set && (target.pending || target.noSolution)));
            if (paper::Button("Fire", ImVec2(), false)) gun.fireRequested = true;
            ImGui::EndDisabled();
        }
    }
    ImGui::End();
}
