constexpr ImU32 face = IM_COL32(52, 63, 61, 255);
constexpr ImU32 edge = IM_COL32(100, 112, 103, 255);
constexpr ImU32 light = IM_COL32(235, 222, 177, 255);
constexpr ImU32 subdued = IM_COL32(185, 188, 161, 255);
constexpr ImU32 brass = IM_COL32(189, 156, 89, 255);
constexpr ImU32 phosphor = IM_COL32(155, 255, 162, 255);
constexpr ImU32 dimPhosphor = IM_COL32(117, 190, 128, 255);
constexpr char payloadType[] = "DT_BLASTING_LEAD";

enum class BoxPage { Controls, Inventory, Supplies };
BoxPage boxPage = BoxPage::Controls;

struct FaceLayout {
    ImVec2 origin;
    float scale;
    float width;

    ImVec2 At(float x, float y) const {
        return ImVec2(origin.x + x * scale, origin.y + y * scale);
    }
};

void FaceText(ImDrawList* draw, const FaceLayout& panel, float x, float y,
              float size, ImU32 color, const char* text, ImFont* font = paper::fLabel) {
    paper::Font scoped(font, size);
    draw->AddText(panel.At(x, y), color, text);
}

void DrawCable(ImDrawList* draw, ImVec2 a, ImVec2 b, float scale, ImU32 color) {
    const ImVec2 middleA(a.x + 32 * scale, a.y + 11 * scale);
    const ImVec2 middleB(b.x - 30 * scale, b.y + 11 * scale);
    draw->AddBezierCubic(a, middleA, middleB, b, IM_COL32(28, 32, 30, 255), 7 * scale);
    draw->AddBezierCubic(a, middleA, middleB, b, color, 4 * scale);
}

void DrawPlug(ImDrawList* draw, ImVec2 p, float s, ImU32 color) {
    draw->AddRectFilled(ImVec2(p.x - 13 * s, p.y - 6 * s),
                        ImVec2(p.x + 5 * s, p.y + 6 * s), color, 3 * s);
    draw->AddRectFilled(ImVec2(p.x + 3 * s, p.y - 2.5f * s),
                        ImVec2(p.x + 11 * s, p.y + 2.5f * s), brass, 1 * s);
    draw->AddLine(ImVec2(p.x - 9 * s, p.y - 2 * s), ImVec2(p.x - 9 * s, p.y + 2 * s),
                  IM_COL32(38, 42, 37, 180), 2 * s);
}

