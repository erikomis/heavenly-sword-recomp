/* Android: what tools/run.sh does on the Mac before the game starts, done
 * inside the app. The layout follows the PES 2013 and Resistance ports, which
 * run on the same tablets.
 *
 * Everything lives in the app's internal storage (filesDir). Symlinks work
 * there, and reads do not go through the shared-storage FUSE layer:
 *
 *   <root>/disc/PS3_DISC.SFB, disc/PS3_GAME/...   the disc, streamed from the ISO
 *   <root>/elf/EBOOT.elf                           the EBOOT, decrypted on the Mac
 *   <root>/input.toml                              optional: the controls (port/input.toml)
 *   <root>/dev_flash/                              optional: firmware tree (FMOD's codecs)
 *   <root>/env.txt                                 optional: VAR=value per line, wins
 *
 * and the app makes, as run.sh does:
 *
 *   <root>/vfs/{PS3_DISC.SFB,PS3_GAME}             the disc VFS, symlinks only
 *   <root>/rpcs3/dev_hdd0/home/00000001/savedata   saves
 *   <root>/rpcs3/dev_hdd1/cache                    the title's cache partition
 *   <root>/cache/{spirv,pipeguard}, cache/vk_pipelines.bin
 *   <root>/log/boot-last.log                       all of stdout/stderr (also logcat, tag HeavenlySword)
 *
 * tools/android/push_data.sh fills in the inputs from the Mac. */
#ifdef __ANDROID__

#include <SDL2/SDL.h>
#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <mutex>
#include <string>

static std::string s_root;
static FILE* s_logf = nullptr;
static int s_log_pipe[2] = { -1, -1 };

static void* log_pump(void*)
{
    char buf[4096];
    std::string line;
    for (;;) {
        const ssize_t n = read(s_log_pipe[0], buf, sizeof buf);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            break;
        }
        if (s_logf) { fwrite(buf, 1, (size_t)n, s_logf); fflush(s_logf); }
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] == '\n') {
                __android_log_write(ANDROID_LOG_INFO, "HeavenlySword", line.c_str());
                line.clear();
            } else if (line.size() < 2000) {
                line.push_back(buf[i]);
            }
        }
    }
    return nullptr;
}

/* stdout and stderr go nowhere in an app: both go through a pipe to logcat
 * and to <root>/log/boot-last.log. The previous one is kept as boot-prev.log. */
static void log_start(void)
{
    const std::string dir = s_root + "/log";
    mkdir(dir.c_str(), 0755);
    rename((dir + "/boot-last.log").c_str(), (dir + "/boot-prev.log").c_str());
    s_logf = fopen((dir + "/boot-last.log").c_str(), "w");
    if (pipe(s_log_pipe) != 0) return;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    dup2(s_log_pipe[1], STDOUT_FILENO);
    dup2(s_log_pipe[1], STDERR_FILENO);
    pthread_t th;
    pthread_create(&th, nullptr, log_pump, nullptr);
    pthread_detach(th);
}

static void mkdirs(const std::string& path)
{
    std::string cur;
    size_t i = 0;
    while (i <= path.size()) {
        const size_t j = path.find('/', i);
        cur = path.substr(0, j == std::string::npos ? path.size() : j);
        if (!cur.empty()) mkdir(cur.c_str(), 0755);
        if (j == std::string::npos) break;
        i = j + 1;
    }
}

static bool exists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

/* ln -sfn target link */
static void link_to(const std::string& target, const std::string& link)
{
    const size_t slash = link.rfind('/');
    if (slash != std::string::npos) mkdirs(link.substr(0, slash));
    char cur[4096];
    const ssize_t n = readlink(link.c_str(), cur, sizeof cur - 1);
    if (n >= 0) {
        cur[n] = 0;
        if (target == cur) return;
    }
    unlink(link.c_str());
    if (symlink(target.c_str(), link.c_str()) != 0)
        fprintf(stderr, "[android] symlink %s -> %s failed: %s\n", link.c_str(), target.c_str(),
                strerror(errno));
}

/* ---------------------------------------------------------------------------
 * Keeping the SoC clocked for a frame loop
 *
 * The game is bursty: the main PPU thread and the SPU job threads work a few
 * milliseconds, then wait on each other. Android's governors read the gaps as
 * idle and drop the clocks, and the next burst starts slow. Two native levers,
 * as the Resistance port (same tablet) uses them, after libadrenotools and
 * soyjxck/dod3-recomp:
 *
 *  - ADPF (APerformanceHint): one session holding the game's worker threads,
 *    told the frame budget and what each frame actually took, so the
 *    scheduler raises clocks and places the threads ahead of a miss. Resolved
 *    with dlsym: the symbols are API 33/34. HS_ADPF=0 turns it off.
 *  - Adreno turbo: KGSL_PROP_PWRCTRL on /dev/kgsl-3d0 holds the GPU clock
 *    while the app is in front (it is given back in the background and at
 *    exit). HS_ADRENO_TURBO=0 turns it off.
 *
 * Threads join through ps3_android_adpf_register_thread, which the toolkit
 * calls weakly from every guest worker as it starts (host_worker_qos.h) and
 * from the present thread. Core pinning is not used: it measured worse on
 * this SoC in the Resistance 2 port (8.5 against 12.5 fps).
 * -----------------------------------------------------------------------*/
