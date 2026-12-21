/* Windows: standalone runtime setup, cleanly separated from macOS (tools/run.sh)
 * and Android (port/hs_android.cpp).
 *
 * Responsibilities:
 *  - Per-Monitor DPI awareness v2 so the Win32 Vulkan/D3D12 window renders at
 *    native physical pixels (no Windows 125%/150% DPI blur) and PS3_ASPECT=auto
 *    reads the monitor's real dimensions.
 *  - Directory layout under HS_ROOT (default: parent of the executable, or cwd):
 *      <root>/rpcs3/dev_hdd0/game
 *      <root>/rpcs3/dev_hdd0/home/00000001/savedata
 *      <root>/rpcs3/dev_hdd1/cache
 *      <root>/cache/spirv          (translated SPIR-V shader cache)
 *      <root>/cache/vk_pipelines.bin (driver Vulkan pipeline cache)
 *      <root>/env.txt              (optional VAR=value overrides)
 *  - Windows-specific Vulkan defaults (reusing the Vulkan backend from Android
 *    with desktop-GPU optimizations kept separate from Adreno workarounds):
 *      PS3_RENDERER=vulkan         (when built with PS3RECOMP_RSX_VULKAN;
 *                                   PS3_RENDERER=d3d12 selects D3D12)
 *      PS3RECOMP_VK_WINDOW=1
 *      PS3RECOMP_VK_GUEST_PROGRAMS=1
 *      VK_DRAW_BATCH=1
 *      VK_HOST_DEVICE_LOCAL=1      (ReBAR / SAM VRAM buffers on discrete GPUs)
 *      VK_RP_CLEAR_OP=1            (LOAD_OP_CLEAR for fast-clear / DCC / HiZ)
 */
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#ifdef PS3RECOMP_RSX_VULKAN
extern "C" int rsx_vulkan_screen_px(unsigned* w, unsigned* h);
#endif

static void win_set_default(const char* name, const std::string& value)
{
    const char* cur = getenv(name);
    if (cur && *cur) return;
    _putenv_s(name, value.c_str());
}

static bool win_exists(const std::string& p)
{
    return _access(p.c_str(), 0) == 0;
}

static void win_mkdirs(const std::string& path)
{
    std::string cur;
    for (size_t i = 0; i < path.size(); i++) {
        char c = path[i];
        if (c == '\\') c = '/';
        cur.push_back(c);
        if (c == '/' && cur.size() > 1 && !(cur.size() == 3 && cur[1] == ':'))
            _mkdir(cur.c_str());
    }
    if (!cur.empty()) _mkdir(cur.c_str());
}

static std::string win_root_dir(void)
{
    if (const char* r = getenv("HS_ROOT"); r && *r) return std::string(r);
    char buf[MAX_PATH] = "";
    DWORD n = GetModuleFileNameA(NULL, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        std::string s(buf, n);
        for (char& c : s) if (c == '\\') c = '/';
        size_t sl = s.rfind('/');
        if (sl != std::string::npos) return s.substr(0, sl);
    }
    return ".";
}

/* <root>/env.txt: VAR=value per line, # comments; overrides defaults. */
static void win_read_env_file(const std::string& root)
{
    FILE* f = fopen((root + "/env.txt").c_str(), "r");
    if (!f) return;
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* v = eq + 1;
        size_t len = strlen(v);
        while (len && (v[len - 1] == '\n' || v[len - 1] == '\r')) v[--len] = 0;
        _putenv_s(p, v);
        fprintf(stderr, "[windows] env.txt: %s=%s\n", p, v);
    }
    fclose(f);
}

static void win_enable_dpi_awareness(void)
{
    /* SetProcessDpiAwarenessContext is Windows 10 1703+; resolve dynamically
     * so the binary stays compatible with older toolkits/hosts. */
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (u32) {
        typedef BOOL(WINAPI* fn_t)(HANDLE);
        fn_t fn = (fn_t)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
        /* DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = ((HANDLE)-4) */
        if (fn && fn((HANDLE)(intptr_t)-4)) return;
    }
    SetProcessDPIAware();
}

extern "C" int hs_windows_screen_px(unsigned* w, unsigned* h)
{
#ifdef PS3RECOMP_RSX_VULKAN
    if (rsx_vulkan_screen_px(w, h)) return 1;
#endif
    HMONITOR mon = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (mon && GetMonitorInfoA(mon, &mi)) {
        const LONG mw = mi.rcMonitor.right - mi.rcMonitor.left;
        const LONG mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
        if (mw > 0 && mh > 0) {
            if (w) *w = (unsigned)mw;
            if (h) *h = (unsigned)mh;
            return 1;
        }
    }
    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    if (sw > 0 && sh > 0) {
        if (w) *w = (unsigned)sw;
        if (h) *h = (unsigned)sh;
        return 1;
    }
    return 0;
}