void DrawColor(const FaceLayout& panel, float y, size_t row, bool canEdit, ImU32 textColor) {
    const auto& line = timer.lines[row];
    auto* draw = ImGui::GetWindowDrawList();
    const ImU32 color = wireColors[static_cast<int>(line.wire)];
    ImGui::SetCursorScreenPos(panel.At(118, y + 5));
    ImGui::BeginDisabled(!canEdit);
    if (ImGui::InvisibleButton("##color", ImVec2(107 * panel.scale, 30 * panel.scale))) {
        ImGui::OpenPopup("Lead color");
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Change wire color");
    ImGui::EndDisabled();
    draw->AddCircleFilled(panel.At(131, y + 20), 5 * panel.scale, color);
    FaceText(draw, panel, 144, y + 11, 15, textColor, wireNames[static_cast<int>(line.wire)]);
    if (ImGui::BeginPopup("Lead color")) {
        for (int i = 0; i < IM_ARRAYSIZE(wireNames); ++i) {
            if (ImGui::Selectable(wireNames[i], i == static_cast<int>(line.wire)) && canEdit) {
                timer.SetWire(row, static_cast<blasting::Wire>(i));
            }
        }
        ImGui::EndPopup();
    }
}

void DrawConnector(const FaceLayout& panel, float y, size_t row, int count, bool canEdit) {
    const auto& line = timer.lines[row];
    const float s = panel.scale;
    const ImVec2 origin = panel.At(316, y + 20);
    const ImVec2 socket = panel.At(455, y + 20);
    auto* draw = ImGui::GetWindowDrawList();
    const ImU32 color = wireColors[static_cast<int>(line.wire)];
    const bool canPlug = canEdit && count > 0 && !line.connected;
    const int rowId = static_cast<int>(row);

    if (line.connected) DrawCable(draw, origin, socket, s, color);
    ImGui::SetCursorScreenPos(panel.At(293, y + 4));
    ImGui::BeginDisabled(!canPlug);
    ImGui::InvisibleButton("##plug", ImVec2(49 * s, 32 * s));
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
        ImGui::SetDragDropPayload(payloadType, &rowId, sizeof rowId, ImGuiCond_Once);
        auto* foreground = ImGui::GetForegroundDrawList();
        const ImVec2 mouse = ImGui::GetMousePos();
        DrawCable(foreground, origin, mouse, s, color);
        DrawPlug(foreground, mouse, s, color);
        ImGui::EndDragDropSource();
    }
    if (!line.connected && ImGui::IsItemHovered()) ImGui::SetTooltip("Drag %s lead to its port", line.label);
    ImGui::EndDisabled();
    if (!line.connected) {
        draw->AddLine(panel.At(283, y + 20), origin, paper::Col(color, count ? 1.f : 0.35f), 4 * s);
        DrawPlug(draw, origin, s, paper::Col(color, count ? 1.f : 0.45f));
    }

    ImGui::SetCursorScreenPos(panel.At(434, y + 3));
    ImGui::BeginDisabled(!canEdit || (count == 0 && !line.connected));
    const bool clicked = ImGui::InvisibleButton("##port", ImVec2(42 * s, 34 * s),
                                                 ImGuiButtonFlags_EnableNav);
    bool delivered = false;
    bool matchingDrag = false;
    const ImGuiPayload* activeDrag = ImGui::GetDragDropPayload();
    if (canPlug && activeDrag && activeDrag->IsDataType(payloadType) && activeDrag->DataSize == sizeof rowId) {
        matchingDrag = *static_cast<const int*>(activeDrag->Data) == rowId;
    }
    if (matchingDrag && ImGui::BeginDragDropTarget()) {
        if (const auto* payload = ImGui::AcceptDragDropPayload(payloadType)) delivered = payload->IsDelivery();
        ImGui::EndDragDropTarget();
    }
    if (ImGui::IsItemHovered() && !activeDrag) {
        ImGui::SetTooltip(line.connected ? "Unplug %s" : "Plug in %s", line.label);
    }
    ImGui::EndDisabled();

    if (delivered || (clicked && !activeDrag && canPlug)) {
        PlugLead(row);
    } else if (clicked && !activeDrag && canEdit && line.connected) {
        if (CanTakeLead(row)) TakeLead(row);
        else {
            timer.lines[row].connected = false;
            timer.Clear();
        }
    }
    draw->AddCircleFilled(socket, 13 * s, matchingDrag ? light : brass);
    draw->AddCircleFilled(socket, 9 * s, IM_COL32(25, 34, 31, 255));
    draw->AddCircleFilled(socket, 5 * s, line.connected ? color : IM_COL32(12, 19, 17, 255));
    if (timer.sent[row]) draw->AddCircle(socket, 15.5f * s, light, 0, 1.4f * s);
}

void DrawDelay(const FaceLayout& panel, float y, size_t row, bool canEdit, ImU32 bright, ImU32 muted) {
    auto& line = timer.lines[row];
    auto* draw = ImGui::GetWindowDrawList();
    const float s = panel.scale;
    draw->AddRectFilled(panel.At(492, y + 5), panel.At(panel.width - 13, y + 35),
                       IM_COL32(34, 44, 40, 255), 3 * s);
    if (timer.pending[row] || timer.sent[row]) {
        char display[32]{};
        if (timer.sent[row]) snprintf(display, sizeof display, "%d queued", timer.sent[row]);
        else snprintf(display, sizeof display, "%.1f s left",
            (timer.DelayTicks(row) - timer.elapsedTicks) / static_cast<double>(blasting::Timer::ticksPerSecond));
        FaceText(draw, panel, 504, y + 11, 15, timer.sent[row] ? bright : muted, display, paper::fMono);
        return;
    }
    ImGui::SetCursorScreenPos(panel.At(497, y + 6));
    ImGui::SetNextItemWidth((panel.width - 514) * s);
    ImGui::PushStyleColor(ImGuiCol_Text, bright);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1, 1, 1, 0.11f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1, 1, 1, 0.18f));
    ImGui::BeginDisabled(!canEdit);
    {
        paper::Font mono(paper::fMono, 15);
        float delay = line.delayTenths / 10.0f;
        if (ImGui::DragFloat("##delay", &delay, 0.1f, 0.0f, blasting::Timer::maxDelayTenths / 10.0f,
                             "%.1f s", ImGuiSliderFlags_AlwaysClamp)) {
            line.delayTenths = static_cast<int>(delay * 10.0f + 0.5f);
            timer.Clear();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag to adjust, or Ctrl-click to enter seconds");
    }
    ImGui::EndDisabled();
    ImGui::PopStyleColor(4);
}