#define HS_KGSL_IOC_TYPE      0x09
#define HS_KGSL_PROP_PWRCTRL  0xE
struct hs_kgsl_prop { unsigned int type; void* value; size_t sizebytes; };
#define HS_IOCTL_KGSL_SETPROPERTY _IOW(HS_KGSL_IOC_TYPE, 0x32, struct hs_kgsl_prop)

static bool env_off(const char* name)
{
    const char* e = getenv(name);
    return e && (strcmp(e, "0") == 0 || strcasecmp(e, "off") == 0);
}

static std::atomic<int> s_turbo{0};

static void set_turbo(int enable)
{
    if (enable && env_off("HS_ADRENO_TURBO")) return;
    const int fd = open("/dev/kgsl-3d0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return;
    uint32_t pwrctrl = enable ? 0u : 1u;   /* 0: no idle power control, clocks held */
    hs_kgsl_prop prop = { HS_KGSL_PROP_PWRCTRL, &pwrctrl, sizeof pwrctrl };
    const int rc = ioctl(fd, HS_IOCTL_KGSL_SETPROPERTY, &prop);
    close(fd);
    if (rc == 0 && s_turbo.exchange(enable ? 1 : 0) != (enable ? 1 : 0))
        printf("[android] Adreno turbo %s\n", enable ? "on" : "off");
}

struct APerformanceHintManager;
struct APerformanceHintSession;

namespace {

constexpr int kMaxTids = 32;

struct AdpfApi {
    APerformanceHintManager* (*getManager)(void);
    APerformanceHintSession* (*createSession)(APerformanceHintManager*, const int32_t*, size_t, int64_t);
    int64_t (*getPreferredUpdateRateNanos)(APerformanceHintManager*);
    int (*updateTargetWorkDuration)(APerformanceHintSession*, int64_t);
    int (*reportActualWorkDuration)(APerformanceHintSession*, int64_t);
    void (*closeSession)(APerformanceHintSession*);
    int (*setThreads)(APerformanceHintSession*, const pid_t*, size_t);
};

std::mutex s_mu;
AdpfApi s_api;
APerformanceHintManager* s_mgr;
APerformanceHintSession* s_sess;
bool s_tried, s_down;
int32_t s_tids[kMaxTids];
int s_ntids;
int64_t s_rate_ns, s_target_ns, s_last_report_ns, s_pending_max_ns;

int64_t mono_ns()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

void prune_locked()
{
    const pid_t pid = getpid();
    int keep = 0;
    for (int i = 0; i < s_ntids; i++)
        if (syscall(SYS_tgkill, pid, (pid_t)s_tids[i], 0) == 0) s_tids[keep++] = s_tids[i];
    s_ntids = keep;
}

void push_threads_locked()
{
    prune_locked();
    if (!s_sess || !s_api.setThreads || s_ntids <= 0) return;
    pid_t pids[kMaxTids];
    for (int i = 0; i < s_ntids; i++) pids[i] = s_tids[i];
    s_api.setThreads(s_sess, pids, (size_t)s_ntids);
}

void close_locked(const char* why, int rc)
{
    fprintf(stderr, "[adpf] %s failed (%d): session closed\n", why, rc);
    if (s_sess && s_api.closeSession) s_api.closeSession(s_sess);
    s_sess = nullptr;
    s_target_ns = s_last_report_ns = s_pending_max_ns = 0;
}

void init_locked()
{
    s_tried = true;
    if (env_off("HS_ADPF")) { fprintf(stderr, "[adpf] off (HS_ADPF)\n"); return; }
    void* lib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return;
#define HS_SYM(f, n) s_api.f = reinterpret_cast<decltype(s_api.f)>(dlsym(lib, n))
    HS_SYM(getManager, "APerformanceHint_getManager");
    HS_SYM(createSession, "APerformanceHint_createSession");
    HS_SYM(getPreferredUpdateRateNanos, "APerformanceHint_getPreferredUpdateRateNanos");
    HS_SYM(updateTargetWorkDuration, "APerformanceHint_updateTargetWorkDuration");
    HS_SYM(reportActualWorkDuration, "APerformanceHint_reportActualWorkDuration");
    HS_SYM(closeSession, "APerformanceHint_closeSession");
    HS_SYM(setThreads, "APerformanceHint_setThreads");
#undef HS_SYM
    if (!s_api.getManager || !s_api.createSession || !s_api.getPreferredUpdateRateNanos ||
        !s_api.updateTargetWorkDuration || !s_api.reportActualWorkDuration || !s_api.closeSession ||
        !(s_mgr = s_api.getManager())) {
        dlclose(lib);
        s_api = {};
        s_mgr = nullptr;
        return;
    }
    s_rate_ns = s_api.getPreferredUpdateRateNanos(s_mgr);
}

}  // namespace

extern "C" void ps3_android_adpf_register_thread(int32_t tid)
{
    if (tid <= 0) return;
    std::lock_guard<std::mutex> lk(s_mu);
    if (s_down) return;
    for (int i = 0; i < s_ntids; i++)
        if (s_tids[i] == tid) return;
    if (s_ntids >= kMaxTids) prune_locked();
    if (s_ntids >= kMaxTids) return;
    s_tids[s_ntids++] = tid;
    push_threads_locked();
}

/* Once per presented frame, from the frame clock (main.cpp): the frame
 * budget and how long this frame took, present to present. */
extern "C" void hs_android_frame(int64_t target_ns, int64_t actual_ns)
{
    std::lock_guard<std::mutex> lk(s_mu);
    if (s_down) return;
    if (!s_tried) init_locked();
    if (!s_mgr) return;
    if (!s_sess) {
        prune_locked();
        if (s_ntids <= 0) return;
        s_sess = s_api.createSession(s_mgr, s_tids, (size_t)s_ntids, target_ns);
        if (!s_sess) {
            fprintf(stderr, "[adpf] createSession failed (%d threads): off\n", s_ntids);
            s_mgr = nullptr;
            return;
        }
        s_target_ns = target_ns;
        fprintf(stderr, "[adpf] session: %d threads, target %.1f ms, setThreads %s\n",
                s_ntids, target_ns / 1e6, s_api.setThreads ? "yes" : "no");
    }
    if (target_ns != s_target_ns) {
        const int rc = s_api.updateTargetWorkDuration(s_sess, target_ns);
        if (rc) { close_locked("updateTargetWorkDuration", rc); return; }
        s_target_ns = target_ns;
    }
    if (actual_ns < 100000) actual_ns = 100000;
    if (actual_ns > 250000000) actual_ns = 250000000;
    /* No faster than the manager wants; keep the worst frame in between. */
    const int64_t now = mono_ns();
    if (s_rate_ns > 0 && s_last_report_ns && now - s_last_report_ns < s_rate_ns * 3 / 4) {
        if (actual_ns > s_pending_max_ns) s_pending_max_ns = actual_ns;
        return;
    }
    if (s_pending_max_ns > actual_ns) actual_ns = s_pending_max_ns;
    s_pending_max_ns = 0;
    const int rc = s_api.reportActualWorkDuration(s_sess, actual_ns);
    if (rc) { close_locked("reportActualWorkDuration", rc); return; }
    s_last_report_ns = now;
}

static void adpf_reset_clock()
{
    std::lock_guard<std::mutex> lk(s_mu);
    s_target_ns = s_last_report_ns = s_pending_max_ns = 0;
}

static void perf_atexit()
{
    set_turbo(0);
    std::lock_guard<std::mutex> lk(s_mu);
    s_down = true;
    if (s_sess && s_api.closeSession) s_api.closeSession(s_sess);
    s_sess = nullptr;
}

static int lifecycle_watch(void*, SDL_Event* ev)
{
    switch (ev ? ev->type : 0) {
    case SDL_APP_WILLENTERBACKGROUND:
    case SDL_APP_TERMINATING:
        set_turbo(0);
        adpf_reset_clock();
        break;
    case SDL_APP_DIDENTERFOREGROUND:
        set_turbo(1);
        adpf_reset_clock();
        break;
    default:
        break;
    }
    return 1;
}

static void set_default(const char* name, const std::string& value)
{
    setenv(name, value.c_str(), 0);
}

/* <root>/env.txt: VAR=value per line, # comments; these override the defaults. */
static void read_env_file(void)
{
    FILE* f = fopen((s_root + "/env.txt").c_str(), "r");
    if (!f) return;
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* v = eq + 1;
        size_t len = strlen(v);
        while (len && (v[len - 1] == '\n' || v[len - 1] == '\r')) v[--len] = 0;
        setenv(p, v, 1);
        printf("[android] env.txt: %s=%s\n", p, v);
    }
    fclose(f);
}

