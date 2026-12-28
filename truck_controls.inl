// The controls legend draws captions and keycaps directly rather than as ImGui widgets.
using DrawControlText = void (*)(ImDrawList*, ImFont*, float, const ImVec2*, ImU32,
                                 const char*, const char*, float, const ImVec4*);
DrawControlText stockControlCaption = nullptr;
DrawControlText stockControlKey = nullptr;
ImVec2 terminalCaption;
float terminalCaptionSize = 0;
int cabParkingStatus = -1;

void DrawControlCaption(ImDrawList* draw, ImFont* font, float size, const ImVec2* at, ImU32 color,
                        const char* label, const char* end, float wrap, const ImVec4* clip) {
    terminalCaptionSize = 0;
    if (std::strcmp(label, "Open computer") == 0) {
        terminalCaption = *at;
        terminalCaptionSize = size;
    }
    if (cabParkingStatus >= 0 && end == nullptr && std::strcmp(label, "Parking brake") == 0) {
        if (cabParkingStatus > 0) color = IM_COL32(255, 208, 125, 255);
        label = cabParkingStatus > 0 ? "Park brake on" : "Park brake off";
    }
    stockControlCaption(draw, font, size, at, color, label, end, wrap, clip);
}

void DrawControlKey(ImDrawList* draw, ImFont* font, float size, const ImVec2* at, ImU32 color,
                    const char* key, const char* end, float wrap, const ImVec4* clip) {
    stockControlKey(draw, font, size, at, color, key, end, wrap, clip);
    const float height = std::exchange(terminalCaptionSize, 0.f);
    if (height <= 0 || at->x <= terminalCaption.x || std::abs(at->y - terminalCaption.y) > height) return;

    MLImGui frame{};
    if (!loader->ImGui(&frame)) return;
    auto* context = static_cast<ImGuiContext*>(frame.context);
    const auto& io = context->IO;
    if (io.WantCaptureMouse) return;
    const float keyWidth = font->CalcTextSizeA(size, FLT_MAX, 0, key, end).x;
    const ImRect row({terminalCaption.x - .3f * height, terminalCaption.y - .2f * height},
                     {at->x + keyWidth + .5f * height, terminalCaption.y + 1.2f * height});
    if (row.Contains(io.MousePos)) context->MouseCursor = ImGuiMouseCursor_Hand;
    if (io.MouseClicked[ImGuiMouseButton_Left] && row.Contains(io.MouseClickedPos[ImGuiMouseButton_Left]))
        cabTerminalRequested.store(true, std::memory_order_relaxed);
}

bool HookTruckControlClick() {
    constexpr uintptr_t addText = 0x18b8bb0;
    void* caption = nullptr;
    void* key = nullptr;
    const bool captionHook = loader->HookCall(modId, 0x13300bd, addText,
                                             reinterpret_cast<void*>(&DrawControlCaption), &caption) != 0;
    stockControlCaption = reinterpret_cast<DrawControlText>(caption);
    const bool keyHook = captionHook && loader->HookCall(modId, 0x13302cb, addText,
                                                        reinterpret_cast<void*>(&DrawControlKey), &key) != 0;
    stockControlKey = reinterpret_cast<DrawControlText>(key);
    return keyHook;
}
