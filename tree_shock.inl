// The stock renderer repacks this instance buffer each frame before uploading it.
struct TreeDrawInstance {
    float right[4], up[4], front[4], origin[4];
    float attributes[12];
};
static_assert(sizeof(TreeDrawInstance) == 0x70);

using TreeMap = TreeDrawInstance* (*)(void*, void*, int);
using TreeUnmap = void (*)(void*, void*);
TreeMap stockTreeMap = nullptr;
TreeUnmap stockTreeUnmap = nullptr;
DWORD treeMapSlot = TLS_OUT_OF_INDEXES;

TreeDrawInstance* MapShockTrees(void* context, void* buffer, int mode) {
    auto* mapped = stockTreeMap(context, buffer, mode);
    TlsSetValue(treeMapSlot, mapped);
    return mapped;
}

void ApplyTreeShock(TreeDrawInstance& tree, blasting::Vec3 eye, int tick,
                    const ShockWave* const* waves, size_t waveCount) {
    if (!(tree.up[1] > .05f)) return;
    const auto root = eye + blasting::Vec3{tree.origin[0], tree.origin[1], tree.origin[2]};
    blasting::Vec3 lean{};
    for (size_t i = 0; i < waveCount; ++i) lean = lean + waves[i]->TreeLean(tick, root);
    if (lean.x == 0 && lean.z == 0) return;
    tree.up[0] += static_cast<float>(std::clamp(lean.x, -.24, .24) * tree.up[1]);
    tree.up[2] += static_cast<float>(std::clamp(lean.z, -.24, .24) * tree.up[1]);
}

void BendTreeUpload(TreeDrawInstance* mapped, void* buffer, uintptr_t renderer, const double* camera,
                    int tick, const ShockWave* const* waves, size_t waveCount) {
    __try {
        if (*reinterpret_cast<void**>(renderer + 0x1190) != buffer) return;
        const size_t count = *reinterpret_cast<size_t*>(renderer + 0x14e8);
        const auto capacity = *reinterpret_cast<uint32_t*>(renderer + 0x1198);
        if (count > capacity || count > 1'000'000) return;
        const blasting::Vec3 eye{camera[0], camera[1], camera[2]};
        for (size_t i = 0; i < count; ++i) ApplyTreeShock(mapped[i], eye, tick, waves, waveCount);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void UnmapShockTrees(void* context, void* buffer, uintptr_t renderer, const double* camera) {
    if (auto* mapped = static_cast<TreeDrawInstance*>(TlsGetValue(treeMapSlot))) {
        TlsSetValue(treeMapSlot, nullptr);
        StateLock guard;
        if (guard.held && currentSite) {
            std::array<const ShockWave*, shockWaves.size()> active{};
            size_t count = 0;
            for (const auto& wave : shockWaves) {
                if (wave.Large() && wave.Active(charges.tick)) active[count++] = &wave;
            }
            if (count) BendTreeUpload(mapped, buffer, renderer, camera, charges.tick, active.data(), count);
        }
    }
    stockTreeUnmap(context, buffer);
}

bool HookTreeShock() {
    constexpr uint32_t mapSite = 0xcbd29e, unmapSite = 0xcbdb86;
    constexpr uint32_t mapTarget = 0x13c6ea0, unmapTarget = 0x14397e0;
    const auto* game = reinterpret_cast<const unsigned char*>(loader->game);
    // The two live inputs at this upload's unmap call are renderer in RBX and eye origin in R14.
    constexpr unsigned char setup[] = {0x48, 0x8b, 0x9c, 0x24, 0x30, 0x20, 0x00, 0x00,
                                      0x4c, 0x8b, 0xb4, 0x24, 0x48, 0x20, 0x00, 0x00,
                                      0xc5, 0xf8, 0x77, 0x48, 0x8b, 0x83, 0x90, 0x0b, 0x00, 0x00,
                                      0x48, 0x8b, 0x93, 0x90, 0x11, 0x00, 0x00, 0x48, 0x8b, 0x08};
    if (std::memcmp(game + unmapSite - sizeof(setup), setup, sizeof(setup)) != 0) return false;
    // Pass those through R8 and R9, then tail-jump with the original stack and first two arguments.
    unsigned char forward[] = {0x49, 0x89, 0xd8, 0x4d, 0x89, 0xf1, 0x48, 0xb8,
                               0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    const auto target = reinterpret_cast<uintptr_t>(&UnmapShockTrees);
    std::memcpy(forward + 8, &target, sizeof(target));
    auto* thunk = VirtualAlloc(nullptr, sizeof(forward), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!thunk) return false;
    std::memcpy(thunk, forward, sizeof(forward));
    DWORD protection = 0;
    treeMapSlot = TlsAlloc();
    void* unmap = nullptr;
    if (treeMapSlot == TLS_OUT_OF_INDEXES
        || !VirtualProtect(thunk, sizeof(forward), PAGE_EXECUTE_READ, &protection)
        || !FlushInstructionCache(GetCurrentProcess(), thunk, sizeof(forward))
        || !loader->HookCall(modId, unmapSite, unmapTarget, thunk, &unmap)) {
        if (treeMapSlot != TLS_OUT_OF_INDEXES) TlsFree(treeMapSlot);
        treeMapSlot = TLS_OUT_OF_INDEXES;
        VirtualFree(thunk, 0, MEM_RELEASE);
        return false;
    }
    stockTreeUnmap = reinterpret_cast<TreeUnmap>(unmap);
    void* map = nullptr;
    const bool hooked = loader->HookCall(modId, mapSite, mapTarget, reinterpret_cast<void*>(&MapShockTrees), &map);
    stockTreeMap = reinterpret_cast<TreeMap>(map);
    return hooked;
}
