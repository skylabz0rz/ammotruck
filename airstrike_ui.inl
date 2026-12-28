struct TruckCommand {
    bool unlocked = false;
    bool configuring = false;
    bool focus = true;
    int bomb = 0;
    int quantity = 4;
    char input[64]{};
    const char* status = "";
};
TruckCommand truckCommand;

void ArmStrikeMap() {
    if (!strikeMapReady || !AtBox() || !available || airstrike.Active()) return;
    howitzerMapSlot = -1;
    strikeDraft = {};
    strikeDraft.kind = truckCommand.bomb ? ChargeKind::Surplus500 : ChargeKind::Surplus100;
    strikeDraft.count = truckCommand.quantity;
    open = false;
    airCommandOpen = false;
    loader->Toast("Open the Escape map and drag to draw the flyover route.");
}

void DrawStrikeSetup() {
    auto& cmd = truckCommand;
    ImGui::TextUnformatted("FLYOVER SETUP");
    ImGui::SetNextItemWidth(140 * paper::S());
    ImGui::Combo("Bomb", &cmd.bomb, "100 lb\0" "500 lb\0");
    ImGui::SetNextItemWidth(140 * paper::S());
    ImGui::SliderInt("Count", &cmd.quantity, 1, blasting::Airstrike::maxDrops);
    ImGui::BeginDisabled(!strikeMapReady || airstrike.Active() || !AtBox() || !available);
    if (ImGui::Button("Plan on Escape map")) ArmStrikeMap();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Back to prompt")) {
        cmd.configuring = false;
        cmd.focus = true;
        cmd.status = "";
    }
    if (!strikeMapReady) {
        ImGui::TextUnformatted("The game map is unavailable.");
    } else if (airstrike.Active()) {
        const int ticks = airstrike.drops[0].release - charges.tick;
        if (ticks > 0) {
            constexpr int second = blasting::Airstrike::ticksPerSecond;
            ImGui::Text("First drop in %d s", (ticks + second - 1) / second);
        } else {
            ImGui::TextUnformatted("Flyover in progress.");
        }
    }
}

void DrawTruckCommand() {
    auto& cmd = truckCommand;
    if (cmd.configuring) {
        DrawStrikeSetup();
        return;
    }
    ImGui::TextUnformatted(cmd.unlocked ? "MILITARY COMMAND" : "MILITARY COMMAND / LOCKED");
    ImGui::TextUnformatted(cmd.unlocked ? "Commands: airstrike, help, lock" : "Enter access code.");
    if (*cmd.status) ImGui::TextUnformatted(cmd.status);
    if (cmd.focus) {
        ImGui::SetKeyboardFocusHere();
        cmd.focus = false;
    }
    ImGui::SetNextItemWidth(260 * paper::S());
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue;
    if (!cmd.unlocked) flags |= ImGuiInputTextFlags_Password;
    const bool entered = ImGui::InputText(cmd.unlocked ? "##command" : "##access_code", cmd.input, sizeof cmd.input, flags);
    ImGui::SameLine();
    if (!(ImGui::Button("Enter") || entered)) return;
    std::string_view input(cmd.input);
    const auto first = input.find_first_not_of(" \t");
    if (first != std::string_view::npos)
        input = input.substr(first, input.find_last_not_of(" \t") - first + 1);
    cmd.focus = true;
    if (!cmd.unlocked) {
        cmd.unlocked = input == "12345";
        cmd.status = cmd.unlocked ? "Access granted." : "Access denied.";
    } else if (input == "airstrike") {
        cmd.configuring = true;
        cmd.status = "";
    } else if (input == "help") {
        cmd.status = "Type airstrike to plan on the Escape map, or lock to end the session.";
    } else if (input == "lock") {
        cmd = {};
        strikeDraft = {};
    } else {
        cmd.status = "Unknown command. Type help.";
    }
    cmd.input[0] = '\0';
}
