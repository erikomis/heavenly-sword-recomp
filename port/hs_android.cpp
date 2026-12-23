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
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <dirent.h>
#include <jni.h>
#include <sched.h>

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

/* The guest's main PPU thread and the RSX FIFO thread, set as they start
 * (hs_android_main_thread / hs_android_rsx_thread below). */
static std::atomic<int> s_main_tid{0};
static std::atomic<int> s_rsx_tid{0};

/* HS_ADPF_CRIT=1: an ADPF session of the critical path only (the main PPU
 * thread and the RSX thread) that reports what they actually ran, not the
 * wall time between presents. With the default, every guest worker (up to 32
 * threads, pollers included) is in the session and each frame reports its
 * full duration, waits too, so below 30 fps it is always "late" and the
 * system keeps raising clocks on all of them: heat. Measured with the thread
 * CPU clocks, a wait no longer counts as work (PPSSPP does the same). Use it
 * with HS_ADPF_TARGET_MS=33.3 for an honest 30 fps budget. */
static bool adpf_crit()
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("HS_ADPF_CRIT"); on = (e && e[0] == '1') ? 1 : 0; }
    return on == 1;
}

/* CPU time a thread of this process has run, from its per-thread clock
 * (CPUCLOCK_SCHED | CPUCLOCK_PERTHREAD, as pthread_getcpuclockid builds it). */