#ifdef HS_PGO_GENERATE
/* The instrumented build (HS_PGO=generate): the counters go to
 * cache/pgo/raw/hs-<pid>.profraw every 15 s, so a run ended from outside
 * leaves them too; tools/windows/pgo.ps1 merges them. */
extern "C" void __llvm_profile_set_filename(const char*);   /* compiler-rt's profile runtime */
extern "C" int __llvm_profile_write_file(void);

static DWORD WINAPI win_pgo_loop(LPVOID)
{
    for (;;) {
        Sleep(15000);
        __llvm_profile_write_file();
    }
}

static void win_pgo_start(const std::string& root)
{
    static std::string file;   /* the runtime keeps the pointer */
    win_mkdirs(root + "/cache/pgo/raw");
    file = root + "/cache/pgo/raw/hs-%p.profraw";
    __llvm_profile_set_filename(file.c_str());
    if (HANDLE t = CreateThread(nullptr, 0, win_pgo_loop, nullptr, 0, nullptr)) CloseHandle(t);
}
#endif

void hs_windows_setup(int* argc, char*** argv)
{
    (void)argc; (void)argv;
    win_enable_dpi_awareness();

    const std::string r = win_root_dir();
    win_read_env_file(r);

    if (const char* hp = getenv("HS_WINDOWS_HIGH_PERF"); hp && hp[0] == '1')
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);

    win_mkdirs(r + "/rpcs3/dev_hdd0/game");
    win_mkdirs(r + "/rpcs3/dev_hdd0/home/00000001/savedata");
    win_mkdirs(r + "/rpcs3/dev_hdd1/cache");
    win_mkdirs(r + "/cache/spirv");
#ifdef HS_PGO_GENERATE
    win_pgo_start(r);
#endif

    win_set_default("PS3_HDD0_ROOT", r + "/rpcs3/dev_hdd0");
    win_set_default("PS3_HDD1_ROOT", r + "/rpcs3/dev_hdd1");
    win_set_default("PS3_GAMEDATA_ROOT", r + "/rpcs3");
    win_set_default("PS3_BOOT_PATH", "/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN");
    win_set_default("PS3_TITLE", "Heavenly Sword");
    win_set_default("PS3_VERBOSE", "0");
    win_set_default("PS3_PAD_LIGHT", "D6AA46");
    /* ITU-R BS.775 stereo fold-down + soft limiter prevents hard-clipping
     * distortion on 7.1 battle mixes. */
    win_set_default("PS3_AUDIO_DOWNMIX", "itu");
    win_set_default("HS_JOBWAIT_WFE", "1");
    win_set_default("SPU_SPIN_WATCH", "0");
    win_set_default("SPU_DMA_REPEAT_LIMIT", "0");
    win_set_default("SPU_RECENT_PC", "0");
    win_set_default("PS3RECOMP_ENG_TEXHASH_EVERY", "16");
    if (win_exists(r + "/port/input.toml"))
        win_set_default("PS3_INPUT_MAP", r + "/port/input.toml");
    else if (win_exists(r + "/input.toml"))
        win_set_default("PS3_INPUT_MAP", r + "/input.toml");
    if (win_exists(r + "/dev_flash/sys"))
        win_set_default("PS3_DEV_FLASH", r + "/dev_flash");

#ifdef PS3RECOMP_RSX_VULKAN
    /* Windows Vulkan defaults: cleanly separated from Android (no Adreno pipe
     * guard or swapchain cap; 2-slot async batching + desc cache, ReBAR VRAM
     * staging, LOAD_OP_CLEAR, and larger batches for 60+ FPS at 1440p/4K). */
    win_set_default("PS3_RENDERER", "vulkan");
    win_set_default("PS3RECOMP_VK_WINDOW", "1");
    win_set_default("PS3RECOMP_VK_GUEST_PROGRAMS", "1");
    win_set_default("VK_DRAW_BATCH", "1");
    win_set_default("VK_DRAW_BATCH_ASYNC", "1");
    win_set_default("VK_DRAW_BATCH_MAX", "1024");
    win_set_default("VK_HOST_DEVICE_LOCAL", "1");
    win_set_default("VK_RP_CLEAR_OP", "1");
    win_set_default("VK_NARROW_BARRIERS", "1");
    win_set_default("PS3RECOMP_SPIRV_CACHE", r + "/cache/spirv");
    win_set_default("PS3RECOMP_VK_PIPELINE_CACHE", r + "/cache/vk_pipelines.bin");
#endif
}

#endif /* _WIN32 */
