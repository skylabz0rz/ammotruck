struct TruckReadout {
    int linked = 0;
    int circuits = 0;
    double wireMeters = 0;
};

TruckReadout ReadTruckConsole() {
    TruckReadout readout;
    const auto counts = timer.Counts(charges);
    for (size_t row = 0; row < timer.lines.size(); ++row) {
        if (!timer.lines[row].connected || !counts[row]) continue;
        readout.linked += counts[row];
        ++readout.circuits;
    }
    for (const auto& span : spans) {
        if (span.boxSlot == truckDetonator && span.row >= 0 && span.cable.count >= 2
            && timer.lines[span.row].connected && counts[span.row]) readout.wireMeters += span.cable.length;
    }
    return readout;
}

const char* TruckConsoleState(const TruckReadout& data) {
    if (!available) return "NO DATA";
    if (timer.outcome == blasting::Outcome::Running) return "RUNNING";
    if (timer.outcome == blasting::Outcome::Complete) return "SENT";
    if (timer.outcome == blasting::Outcome::Canceled) return "CANCELED";
    if (timer.outcome == blasting::Outcome::Unavailable) return "INTERRUPTED";
    if (timer.armed) return "ARMED";
    return data.linked ? "DISARMED" : "NO LINK";
}

void DrawTruckReadout(const TruckReadout& data) {
    const float s = paper::S();
    const FaceLayout crt{ImGui::GetCursorScreenPos(), s, ImGui::GetContentRegionAvail().x / s};
    auto* draw = ImGui::GetWindowDrawList();
    const auto at = [&](float x, float y) { return crt.At(x, y); };
    draw->AddRectFilled(at(0, 0), at(crt.width, 108), IM_COL32(6, 12, 9, 255), 14 * s);
    draw->AddRectFilled(at(5, 5), at(crt.width - 5, 103), IM_COL32(11, 35, 20, 255), 11 * s);
    draw->AddRect(at(5, 5), at(crt.width - 5, 103), IM_COL32(48, 88, 54, 255), 11 * s, 0, s);
    for (int y = 12; y < 98; y += 4)
        draw->AddLine(at(15, static_cast<float>(y)), at(crt.width - 15, static_cast<float>(y)),
                      IM_COL32(3, 17, 9, 95), s);

    const float width = (crt.width - 40) * .25f;
    char detected[16]{}, linked[16]{}, wire[24]{};
    snprintf(detected, sizeof detected, "%02zu", charges.count);
    snprintf(linked, sizeof linked, "%02d", data.linked);
    if (worldWiresReady) snprintf(wire, sizeof wire, "%.1f m", data.wireMeters);
    else snprintf(wire, sizeof wire, "--");
    const char* labels[]{"DETECTED ON SITE", "LINKED TO TRUCK", "CONNECTED WIRE", "SEQUENCE"};
    const char* values[]{available ? detected : "--", available ? linked : "--", available ? wire : "--",
                         TruckConsoleState(data)};
    for (int column = 0; column < 4; ++column) {
        const float x = 20 + column * width;
        if (column) draw->AddLine(at(x - 8, 22), at(x - 8, 88), IM_COL32(38, 80, 46, 255), s);
        FaceText(draw, crt, x, 24, 13, dimPhosphor, labels[column], paper::fMonoBold);
        FaceText(draw, crt, x, 47, 25, phosphor, values[column], paper::fMonoBold);
    }
    if (available) {
        char circuits[24]{};
        snprintf(circuits, sizeof circuits, "%d %s", data.circuits, data.circuits == 1 ? "circuit" : "circuits");
        FaceText(draw, crt, 20 + width, 78, 13, dimPhosphor, circuits, paper::fMono);
    }
    ImGui::Dummy(ImVec2(crt.width * s, 108 * s));
}

const char* TruckHoistStatus() {
    if (truckUnload.abortTick >= 0) return "Stowing equipment";
    if (truckUnload.released) return "Stowing hoist";
    const int tick = charges.tick - truckUnload.startTick;
    if (truckUnload.bore.depth <= 0 || tick > blasting::augerStowedTick) return "Unloading";
    if (tick < blasting::augerContactTick) return "Deploying auger";
    return truckUnload.boreFinished ? "Stowing auger" : "Drilling";
}