static int64_t tid_cpu_ns(int tid)
{
    if (tid <= 0) return -1;
    const clockid_t c = (clockid_t)((~(unsigned)tid << 3) | 6u);
    timespec ts;
    if (clock_gettime(c, &ts) != 0) return -1;
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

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
    if (adpf_crit()) return;   /* the session takes s_main_tid/s_rsx_tid itself */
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
    if (adpf_crit()) {
        /* The critical threads, and what the busier of them ran since the
         * last frame. Until both have started there is no session. */
        static int64_t last_cpu[2] = { -1, -1 };
        const int tids[2] = { s_main_tid.load(), s_rsx_tid.load() };
        if (tids[0] <= 0 || tids[1] <= 0) return;
        int64_t busy = 0;
        for (int i = 0; i < 2; i++) {
            const int64_t c = tid_cpu_ns(tids[i]);
            if (c >= 0 && last_cpu[i] >= 0 && c - last_cpu[i] > busy) busy = c - last_cpu[i];
            last_cpu[i] = c;
        }
        if (busy <= 0) return;   /* the first frame: no delta yet */
        actual_ns = busy;
        if (!s_sess) { s_ntids = 2; s_tids[0] = tids[0]; s_tids[1] = tids[1]; }
    }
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
        fprintf(stderr, "[adpf] session: %d threads, target %.1f ms, setThreads %s%s\n",
                s_ntids, target_ns / 1e6, s_api.setThreads ? "yes" : "no",
                adpf_crit() ? ", critical path only (CPU time)" : "");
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

#ifdef HS_PGO_GENERATE
extern "C" void __llvm_profile_set_filename(const char*);   /* compiler-rt's profile runtime */
extern "C" int __llvm_profile_write_file(void);
#endif

static int lifecycle_watch(void*, SDL_Event* ev)
{
    switch (ev ? ev->type : 0) {
    case SDL_APP_WILLENTERBACKGROUND:
    case SDL_APP_TERMINATING:
#ifdef HS_PGO_GENERATE
        __llvm_profile_write_file();
#endif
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

/* ---------------------------------------------------------------------------
 * Which cores the busy threads run on
 *
 * A profile of the chapter 1 fight (simpleperf, 20 s, 2026-12-17) showed:
 *  - the guest's main thread, the frame's critical path, spent a quarter of
 *    its time on the two 2.0 GHz cores and 5% on the 3.2 GHz one;
 *  - FMOD's lifted SPU mixer used three quarters of a core, spread over the
 *    fast cores.
 * The mixer only has to keep up with the audio: it goes to the slowest
 * cluster. (Pinning every thread to its own core measured worse in the
 * Resistance 2 port.) The clusters come from cpufreq, not a fixed list.
 *
 * Measured on the chapter 1 fight (430-500 s), this placement is neutral:
 * 12.5 fps without it, 12.0 with it (ch1g/ch1h). Keeping the 3.2 GHz core
 * for the main thread alone was neutral too (PGO build: 15.1 fps with it,
 * 14.8 without, ch1k/ch1l), though the main thread then ran there 100% of
 * the time: the frame waits on the SPU job phase, which runs on the other
 * cores. What it still buys is the mixer off the cores the game needs.
 * HS_THREAD_PLACE=0 turns it off.
 * -----------------------------------------------------------------------*/
static cpu_set_t s_fast_cpus, s_slow_cpus;

extern "C" void hs_android_main_thread(void)
{
    s_main_tid = (int)syscall(SYS_gettid);
    prctl(PR_SET_NAME, "ppu main", 0, 0, 0);
}

extern "C" void hs_android_rsx_thread(void)
{
    s_rsx_tid = (int)syscall(SYS_gettid);
    prctl(PR_SET_NAME, "rsx fifo", 0, 0, 0);
    if (env_off("HS_TIMERSLACK_ALL")) prctl(PR_SET_TIMERSLACK, 1000UL, 0, 0, 0);
}

static bool place_init(void)
{
    if (env_off("HS_THREAD_PLACE")) return false;
    long freq[CPU_SETSIZE];
    int n = 0;
    long lo = 0, hi = 0;
    for (; n < 64; n++) {
        char path[96];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", n);
        FILE* f = fopen(path, "r");
        if (!f) break;
        if (fscanf(f, "%ld", &freq[n]) != 1) freq[n] = 0;
        fclose(f);
        if (!lo || freq[n] < lo) lo = freq[n];
        if (freq[n] > hi) hi = freq[n];
    }
    if (n < 2 || lo == hi) return false;   /* one cluster: nothing to choose */
    CPU_ZERO(&s_fast_cpus);
    CPU_ZERO(&s_slow_cpus);
    for (int i = 0; i < n; i++) CPU_SET(i, freq[i] == lo ? &s_slow_cpus : &s_fast_cpus);
    printf("[android] thread placement: %d slow core(s) at %ld MHz for audio, %d faster for the game\n",
           CPU_COUNT(&s_slow_cpus), lo / 1000, CPU_COUNT(&s_fast_cpus));
    return true;
}

static void* place_loop(void*)
{
    prctl(PR_SET_NAME, "hs placer", 0, 0, 0);
    enum { MAXT = 512 };
    static int done[MAXT];
    int ndone = 0;
    for (;;) {
        sleep(2);
        DIR* d = opendir("/proc/self/task");
        if (!d) continue;
        while (dirent* e = readdir(d)) {
            const int tid = atoi(e->d_name);
            if (tid <= 0) continue;
            bool seen = false;
            for (int i = 0; i < ndone && !seen; i++) seen = done[i] == tid;
            if (seen) continue;
            char path[64], comm[32] = "";
            snprintf(path, sizeof path, "/proc/self/task/%d/comm", tid);
            if (FILE* f = fopen(path, "r")) {
                if (!fgets(comm, sizeof comm, f)) comm[0] = 0;
                fclose(f);
            }
            comm[strcspn(comm, "\n")] = 0;
            const cpu_set_t* set = nullptr;
            const char* why = nullptr;
            if (!strncmp(comm, "spu FMOD", 8)) {
                /* FMOD's SPU mixer saturates a 2.0 GHz slow core during heavy
                 * chapter 1 combat (dropping 40-59 audio blocks/s = choppy
                 * holes). Give it the 6 fast cores and THREAD_PRIORITY_AUDIO
                 * (nice -16) by default so battle audio stays glitch-free;
                 * HS_FMOD_SLOW=1 restores slow-core pinning. */
                const char* fs = getenv("HS_FMOD_SLOW");
                if (fs && fs[0] == '1') { set = &s_slow_cpus; why = "audio mixer (slow)"; }
                else { set = &s_fast_cpus; why = "audio mixer"; }
                setpriority(PRIO_PROCESS, tid, -16);
            }
            else if (!strncmp(comm, "ppu FMOD", 8)) {
                /* Keep FMOD's PPU mixer/stream threads at audio priority too. */
                setpriority(PRIO_PROCESS, tid, -16);
                if (ndone < MAXT) done[ndone++] = tid;
                continue;
            }
            else if (tid == s_main_tid || tid == s_rsx_tid || !strncmp(comm, "spurs pm", 8)) {
                set = &s_fast_cpus; why = "frame path";
            }
            if (!set) continue;   /* named later, perhaps: looked at again next pass */
            if (ndone < MAXT) done[ndone++] = tid;
            if (sched_setaffinity(tid, sizeof *set, set) == 0)
                printf("[android] thread placement: %d '%s' (%s) -> %s cores\n", tid, comm, why,
                       set == &s_slow_cpus ? "slow" : "fast");
        }
        closedir(d);
    }
    return nullptr;
}

static void place_start(void)
{
    if (!place_init()) return;
    pthread_t t;
    if (pthread_create(&t, nullptr, place_loop, nullptr) == 0) pthread_detach(t);
}

#ifdef HS_PGO_GENERATE
/* The instrumented build (HS_PGO=generate): the counters go to
 * files/pgo/hs-<pid>.profraw. Android ends an app without running atexit, so
 * they are written every 30 s and when the app goes to the background;
 * tools/android/pgo.sh pulls them. */
static void* pgo_loop(void*)
{
    prctl(PR_SET_NAME, "hs pgo", 0, 0, 0);
    for (;;) {
        sleep(30);
        __llvm_profile_write_file();
    }
    return nullptr;
}
static void pgo_start(const std::string& root)
{
    mkdir((root + "/pgo").c_str(), 0755);
    static std::string pattern = root + "/pgo/hs-%p.profraw";
    __llvm_profile_set_filename(pattern.c_str());
    pthread_t t;
    if (pthread_create(&t, nullptr, pgo_loop, nullptr) == 0) pthread_detach(t);
    printf("[android] PGO: instrumented build, counters to %s\n", pattern.c_str());
}
#endif

/* ---------------------------------------------------------------------------
 * On-screen controls
 *
 * HSActivity's TouchControls view draws the pad over the game and sends its
 * state here from the UI thread on every change: buttons as CELL_PAD_CTRL_*
 * bits, the sticks packed lx | ly<<8 | rx<<16 | ry<<24. cellPad merges it
 * into port 0, so a real controller and the touch pad work together.
 * -----------------------------------------------------------------------*/
extern "C" void ps3_pad_touch_set(uint32_t buttons, uint32_t axes);

extern "C" JNIEXPORT void JNICALL
Java_io_github_heavenlyswordrecomp_HSActivity_nativeTouchPad(JNIEnv*, jclass, jint buttons, jint axes)
{
    static std::atomic<bool> s_said{false};
    if (buttons && !s_said.exchange(true))
        printf("[touch] on-screen pad: first press (buttons 0x%04X)\n", (unsigned)buttons);
    ps3_pad_touch_set((uint32_t)buttons, (uint32_t)axes);
}

/* Tilt: the tablet's gravity sensor as the SIXAXIS (TiltSensor.java). The
 * game reads it where a DS3 is tilted: the camera pan on the bridge, Kai's
 * arrow aftertouch, the cannons. Readings in DS3 units, 512 the centre. */
extern "C" void ps3_pad_tilt_set(int on, uint32_t x, uint32_t y, uint32_t z, uint32_t g);

extern "C" JNIEXPORT void JNICALL
Java_io_github_heavenlyswordrecomp_HSActivity_nativeTilt(JNIEnv*, jclass, jboolean on,
                                                         jint x, jint y, jint z, jint g)
{
    static std::atomic<int> s_said{-1};
    const int now = on ? 1 : 0;
    if (s_said.exchange(now) != now)
        printf("[tilt] tablet tilt as the SIXAXIS: %s\n", now ? "on" : "off");
    ps3_pad_tilt_set(now, (uint32_t)x, (uint32_t)y, (uint32_t)z, (uint32_t)g);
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
     * the Resistance ports, same tablet). ITU downmix avoids hard-clipping
     * distortion on loud 7.1 battle mixes. */
    set_default("AUDIO_ELASTIC", "16");
    set_default("PS3_AUDIO_DOWNMIX", "itu");
    /* The Vulkan backend with its SDL window and the guest's own programs
     * through the shared draw engine, draws batched per submission. */
    set_default("PS3RECOMP_VK_WINDOW", "1");
    set_default("PS3RECOMP_FULLSCREEN", "1");
    set_default("PS3RECOMP_VK_GUEST_PROGRAMS", "1");
    set_default("VK_DRAW_BATCH", "1");
    set_default("VK_DRAW_BATCH_ASYNC", "1");
    set_default("VK_DRAW_BATCH_MAX", "1024");
    set_default("VK_NARROW_BARRIERS", "1");
    /* 1:1 720p swapchain by default on Android (override with 0 or 1080 in
     * env.txt): lets Android's Hardware Composer/DPU scale 720p to the 2190+
     * row tablet panel in display hardware at zero GPU cost (~8.3x fewer
     * present-blit pixels than native 3504x2190 -> steadier 30 fps & thermals). */
    set_default("PS3RECOMP_VK_SWAPCHAIN_MAX_H", "720");
    /* Gentle display-gamma lift (1.22) so Heavenly Sword's dark shadows do not
     * crush on Android tablet panels; override with PS3_GAMMA=1.0 in env.txt. */
    set_default("PS3_GAMMA", "1.22");
    /* 250 us idle poll (4000 Hz) instead of 100 us (10000 Hz): SPU put moves
     * still wake immediately via g_gcm_put_doorbell, while cutting idle
     * scheduler wakeups on mobile big cores. */
    set_default("PS3_FRAMECLOCK_US", "250");
    /* Skip the per-read TLS spin counters in vm_read8/16/32/64, GETLLAR, and
     * MFC DMA repeat watchdog: in a dlopen'd Android library every TLS access
     * goes through __tlsdesc_dynamic (~3% of total CPU). Override to 1 when
     * debugging hangs. */
    set_default("PPU_HOTREAD", "0");
    set_default("SPU_SPIN_WATCH", "0");
    set_default("SPU_DMA_REPEAT_LIMIT", "0");
    set_default("SPU_RECENT_PC", "0");
    /* Spread full texture rehashes over 32 frames instead of 8 (sparse hash
     * still runs every frame and catches dynamic uploads immediately). */
    set_default("PS3RECOMP_ENG_TEXHASH_EVERY", "32");
    /* Short lock-line spin (~5 us) before futex park: keeps contended SPU
     * GETLLAR/PUTLLC handoffs snappy without wasting cores. (SPU_LOCKLINE_WFE=1
     * regressed to 38% CPU in simpleperf because 256 x <=100 us WFE waits
     * stalled threads for milliseconds when a holder was preempted.) */
    set_default("SPU_LOCKLINE_SPIN", "512");
    /* ARM64 monitor-based wait (ldaxr + wfe) in the WWS job-manager spin loops
     * (func_00CAE0E8 / func_00CAE13C): replaces hot Prime-X4 busy spins with
     * low-power hardware waits that wake on the cache-line write. */
    set_default("HS_JOBWAIT_WFE", "1");
    /* Past 20 us the job wait sleeps on a watch of the counters' line instead
     * of WFE (port/main.cpp hs_jobwait_park): n7park vs n7base on the tablet,
     * the three wait functions (5.3% of all samples) left the profile, -3%
     * CPU, same fps, worst 5 s window 18.8 vs 17.8. */
    set_default("HS_JOBWAIT_PARK", "1");
    /* The GPU is free to clock down: holding it at max (KGSL pwrctrl off)
     * spends the SoC's shared thermal budget on a GPU idle most of the frame.
     * n6tb: 26.0 fps (worst 5 s 23.3) on 3.7 cores vs ~20.7 on 4.2 with it
     * held. HS_ADRENO_TURBO=1 holds it again. */
    set_default("HS_ADRENO_TURBO", "0");
    /* No keyboard on a tablet: SDL controllers only. */
    set_default("PAD_NO_KEYBOARD", "1");

    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    /* A tablet's accelerometer is not a pad: SDL would list it as joystick 0. */
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");

    /* 1 us timer slack (Android's default is 50 us): the frame clock and the
     * job waits sleep for short spans many times a frame. Slack is per thread
     * and inherited, so set here it reaches every thread and turns off timer
     * coalescing for all of them. HS_TIMERSLACK_ALL=0 leaves the default 50 us
     * on the rest and gives 1 us to the frame clock's thread only
     * (hs_android_rsx_thread), the one that paces presents. */
    if (!env_off("HS_TIMERSLACK_ALL")) prctl(PR_SET_TIMERSLACK, 1000UL, 0, 0, 0);
    set_turbo(1);
    place_start();
#ifdef HS_PGO_GENERATE
    pgo_start(r);
#endif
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