void hs_android_setup(int* argc, char*** argv)
{
    const char* internal = SDL_AndroidGetInternalStoragePath();
    s_root = internal ? internal : "/data/local/tmp/heavenlysword";
    if (const char* r = getenv("HS_ROOT"); r && *r) s_root = r;
    mkdirs(s_root);
    log_start();
    printf("[android] root %s\n", s_root.c_str());

    read_env_file();

    const std::string r = s_root;
    /* run.sh: PS3_GAME is linked into the VFS root, so /dev_bdvd resolves into
     * the disc while the saves and caches stay outside it. */
    link_to(r + "/disc/PS3_DISC.SFB", r + "/vfs/PS3_DISC.SFB");
    link_to(r + "/disc/PS3_GAME", r + "/vfs/PS3_GAME");
    mkdirs(r + "/rpcs3/dev_hdd0/game");
    mkdirs(r + "/rpcs3/dev_hdd0/home/00000001/savedata");
    mkdirs(r + "/rpcs3/dev_hdd1/cache");
    mkdirs(r + "/cache/spirv");
    mkdirs(r + "/cache/pipeguard");

    setenv("HS_ROOT", r.c_str(), 1);
    set_default("PS3_VFS_ROOT", r + "/vfs");
    set_default("PS3_HDD0_ROOT", r + "/rpcs3/dev_hdd0");
    set_default("PS3_HDD1_ROOT", r + "/rpcs3/dev_hdd1");
    set_default("PS3_GAMEDATA_ROOT", r + "/rpcs3");
    set_default("PS3_BOOT_PATH", "/dev_bdvd/PS3_GAME/USRDIR/EBOOT.BIN");
    set_default("PS3RECOMP_SPIRV_CACHE", r + "/cache/spirv");
    /* Adreno's shader compiler can crash in vkCreateGraphicsPipelines: the
     * pair that killed a run is skipped on the next one (rsx_vulkan_backend.c). */
    set_default("PS3RECOMP_VK_PIPE_GUARD", r + "/cache/pipeguard");
    set_default("PS3RECOMP_VK_PIPELINE_CACHE", r + "/cache/vk_pipelines.bin");
    /* FFmpeg for the PAMF movies, in the APK beside libmain.so when the build
     * had it (package_apk.sh); dlopen finds it by name there. */
    set_default("PS3RECOMP_FFMPEG_AVCODEC", "libavcodec.so");
    set_default("PS3RECOMP_FFMPEG_AVUTIL", "libavutil.so");
    if (exists(r + "/dev_flash/sys")) set_default("PS3_DEV_FLASH", r + "/dev_flash");
    if (exists(r + "/input.toml")) set_default("PS3_INPUT_MAP", r + "/input.toml");
    /* run.sh */
    set_default("PS3_TITLE", "Heavenly Sword");
    set_default("PS3_VERBOSE", "0");
    set_default("PS3_PAD_LIGHT", "D6AA46");
    /* SDL's AAudio stream asks for more slack than CoreAudio's (PES 2013 and
     * the Resistance ports, same tablet). */
    set_default("AUDIO_ELASTIC", "16");
    /* The Vulkan backend with its SDL window and the guest's own programs
     * through the shared draw engine, draws batched per submission. */
    set_default("PS3RECOMP_VK_WINDOW", "1");
    set_default("PS3RECOMP_FULLSCREEN", "1");
    set_default("PS3RECOMP_VK_GUEST_PROGRAMS", "1");
    set_default("VK_DRAW_BATCH", "1");
    /* No keyboard on a tablet: SDL controllers only. */
    set_default("PAD_NO_KEYBOARD", "1");

    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    /* A tablet's accelerometer is not a pad: SDL would list it as joystick 0. */
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");

    /* 1 us timer slack (Android's default is 50 us): the frame clock and the
     * job waits sleep for short spans many times a frame. */
    prctl(PR_SET_TIMERSLACK, 1000UL, 0, 0, 0);
    set_turbo(1);
    std::atexit(perf_atexit);
    SDL_AddEventWatch(lifecycle_watch, nullptr);

    static std::string eboot = r + "/elf/EBOOT.elf";
    if (const char* e = getenv("HS_EBOOT"); e && *e) eboot = e;
    if (!exists(eboot))
        fprintf(stderr, "[android] %s is missing: copy the game from the launcher "
                        "(or tools/android/push_data.sh)\n", eboot.c_str());
    static char arg0[] = "HeavenlySwordRecomp";
    static char* av[3] = { arg0, (char*)eboot.c_str(), nullptr };
    *argc = 2;
    *argv = av;
}

#endif /* __ANDROID__ */