void DrawTruckSupplies() {
    const float s = paper::S();
    const auto count = std::count_if(surplus.begin(), surplus.end(), [](const auto& charge) { return charge.id.key != 0; });
    const bool unloading = truckUnload.order != Supply::None;
    const bool parked = TruckParkingBrakeSet(currentSite, ConsoleTruck());
    const bool blocked = !AtBox() || !parked || timer.Busy() || supplyRequest != Supply::None || unloading;
    const bool canDeployBomb = static_cast<size_t>(count) < surplus.size();
    const bool canDeploySpool = std::any_of(spools.begin(), spools.end(), [](const auto& spool) { return !spool.id; });
    const bool hasPortableSlot = FreePortableDetonator() >= 0;
    const bool canDeployRound = howitzerReady && std::any_of(looseRounds.begin(), looseRounds.end(),
                                                            [](const auto& round) { return !round.name[0]; });
    const bool inStock[]{canDeployBomb, canDeployBomb, hasPortableSlot, hasPortableSlot, canDeploySpool, canDeployRound};
    const FaceLayout sheet{ImGui::GetCursorScreenPos(), s, ImGui::GetContentRegionAvail().x / s};
    auto* draw = ImGui::GetWindowDrawList();
    const auto ink = IM_COL32(69, 75, 51, 255);
    draw->AddRectFilled(sheet.At(0, 0), sheet.At(sheet.width, 96), IM_COL32(224, 218, 185, 255), 3 * s);
    draw->AddRectFilled(sheet.At(0, 0), sheet.At(sheet.width, 24), IM_COL32(72, 82, 55, 255),
                        3 * s, ImDrawFlags_RoundCornersTop);
    FaceText(draw, sheet, 14, 5, 13, IM_COL32(233, 229, 197, 255), "M923A / CARGO ISSUE RECORD", paper::fMonoBold);
    FaceText(draw, sheet, 14, 34, 23, IM_COL32(51, 57, 37, 255), "SUPPLY MANIFEST", paper::fMonoBold);
    char report[64]{};
    if (parked || unloading) snprintf(report, sizeof report, "%02zu / %02zu bombs on site", static_cast<size_t>(count), surplus.size());
    else snprintf(report, sizeof report, "Set parking brake (P)");
    FaceText(draw, sheet, sheet.width - 233, 39, 14, ink, report, paper::fMono);
    draw->AddLine(sheet.At(12, 68), sheet.At(sheet.width - 12, 68), IM_COL32(126, 125, 87, 255), s);
    FaceText(draw, sheet, 14, 77, 13, ink, "LINE", paper::fMonoBold);
    FaceText(draw, sheet, 160, 77, 13, ink, "ITEM DESCRIPTION", paper::fMonoBold);
    FaceText(draw, sheet, sheet.width - 148, 77, 13, ink, "ISSUE", paper::fMonoBold);
    ImGui::Dummy(ImVec2(sheet.width * s, 96 * s));

    for (size_t i = 0; i < std::size(supplyManifest); ++i) {
        const auto& entry = supplyManifest[i];
        const FaceLayout row{ImGui::GetCursorScreenPos(), s, ImGui::GetContentRegionAvail().x / s};
        draw->AddRectFilled(row.At(0, 0), row.At(row.width, 49), IM_COL32(200, 195, 160, 255), 3 * s);
        draw->AddRectFilled(row.At(67, 4), row.At(145, 45), IM_COL32(167, 169, 132, 255), 3 * s);
        draw->AddRect(row.At(67, 4), row.At(145, 45), IM_COL32(147, 129, 95, 128), 3 * s);
        DrawSupplyThumbnail(draw, row, entry, 106);
        char line[8]{};
        snprintf(line, sizeof line, "%02d", static_cast<int>(entry.order));
        FaceText(draw, row, 20, 16, 15, ink, line, paper::fMonoBold);
        draw->AddLine(row.At(56, 0), row.At(56, 49), IM_COL32(118, 120, 88, 150), s);
        FaceText(draw, row, 160, 14, 17, IM_COL32(53, 55, 38, 255), entry.name, paper::fMonoBold);

        const bool working = truckUnload.order == entry.order;
        ImGui::PushID(static_cast<int>(entry.order));
        float right = row.width - 12;
        const auto issue = [&](const char* label, Placement placement) {
            const float width = std::max(84.f, paper::ButtonW(label, 12.5f) / s + 2);
            ImGui::SetCursorScreenPos(row.At(right - width, 8));
            ImGui::BeginDisabled(blocked || !inStock[i] || (placement != Placement::Surface && !truckAugerReady));
            if (paper::Button(label, ImVec2(width * s, 0), false, 12.5f, 33 * s)) {
                supplySource = truckDetonator;
                supplyRequest = entry.order;
                supplyPlacement = placement;
            }
            ImGui::EndDisabled();
            right -= width + 8;
        };
        if (SupplyIsBomb(entry.order) && inStock[i] && !working) {
            issue("Drill & lower", Placement::Drill);
            issue("Existing hole", Placement::Hole);
            issue("Surface", Placement::Surface);
        } else {
            issue(working ? TruckHoistStatus() : inStock[i] ? "Unload" : "Site limit", Placement::Surface);
        }
        ImGui::PopID();
        ImGui::SetCursorScreenPos(row.origin);
        ImGui::Dummy(ImVec2(row.width * s, 49 * s));
    }
}