const char* ChannelState(size_t row, int count) {
    if (timer.sent[row]) return "SENT";
    if (timer.pending[row]) return "PENDING";
    if (!count) return "EMPTY";
    if (!timer.lines[row].connected) return "OPEN";
    return timer.armed ? "ARMED" : "LINKED";
}

void DrawPanel(bool terminal = false) {
    const float s = paper::S();
    const FaceLayout panel{ImGui::GetCursorScreenPos(), s, ImGui::GetContentRegionAvail().x / s};
    constexpr float first = 40;
    constexpr float step = 47;
    constexpr float height = first + step * blasting::Timer::lineCount + 8;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(panel.At(1, 4), panel.At(panel.width + 1, height + 4),
                       IM_COL32(15, 16, 14, 56), 5 * s);
    const ImU32 grid = terminal ? IM_COL32(45, 95, 59, 255) : edge;
    const ImU32 bright = terminal ? phosphor : light;
    const ImU32 muted = terminal ? dimPhosphor : subdued;
    draw->AddRectFilled(panel.At(0, 0), panel.At(panel.width, height),
                       terminal ? IM_COL32(11, 27, 19, 255) : face, 5 * s);
    draw->AddRect(panel.At(1, 1), panel.At(panel.width - 1, height - 1), grid, 5 * s, 0, 1.6f * s);
    FaceText(draw, panel, 18, 13, 13, muted, "FIELD ROW", paper::fBold);
    FaceText(draw, panel, 254, 13, 13, muted, "LEAD", paper::fBold);
    FaceText(draw, panel, 431, 13, 13, muted, "PORT", paper::fBold);
    FaceText(draw, panel, 497, 13, 13, muted, "DELAY", paper::fBold);
    const bool canEdit = AtBox() && !timer.Busy();
    const auto counts = timer.Counts(charges);
    for (size_t row = 0; row < timer.lines.size(); ++row) {
        ImGui::PushID(static_cast<int>(row));
        const auto& line = timer.lines[row];
        const float y = first + static_cast<float>(row) * step;
        draw->AddLine(panel.At(12, y - 2), panel.At(panel.width - 12, y - 2), grid, s);
        FaceText(draw, panel, 18, y + 2, 17, bright, line.label, terminal ? paper::fMonoBold : paper::fBold);
        char count[32]{};
        if (terminal) snprintf(count, sizeof count, "%02d  %s", counts[row], ChannelState(row, counts[row]));
        else snprintf(count, sizeof count, "%d %s", counts[row], counts[row] == 1 ? "charge" : "charges");
        FaceText(draw, panel, 18, y + 22, 12, muted, count, terminal ? paper::fMono : paper::fLabel);
        DrawColor(panel, y, row, canEdit, bright);
        ImGui::SetCursorScreenPos(panel.At(223, y + 7));
        ImGui::PushStyleColor(ImGuiCol_Text, bright);
        ImGui::BeginDisabled(!canEdit || !CanTakeLead(row));
        if (ImGui::Button(wiring.lead == static_cast<int>(row) ? "Carry" : "Take")) {
            TakeLead(row);
            open = false;
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
        DrawConnector(panel, y, row, counts[row], canEdit);
        DrawDelay(panel, y, row, canEdit, bright, muted);
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(panel.At(0, height));
    ImGui::Dummy(ImVec2(panel.width * s, 4 * s));
}

void DrawInventory(bool terminal = false) {
    if (!charges.count) {
        ImGui::TextUnformatted("No placed charges.");
        return;
    }
    auto end = charges.charges.begin() + charges.count;
    std::array<const blasting::Charge*, blasting::SiteCharges::limit> ordered{};
    std::transform(charges.charges.begin(), end, ordered.begin(), [](const auto& charge) { return &charge; });
    std::sort(ordered.begin(), ordered.begin() + charges.count, [](const auto* a, const auto* b) {
        if (a->pos[1] != b->pos[1]) return a->pos[1] > b->pos[1];
        return a->pos[0] < b->pos[0];
    });
    if (ImGui::BeginChild("loaded_sticks", ImVec2(0, 330 * paper::S()), ImGuiChildFlags_Borders)) {
        for (size_t i = 0; i < charges.count; ++i) {
            const auto& charge = *ordered[i];
            const int row = timer.Row(charge.id);
            const char* assigned = row >= 0 ? timer.lines[row].label
                : terminal && WiredElsewhere(charge.id) ? "Other box" : "Unwired";
            ImGui::Text("%s    |    %s    |    Elev. %.1f    |    X %.1f    Z %.1f",
                       blasting::ChargeName(charge.kind), assigned, charge.pos[1], charge.pos[0], charge.pos[2]);
            if (terminal && row >= 0) {
                ImGui::SameLine();
                ImGui::TextUnformatted(ChannelState(static_cast<size_t>(row), 1));
            }
        }
    }
    ImGui::EndChild();
}

const char* Status() {
    switch (timer.outcome) {
    case blasting::Outcome::Running: return "Sequence running";
    case blasting::Outcome::Complete: return "Sequence sent";
    case blasting::Outcome::Canceled: return "Remaining rows canceled";
    case blasting::Outcome::Unavailable: return "Sequence stopped. Charge data unavailable.";
    default:
        if (!wiring.boxPlaced) return "Order a detonator under Attachments at the Forward Station.";
        if (!AtBox()) return "Return to the box to connect or fire.";
        if (!HoldingSpool() && !timer.CanStart(charges)) return "Pick up a wire spool to deploy a lead.";
        if (!timer.CanStart(charges)) return "Use slot 4 to wire a charge, then plug its lead in here.";
        return "Ready";
    }
}

void DrawSpareSpoolButton() {
    ImGui::BeginDisabled(timer.Busy() || spareSpoolRequested);
    if (paper::Button("Deploy spare spool", ImVec2(), false)) spareSpoolRequested = true;
    ImGui::EndDisabled();
}

void DrawSirenButton() {
    ImGui::BeginDisabled(!AtBox() || !blasting::native::OnFoot(currentSite, loader->game));
    paper::Button("Hold siren", ImVec2(), false);
    sirenHeldThisFrame = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (ImGui::IsItemHovered() && warningSiren.Failed()) ImGui::SetTooltip("Siren audio output unavailable.");
    ImGui::EndDisabled();
}

struct SupplyEntry {
    Supply order;
    const char* name;
    const supply_art::Run* thumbnail;
    size_t runs;
};

constexpr SupplyEntry supplyManifest[]{
    {Supply::SmallBomb, "100 lb surplus bomb", supply_art::smallBomb, std::size(supply_art::smallBomb)},
    {Supply::LargeBomb, "500 lb surplus bomb", supply_art::largeBomb, std::size(supply_art::largeBomb)},
    {Supply::Plunger, "Blast plunger", supply_art::plunger, std::size(supply_art::plunger)},
    {Supply::Digital, "Digital detonator", supply_art::digital, std::size(supply_art::digital)},
    {Supply::Spool, "Wire spool", supply_art::spool, std::size(supply_art::spool)},
    {Supply::Round, "Quarry howitzer round", supply_art::round, std::size(supply_art::round)},
};

void DrawSupplyThumbnail(ImDrawList* draw, const FaceLayout& row, const SupplyEntry& entry, float center) {
    for (size_t i = 0; i < entry.runs; ++i) {
        const auto& run = entry.thumbnail[i];
        const float x = center - supply_art::width / 2.0f + run.x;
        const float y = 24.5f - supply_art::height / 2.0f + run.y;
        draw->AddRectFilled(row.At(x, y), row.At(x + run.length, y + 1), IM_COL32(run.r, run.g, run.b, 255));
    }
}

void DrawCrateSupply(const SupplyEntry& entry, bool available) {
    const float s = paper::S();
    const FaceLayout row{ImGui::GetCursorScreenPos(), s, ImGui::GetContentRegionAvail().x / s};
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(row.At(0, 0), row.At(row.width, 49), IM_COL32(87, 72, 47, 20), 3 * s);
    draw->AddRectFilled(row.At(6, 4), row.At(84, 45), IM_COL32(215, 203, 173, 255), 3 * s);
    draw->AddRect(row.At(6, 4), row.At(84, 45), IM_COL32(147, 129, 95, 128), 3 * s);
    DrawSupplyThumbnail(draw, row, entry, 45);
    FaceText(draw, row, 99, 14, 17, IM_COL32(53, 55, 38, 255), entry.name, paper::fBold);
    const bool blocked = !available || timer.Busy() || supplyRequest != Supply::None || truckUnload.order != Supply::None;
    ImGui::SetCursorScreenPos(row.At(row.width - 148, 8));
    ImGui::BeginDisabled(blocked);
    if (paper::Button("Deploy", ImVec2(136 * s, 0), false, paper::kCaps, 33 * s)) {
        supplySource = openCrate;
        supplyRequest = entry.order;
        supplyPlacement = Placement::Surface;
    }
    ImGui::EndDisabled();
    ImGui::SetCursorScreenPos(row.At(0, 47));
    ImGui::Dummy(ImVec2(row.width * s, 2 * s));
}

void DrawCrate() {
    paper::Sheet();
    if (paper::Title(openCrate == 0 ? "100 lb supply crate" : "500 lb supply crate", "Close supply crate")) {
        openCrate = -1;
        return;
    }
    const auto count = std::count_if(surplus.begin(), surplus.end(), [](const auto& charge) { return charge.id.key != 0; });
    ImGui::Text("%zu / %zu surplus bombs on site", static_cast<size_t>(count), surplus.size());
    DrawCrateSupply(supplyManifest[openCrate], static_cast<size_t>(count) < surplus.size());
}

const char* PlungerStatus(int connected) {
    switch (timer.outcome) {
    case blasting::Outcome::Running: return "Firing";
    case blasting::Outcome::Complete: return "Charges fired";
    case blasting::Outcome::Unavailable: return "Charge data unavailable.";
    default:
        if (!wiring.boxPlaced) return "Set the plunger down to use it.";
        if (!AtBox()) return "Move closer to the plunger.";
        if (!connected) return "Plug in a lead with wired charges.";
        return "Drag the handle all the way down.";
    }
}

void DrawPlungerHandle(bool ready) {
    constexpr float stroke = 106;
    constexpr float handleTop = 32;
    constexpr float housingTop = 181;
    static float travel = 0;
    static bool latched = false;
    const auto s = paper::S();
    const FaceLayout panel{ImGui::GetCursorScreenPos(), s, ImGui::GetContentRegionAvail().x / s};
    const float center = panel.width * 0.5f;
    auto* draw = ImGui::GetWindowDrawList();

    ImGui::SetCursorScreenPos(panel.At(center - 75, handleTop - 10));
    ImGui::BeginDisabled(!ready && !latched);
    ImGui::InvisibleButton("##plunger_handle", ImVec2(150 * s, 42 * s));
    const bool hovered = ImGui::IsItemHovered();
    const bool dragging = ImGui::IsItemActive();
    const bool released = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    ImGui::EndDisabled();

    if (dragging || released) {
        travel = std::clamp(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0).y / s, 0.0f, stroke);
        if (ready && !latched && travel >= stroke) {
            timer.requested = true;
            latched = true;
        }
    } else {
        travel = std::max(0.0f, travel - 550.0f * ImGui::GetIO().DeltaTime);
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) latched = false;
    if (hovered || dragging) ImGui::SetMouseCursor(dragging ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_Hand);

    const auto housing = [&](float x0, float y0, float x1, float y1, ImU32 color, float corners) {
        draw->AddRectFilled(panel.At(center + x0, y0), panel.At(center + x1, y1), color, corners * s);
    };
    const float handle = handleTop + travel;
    housing(-119, housingTop + 8, 125, 254, IM_COL32(38, 32, 25, 55), 9);
    housing(-122, housingTop - 8, 122, 247, IM_COL32(53, 53, 46, 255), 8);
    housing(-121, housingTop - 10, 121, housingTop + 13, IM_COL32(118, 119, 105, 255), 6);
    housing(-114, housingTop + 16, 114, 241, IM_COL32(69, 70, 60, 255), 4);
    housing(-26, housingTop - 14, 26, housingTop + 6, IM_COL32(39, 40, 36, 255), 5);
    housing(-9, handle + 17, 9, housingTop - 6, IM_COL32(94, 98, 91, 255), 3);
    housing(-5, handle + 18, -1, housingTop - 7, IM_COL32(180, 180, 161, 255), 1);
    const auto wood = ready || latched ? IM_COL32(137, 91, 52, 255) : IM_COL32(104, 81, 60, 255);
    housing(-70, handle, 70, handle + 26, wood, 11);
    housing(-62, handle + 3, 62, handle + 8, IM_COL32(194, 143, 87, 170), 3);
    housing(-67, handle + 19, 67, handle + 25, IM_COL32(75, 47, 30, 130), 4);
    if (ready && !dragging) {
        const auto arrow = panel.At(center + 98, 85);
        const auto point = panel.At(center + 98, 133);
        draw->AddLine(arrow, point, IM_COL32(93, 74, 49, 210), 2 * s);
        draw->AddTriangleFilled(point, panel.At(center + 91, 123), panel.At(center + 105, 123),
                                IM_COL32(93, 74, 49, 210));
    }
    ImGui::SetCursorScreenPos(panel.At(0, 260));
    ImGui::Dummy(ImVec2(panel.width * s, 1));
}

void DrawPlunger() {
    paper::Sheet();
    if (paper::Title("Blast plunger", "Close detonator")) {
        open = false;
        return;
    }
    const auto counts = timer.Counts(charges);
    int connected = 0;
    for (size_t row = 0; row < counts.size(); ++row) {
        if (timer.lines[row].connected) connected += counts[row];
    }
    DrawPlungerHandle(available && AtBox() && connected > 0 && !timer.Busy());
    if (connected) ImGui::Text("%d %s connected", connected, connected == 1 ? "charge" : "charges");
    ImGui::TextUnformatted(available ? PlungerStatus(connected) : "Live charge data unavailable.");
    DrawSirenButton();
    ImGui::SameLine();
    ImGui::BeginDisabled(!available || !AtBox() || timer.Busy() || carried.kind != GearKind::None);
    if (paper::Button("Pick up plunger", ImVec2(), false)) {
        PickUpGear({GearKind::Box, static_cast<size_t>(activeBoxSlot)});
        if (carried.kind == GearKind::Box) open = false;
    }
    ImGui::EndDisabled();
    if (atStation) {
        DrawSpareSpoolButton();
    }
}

void DrawDigitalDetonator() {
    paper::Sheet();
    if (paper::Title("Digital det box", "Close detonator")) {
        open = false;
        return;
    }
    if (!available) {
        ImGui::TextUnformatted("Live charge data unavailable.");
        return;
    }
    if (paper::Button("Charges", ImVec2(), boxPage == BoxPage::Inventory))
        boxPage = boxPage == BoxPage::Inventory ? BoxPage::Controls : BoxPage::Inventory;
    ImGui::SameLine();
    DrawSirenButton();
    if (atStation) {
        ImGui::SameLine();
        DrawSpareSpoolButton();
    }
    {
        const char* placement = wiring.boxPlaced ? "Pick up box" : "Set box down";
        const float right = ImGui::GetWindowContentRegionMax().x - paper::ButtonW(placement);
        ImGui::SameLine(right);
        ImGui::BeginDisabled(timer.Busy() || (wiring.boxPlaced ? (!AtBox() || carried.kind != GearKind::None)
                                                              : carried.kind != GearKind::Box));
        if (paper::Button(placement, ImVec2(), false)) {
            if (wiring.boxPlaced) PickUpGear({GearKind::Box, static_cast<size_t>(activeBoxSlot)});
            else if (!DropGear()) loader->Toast("Find a clear spot to set the box down.");
        }
        ImGui::EndDisabled();
    }
    ImGui::Spacing();
    if (boxPage == BoxPage::Inventory) DrawInventory();
    else DrawPanel();
    ImGui::Spacing();
    if (timer.Busy()) {
        if (paper::Button("Cancel remaining", ImVec2(), false)) timer.Stop(blasting::Outcome::Canceled);
    } else {
        const bool ready = AtBox() && timer.CanStart(charges);
        ImGui::BeginDisabled(!ready);
        if (paper::Button("Fire sequence", ImVec2(), ready)) timer.requested = true;
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Status());
}