#include "airstrike_ui.inl"
#include "native_strike_map.inl"

void DrawTruckConsole() {
    constexpr ImU32 bevel = IM_COL32(58, 70, 54, 255);
    ImGui::PushStyleColor(ImGuiCol_Text, phosphor);
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(41, 55, 40, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(61, 91, 59, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(70, 109, 68, 255));
    ImGui::PushStyleColor(ImGuiCol_Border, bevel);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, paper::S());
    paper::Font terminal(paper::fMono, 16);
    {
        paper::Font title(paper::fMonoBold, 24);
        ImGui::TextUnformatted("M923A / FIELD TERMINAL");
    }
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 38 * paper::S());
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (escape && airCommandOpen && truckCommand.configuring) ArmStrikeMap();
    if (ImGui::Button("X##close_terminal", ImVec2(38 * paper::S(), 28 * paper::S())) || escape) open = false;

    const auto tab = [](const char* label, BoxPage page) {
        ImGui::PushStyleColor(ImGuiCol_Button, !airCommandOpen && boxPage == page ? IM_COL32(55, 93, 54, 255)
                                                              : IM_COL32(38, 50, 37, 255));
        if (ImGui::Button(label)) {
            boxPage = page;
            airCommandOpen = false;
        }
        ImGui::PopStyleColor();
    };
    tab("Console", BoxPage::Controls);
    ImGui::SameLine();
    tab("Charges", BoxPage::Inventory);
    ImGui::SameLine();
    tab("Manifest", BoxPage::Supplies);
    ImGui::SameLine();
    ImGui::BeginDisabled(!surplusReady || !worldWiresReady || !AtBox());
    if (ImGui::Button("Command")) {
        if (!airCommandOpen) truckCommand = {};
        airCommandOpen = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!AtBox());
    ImGui::Button("Hold siren");
    sirenHeldThisFrame = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (ImGui::IsItemHovered() && warningSiren.Failed()) ImGui::SetTooltip("Siren audio output unavailable.");
    ImGui::EndDisabled();
    ImGui::Spacing();

    if (airCommandOpen) {
        DrawTruckCommand();
    } else if (boxPage == BoxPage::Supplies && available) {
        DrawTruckSupplies();
    } else {
        const auto readout = ReadTruckConsole();
        DrawTruckReadout(readout);
        if (!available) {
            ImGui::TextUnformatted("Live charge data unavailable.");
        } else if (boxPage == BoxPage::Inventory) {
            DrawInventory(true);
        } else {
            DrawPanel(true);
            if (timer.Busy()) {
                if (ImGui::Button("Cancel remaining")) timer.Stop(blasting::Outcome::Canceled);
            } else {
                const bool canArm = AtBox() && readout.linked && truckUnload.order == Supply::None;
                ImGui::BeginDisabled(!canArm);
                if (ImGui::Button(timer.armed ? "Disarm" : "Arm sequence")) {
                    const bool arm = !timer.armed;
                    timer.Clear();
                    timer.armed = arm;
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(!canArm || !timer.armed);
                if (ImGui::Button("Fire sequence")) timer.requested = true;
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(readout.linked ? (timer.armed ? "Armed rows ready" : "Sequence disarmed")
                                                     : "Plug a wired lead into the console");
            }
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(5);
}
