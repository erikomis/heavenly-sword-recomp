/*
 * Heavenly Sword (PS3, BCUS98132) -- ps3recomp runner. Taken from the Afro
 * Samurai port's runner (itself from the PES 2013 port and the toolkit
 * template).
 *
 * This is the runner. It boots a lifted title through the toolkit's PPU
 * scaffold: allocate the flat guest VM, load the PPU ELF named on the command
 * line, register the lifted function table and the HLE NID handlers, start a
 * frame clock, and dispatch the entry OPD.
 *
 * The scaffold does the work; nothing below reimplements it. ppu_load_elf,
 * ppu_recomp_register, ppu_hle_init, ppu_sysprx_register, ppu_fs_register,
 * lv2_init_syscalls and ppu_run all come from the toolkit, compiled into this
 * project from PS3RECOMP_DIR (see CMakeLists.txt). What is left here is the
 * part a port owns: which backend to present through, how the frame clock is
 * paced, and whatever diagnostics the title turns out to need.
 *
 * runtime/ppu/tests/boot_main.cpp in the toolkit is the same boot in its
 * fully-instrumented form -- crash filter, hang watchdog, guest-PC sampling
 * profiler. Read it when a boot goes wrong; copy from it what the title
 * needs. It is deliberately not what a fresh project starts with.
 *
 * The one part that IS duplicated from it is the frame clock below, because a
 * port is expected to change its pacing and a shared one would be the wrong
 * shape for that. It was copied faithfully, comments and all. If a pacing bug
 * is fixed in one of the two, look at the other.
 *
 * This builds on Windows, macOS and Linux. CI builds and runs it against the
 * boot smoke title on the last two, and compile-checks it against clang-cl on
 * the first (tools/check_ppu_scaffold.py).
 */

/* The lifter's generated header, which declares ppu_context and the function
 * table. It comes first: everything below is written against that struct. */
#include <algorithm>
#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#endif
#include "ppu_recomp.h"

/* The Win32 names -- Sleep, GetTickCount64, CreateThread, InterlockedIncrement,
 * VirtualAlloc, the scalar typedefs -- from one place. On Windows this is a
 * passthrough to <windows.h>; off Windows the toolkit's shim supplies the same
 * names over pthreads and mmap, so the call sites below are written once. */
#include "win32_compat.h"
#include "host_worker_qos.h"
#include "spu_coherency.h"   /* the job-wait line watch (HS_JOBWAIT_PARK) */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/mman.h>   /* mmap: the guest arena, see alloc_guest_vm */
#include <signal.h>
#include <unistd.h>     /* _exit */
#endif

static int quit_signal_take(void);   /* SIGINT/SIGTERM asked to quit (below) */

#if defined(__ANDROID__)
#include <pthread.h>
#endif
#if defined(__APPLE__)
#include <pthread.h>
#include <pthread/qos.h>
#include <CoreFoundation/CoreFoundation.h>   /* the main thread's run loop */
#endif

#ifdef _WIN32
/* timeBeginPeriod: <windows.h> arrives with WIN32_LEAN_AND_MEAN set, which
 * excludes the multimedia timer API, so it is asked for by name -- and after
 * windows.h, since timeapi.h uses UINT. No shim exists off Windows because
 * there is nothing to shim: the 15.6 ms default timer granularity this works
 * around is a Windows problem. */
#include <timeapi.h>
#ifdef _MSC_VER
#include <intrin.h>   /* _mm_pause */
#endif
#endif

/* ---------------------------------------------------------------------------
 * What the scaffold gives this file
 * -----------------------------------------------------------------------*/
extern "C" {
uint32_t ppu_load_elf(const char* path);      /* ELF -> guest RAM, returns entry OPD */
extern "C" void hs_apply_aspect(void);       /* aspect.cpp: PS3_ASPECT (hor+, vert+) */
#if defined(__APPLE__)
extern "C" int  rsx_metal_screen_px(unsigned* w, unsigned* h);   /* toolkit: PS3_ASPECT=auto */
#elif defined(_WIN32)
extern "C" int  hs_windows_screen_px(unsigned* w, unsigned* h);  /* hs_windows.cpp: PS3_ASPECT=auto */
static int rsx_metal_screen_px(unsigned* w, unsigned* h) { return hs_windows_screen_px(w, h); }
#else
/* No Metal: the screen's shape comes from hs_android.cpp (PS3_ASPECT), not
 * from here. */
static int rsx_metal_screen_px(unsigned*, unsigned*) { return 0; }
#endif
void     ppu_recomp_register(void);           /* generated: lifted table -> address map */
void     ppu_hle_init(void);                  /* firmware import NID -> HLE handler */
void     ppu_sysprx_register(void);           /* boot-critical CRT (sys_initialize_tls, ...) */
void     ppu_fs_register(void);               /* cellFs over the real game directory */
void     lv2_init_syscalls(void);             /* the lv2 syscall table */

/* libs/system/cellGame.c: title id / category / version out of PARAM.SFO.
 * Without it cellGame answers cellGameBootCheck with the placeholder
 * 'BLES00000', and every /dev_hdd0/game/<title>_INSTALL path the title builds
 * from that id names a directory that cannot exist. */
void     cellGame_init_from_paramsfo(const char* sfo_path);
int      ppu_run(uint32_t entry_opd, uint32_t stack_top);

/* This project's own: load whatever real system PRX modules the title needs
 * into guest RAM and register their exports. stubs.cpp has the empty version
 * a game with no lifted PRX wants. */
void     ps3_load_prx_modules(void);

extern const char* ppu_vfs_root;              /* host dir the PS3 mount points map into */

void     ps3_host_quit(const char* why);      /* cellSysutil.c: REQUEST_EXITGAME, then exit 0 */

/* The status the guest handed to sys_process_exit. A title that exits that way
 * never returns through ppu_run, so this is only read on the path where the
 * entry function unwound instead. */
extern int     g_sys_process_exit_called;
extern int32_t g_sys_process_exit_code;

/* Host-provided symbols the runtime and the HLE libraries link against. */
uint8_t* vm_base = nullptr;
extern uint32_t ppu_vm_size;                  /* ppu_loader.cpp: the OOB guard */

/* Guest-callback dispatch. g_ps3_guest_caller is the hook the HLE runtime
 * calls back into recompiled code through -- cellSysutil events and the GCM
 * vblank/flip handlers. ppu_guest_call does the OPD -> dispatch. */
typedef void (*ps3_guest_caller_fn)(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                    uint64_t, uint64_t, uint64_t, uint64_t);
extern ps3_guest_caller_fn g_ps3_guest_caller;
uint64_t ppu_guest_call(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                        uint64_t, uint64_t, uint64_t, uint64_t);

/* The GCM half of the frame clock. */
void     cellGcmTickVBlank(void);
void     cellGcmTickFlip(void);
int      cellGcm_take_flip_pending(void);
void     cellGcm_rsx_process_fifo(void);      /* drain get -> put */
unsigned cellGcm_flip_request_count(void);
}

/* Toolkit PS3_SAMPLE sampler: C++ linkage in ppu_loader.cpp (no-op unless the
 * environment asks for it), so it sits outside the extern "C" block above. */
void ps3_sampler_start(void);

/* PPU job-manager spin-wait relax (tools/ppu_spin_wfe.py on func_00CAE0E8 /
 * func_00CAE13C). Those two functions spend ~12 ms/frame (28% of the main PPU
 * thread) tight-looping PPU_FENCE(seq_cst) waiting for the six 16-bit SPU
 * worker progress counters at ea..ea+0xA (all in one 64-byte cache line).
 * HS_JOBWAIT_WFE=1 (default on Android/Windows): on ARM64 arms the exclusive
 * monitor with ldaxr and sleeps in WFE (~10 ns wake on any SPU counter write,
 * or <=100 us via the kernel event stream), cutting Prime X4 heat and L3 bus
 * contention; on x86_64 emits _mm_pause(). HS_JOBWAIT_WFE=0 disables. */
/* HS_JOBWAIT_PARK=1: past a short WFE phase, the waiting thread sleeps until
 * the counters' line is written, instead of staying awake in WFE (on Android
 * the kernel event stream ends a WFE every 100 us, so the core never idles
 * and its time can't go to a job lane). What the loop is was read in Ghidra
 * (analysis/ghidra): func_00CAE0E8 waits until the smallest of seven u16
 * progress counters at base+0x12..0x1E reaches a target, func_00CAE13C does
 * the same for every queued job; ea here is base+0x14, so ea-2..ea+0xA holds
 * them all, inside one 128-byte line.
 *
 * The wake is the toolkit's coherence watch (spu_coh_watch_add): it marks the
 * line, so every real write to it -- an SPU's MFC put or atomic, a PPU store
 * or CAS -- calls hs_jobwait_written under the lock-line lock after the data
 * is in memory. No wake can be lost: the waiter reads the generation, then
 * compares the counters with what the previous call saw, and sleeps only if
 * neither moved, under the same lock the writer takes to wake it. A write
 * outside the coherent paths costs at most the 1 ms timeout. */
static spu_coh_watch      s_jw_watch;
static uint32_t           s_jw_line = 0;            /* 0: not armed */
static volatile uint32_t  s_jw_gen = 0;
static volatile uint32_t  s_jw_waiters = 0;
static SRWLOCK            s_jw_lk = SRWLOCK_INIT;
static CONDITION_VARIABLE s_jw_cv = CONDITION_VARIABLE_INIT;

static void hs_jobwait_written(void*)
{
    __atomic_add_fetch(&s_jw_gen, 1u, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&s_jw_waiters, __ATOMIC_SEQ_CST)) {
        AcquireSRWLockExclusive(&s_jw_lk);
        ReleaseSRWLockExclusive(&s_jw_lk);
        WakeAllConditionVariable(&s_jw_cv);
    }
}

static int hs_jobwait_park(uint32_t ea)
{
    static int s_on = -1;
    if (s_on < 0) {
        const char* e = getenv("HS_JOBWAIT_PARK");
        s_on = (e && e[0] == '1') ? 1 : 0;
    }
#if defined(_WIN32)
    (void)ea; (void)s_on;
    return 0;   /* not built or measured there yet (clock_gettime) */
#else
    if (!s_on || !vm_base || ea < 4u || (ea + 12u) > ppu_vm_size) return 0;
    const uint32_t base = (ea - 4u) & ~3u;          /* covers ea-2..ea+0xA */
    if ((base & ~127u) != ((base + 15u) & ~127u)) return 0;   /* spans lines */

    /* Per waiting thread: the counters the last call saw, and since when.
     * The first 20 us without a change stay in WFE, so a short wait never
     * pays a sleep and a wake (a WFE can last 100 us, so this is time, not a
     * count of calls). */
    static thread_local uint32_t t_seen[4];
    static thread_local uint32_t t_base = 0;
    static thread_local uint64_t t_since = 0;
    uint32_t now[4];
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    const uint64_t ns = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    memcpy(now, vm_base + base, sizeof now);
    if (t_base != base || memcmp(now, t_seen, sizeof now)) {
        memcpy(t_seen, now, sizeof now); t_base = base; t_since = ns;
        return 0;
    }
    if (ns - t_since < 20000u) return 0;

    const uint32_t line = base & ~127u;
    if (__atomic_load_n(&s_jw_line, __ATOMIC_ACQUIRE) != line) {
        spu_lockline_lock();
        if (s_jw_line != line) {
            if (s_jw_line) spu_coh_watch_remove(&s_jw_watch);
            spu_coh_watch_add(&s_jw_watch, line, hs_jobwait_written, nullptr);
            __atomic_store_n(&s_jw_line, line, __ATOMIC_RELEASE);
        }
        spu_lockline_unlock();
    }

    const uint32_t g0 = __atomic_load_n(&s_jw_gen, __ATOMIC_SEQ_CST);
    AcquireSRWLockExclusive(&s_jw_lk);
    __atomic_add_fetch(&s_jw_waiters, 1u, __ATOMIC_SEQ_CST);
    memcpy(now, vm_base + base, sizeof now);
    if (__atomic_load_n(&s_jw_gen, __ATOMIC_SEQ_CST) == g0 && !memcmp(now, t_seen, sizeof now))
        SleepConditionVariableSRW(&s_jw_cv, &s_jw_lk, 1, 0);
    __atomic_sub_fetch(&s_jw_waiters, 1u, __ATOMIC_SEQ_CST);
    ReleaseSRWLockExclusive(&s_jw_lk);
    return 1;
#endif
}

void hs_ppu_spin_relax(uint32_t ea)
{
    if (hs_jobwait_park(ea)) return;
#if defined(__aarch64__)
    static int s_wfe = -1;
    if (s_wfe < 0) {
        const char* e = getenv("HS_JOBWAIT_WFE");
        s_wfe = (e && e[0] == '1') ? 1 : 0;
    }
    if (s_wfe && vm_base && (ea + 4u) <= ppu_vm_size) {
        const uint32_t* p = (const uint32_t*)(vm_base + (ea & ~3u));
        uint32_t dummy;
        __asm__ __volatile__("ldaxr %w0, [%1]\n\twfe\n\tclrex"
                             : "=&r"(dummy) : "r"(p) : "memory");
    }
#elif defined(_WIN32) || defined(__x86_64__)
    (void)ea;
    static int s_pause = -1;
    if (s_pause < 0) {
        const char* e = getenv("HS_JOBWAIT_WFE");
        s_pause = (e && e[0] == '1') ? 1 : 0;
    }
    if (s_pause) {
        for (int i = 0; i < 8; i++) {
#if defined(_MSC_VER)
            _mm_pause();
#else
            __builtin_ia32_pause();
#endif
        }
    }
#else
    (void)ea;
#endif
}

/* ---------------------------------------------------------------------------
 * RSX present backend
 * -----------------------------------------------------------------------*/
/* Windows supports both Vulkan (default when built with PS3RECOMP_RSX_VULKAN,
 * reusing the Vulkan backend) and D3D12 (selected via PS3_RENDERER=d3d12).
 * Metal on Apple, Vulkan on Android, and the null backend anywhere else. */
#if defined(_WIN32)
extern "C" int  rsx_d3d12_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_d3d12_backend_present(void);
extern "C" int  rsx_d3d12_backend_pump_messages(void);
#  ifdef PS3RECOMP_RSX_VULKAN
extern "C" int  rsx_vulkan_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_vulkan_backend_present(void);
extern "C" int  rsx_vulkan_backend_pump_messages(void);
static int win_use_vulkan(void)
{
    static int vk = -1;
    if (vk < 0) {
        const char* r = getenv("PS3_RENDERER");
        vk = (r && (_stricmp(r, "d3d12") == 0 || _stricmp(r, "dx12") == 0)) ? 0 : 1;
    }
    return vk;
}
static int  rsx_backend_init(uint32_t w, uint32_t h, const char* title)
{
    return win_use_vulkan() ? rsx_vulkan_backend_init(w, h, title)
                            : rsx_d3d12_backend_init(w, h, title);
}
static void rsx_backend_present(void)
{
    if (win_use_vulkan()) rsx_vulkan_backend_present();
    else                  rsx_d3d12_backend_present();
}
static int  rsx_backend_pump(void)
{
    return win_use_vulkan() ? rsx_vulkan_backend_pump_messages()
                            : rsx_d3d12_backend_pump_messages();
}
#    define RSX_BACKEND_NAME (win_use_vulkan() ? "Vulkan" : "D3D12")
#  else
#    define rsx_backend_init    rsx_d3d12_backend_init
#    define rsx_backend_present rsx_d3d12_backend_present
#    define rsx_backend_pump    rsx_d3d12_backend_pump_messages
#    define RSX_BACKEND_NAME    "D3D12"
#  endif
#elif defined(__APPLE__)
extern "C" int  rsx_metal_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_metal_backend_present(void);
extern "C" int  rsx_metal_backend_pump_messages(void);
#  define rsx_backend_init    rsx_metal_backend_init
#  define rsx_backend_present rsx_metal_backend_present
#  define rsx_backend_pump    rsx_metal_backend_pump_messages
#  define RSX_BACKEND_NAME    "Metal"
#elif defined(__ANDROID__) && defined(PS3RECOMP_RSX_VULKAN)
/* Android: the Vulkan backend, with its SDL window (hs_android.cpp sets
 * PS3RECOMP_VK_WINDOW and the guest-program path, as the PES 2013 and
 * Resistance ports do on the same tablet). */
extern "C" int  rsx_vulkan_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_vulkan_backend_present(void);
extern "C" int  rsx_vulkan_backend_pump_messages(void);
#  define rsx_backend_init    rsx_vulkan_backend_init
#  define rsx_backend_present rsx_vulkan_backend_present
#  define rsx_backend_pump    rsx_vulkan_backend_pump_messages
#  define RSX_BACKEND_NAME    "Vulkan"
#else
extern "C" int  rsx_null_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_null_backend_present(void);
extern "C" int  rsx_null_backend_pump_messages(void);
#  define rsx_backend_init    rsx_null_backend_init
#  define rsx_backend_present rsx_null_backend_present
#  define rsx_backend_pump    rsx_null_backend_pump_messages
#  define RSX_BACKEND_NAME    "null (headless software)"
#endif

/* ---------------------------------------------------------------------------
 * Configuration
 * -----------------------------------------------------------------------*/
/* The flat VM must span every region the PS3 memory map uses, not just the
 * game image: sys_ppu_thread_create puts thread stacks at 0xD0000000, so a
 * smaller arena makes every spawned thread's stack access out of bounds. */
#define VM_SIZE       0x100010000ull   /* the full 32-bit guest space + a 64K guard */
#define STACK_TOP     0x0FF00000u      /* main-thread stack, below the 0x10000000 segment */
#define WINDOW_WIDTH  1280
#define WINDOW_HEIGHT 720

/* ---------------------------------------------------------------------------
 * Frame clock
 * -----------------------------------------------------------------------*/
/* On real hardware the RSX raises a vblank interrupt about 60 times a second
 * and that is what drives the game's frame loop. With no RSX it is synthesized
 * here: a host thread calls cellGcmTickVBlank/TickFlip, which invoke the
 * handlers the guest registered, and drains the GCM FIFO. Without this the
 * title initialises, registers its handlers and then waits forever.
 *
 * The ticks are driven off real elapsed time rather than off how long present()
 * took. A hidden or occluded window makes present block hard, and pacing the
 * ticks behind it paces the whole game behind it. */
static volatile LONG g_frames_presented = 0;

/* Frames handed to the backend at a guest FLIP boundary -- one per frame the
 * guest actually finished. The presents made before the guest's first flip, so
 * a fresh window is not left blank through a long boot, carry no guest frame
 * and are deliberately not counted. */
extern "C" unsigned ppu_boot_frames_presented(void)
{
    return (unsigned)g_frames_presented;
}

/* Monotonic microseconds. GetTickCount64 has only 1 ms steps, too coarse to pace a
 * 16.683 ms vblank or to see a frame that came 3 ms late. */
static unsigned long long mono_us(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER c;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&c);
    return (unsigned long long)(c.QuadPart / freq.QuadPart) * 1000000ull +
           (unsigned long long)(c.QuadPart % freq.QuadPart) * 1000000ull / (unsigned long long)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000ull + (unsigned long long)ts.tv_nsec / 1000u;
#endif
}

/* RSX_PACE_LOG=<seconds>: frame pacing, which an average frame rate hides. Each line
 * has the time between presents (median, 95th and 99th percentile, worst), how many
 * were late against 60 Hz (> 20 ms) and against 30 Hz (> 37 ms), and the worst time
 * the present call itself blocked this thread, which also drains the FIFO. */
static void pace_note(unsigned long long t0, unsigned long long t1)
{
    enum { CAP = 4096 };
    static long secs = -1;
    static unsigned iv[CAP];
    static unsigned n, worst_present;
    static unsigned long long last, window_start;
    if (secs < 0) { const char* e = getenv("RSX_PACE_LOG"); secs = e ? atol(e) : 0; }
    if (!secs) return;
    if (last && n < CAP) iv[n++] = (unsigned)(t1 - last);
    last = t1;
    if (t1 - t0 > worst_present) worst_present = (unsigned)(t1 - t0);
    if (!window_start) window_start = t1;
    if (t1 - window_start < (unsigned long long)secs * 1000000ull || !n) return;
    std::sort(iv, iv + n);
    unsigned late60 = 0, late30 = 0;
    for (unsigned i = 0; i < n; i++) { late60 += iv[i] > 20000u; late30 += iv[i] > 37000u; }
    fprintf(stderr, "[pace] %.1f fps | p50 %.1f p95 %.1f p99 %.1f max %.1f ms | >20ms %u >37ms %u | present max %.1f ms\n",
            n * 1000000.0 / (double)(t1 - window_start), iv[n / 2] / 1000.0, iv[n * 95 / 100] / 1000.0,
            iv[n * 99 / 100] / 1000.0, iv[n - 1] / 1000.0, late60, late30, worst_present / 1000.0);
    n = 0; worst_present = 0; window_start = t1;
}

#ifdef __ANDROID__
extern "C" void hs_android_frame(int64_t target_ns, int64_t actual_ns);   /* hs_android.cpp */
extern "C" void hs_android_main_thread(void);                              /* hs_android.cpp */
extern "C" void hs_android_rsx_thread(void);                               /* hs_android.cpp */
#endif

static void present_guest_frame(void)
{
    const unsigned long long t0 = mono_us();
    rsx_backend_present();
    const unsigned long long t1 = mono_us();
    pace_note(t0, t1);
#ifdef __ANDROID__
    /* ADPF wants each frame's duration against the budget: present to present.
     * A 30 fps budget with headroom (the Resistance port's 28 ms); a gap over
     * 250 ms is a load or a pause, not a frame. */
    {
        static unsigned long long prev;
        static int64_t target_ns = -1;
        if (target_ns < 0) {
            const char* e = getenv("HS_ADPF_TARGET_MS");
            target_ns = (int64_t)((e && *e ? atof(e) : 28.0) * 1e6);
        }
        if (prev && t1 - prev < 250000ull) hs_android_frame(target_ns, (int64_t)(t1 - prev) * 1000);
        prev = t1;
    }
#endif
    /* This thread increments and guest threads read, so interlocked rather
     * than a volatile ++, which on arm64 is neither atomic nor a fence. */
    InterlockedIncrement(&g_frames_presented);
}

/* The frame clock sleeps on this between passes; an SPU storing the RSX `put` rings
 * it (g_gcm_put_doorbell) so the drain runs within microseconds of the move instead
 * of up to a pass later. Everything still runs on this thread. */
/* Weak: the r8 toolkit rings it from SPU stores of `put`; upstream v0.19 has
 * no doorbell, and then the clock just keeps its fixed cadence. */
#ifdef _WIN32
extern "C" void (*g_gcm_put_doorbell)(void) = nullptr;
static SRWLOCK            s_db_mtx = SRWLOCK_INIT;
static CONDITION_VARIABLE s_db_cv  = CONDITION_VARIABLE_INIT;
static int s_db_rung = 0;
static void put_doorbell(void)
{
    AcquireSRWLockExclusive(&s_db_mtx);
    s_db_rung = 1;
    WakeConditionVariable(&s_db_cv);
    ReleaseSRWLockExclusive(&s_db_mtx);
}
static void frame_clock_wait(int us)
{
    AcquireSRWLockExclusive(&s_db_mtx);
    if (!s_db_rung) {
        if (us >= 1000) {
            SleepConditionVariableSRW(&s_db_cv, &s_db_mtx, (DWORD)((us + 999) / 1000), 0);
        } else {
            /* Sub-ms FIFO poll on Windows: SleepConditionVariableSRW has 1 ms
             * granularity, so yield briefly when ringing has not arrived yet. */
            ReleaseSRWLockExclusive(&s_db_mtx);
            SwitchToThread();
            AcquireSRWLockExclusive(&s_db_mtx);
        }
    }
    s_db_rung = 0;
    ReleaseSRWLockExclusive(&s_db_mtx);
}
#else
extern "C" { __attribute__((weak)) void (*g_gcm_put_doorbell)(void) = nullptr; }
static pthread_mutex_t s_db_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  s_db_cv  = PTHREAD_COND_INITIALIZER;
static int s_db_rung = 0;
static void put_doorbell(void)
{
    pthread_mutex_lock(&s_db_mtx);
    s_db_rung = 1;
    pthread_cond_signal(&s_db_cv);
    pthread_mutex_unlock(&s_db_mtx);
}
static void frame_clock_wait(int us)
{
    pthread_mutex_lock(&s_db_mtx);
    if (!s_db_rung) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += (long)us * 1000;
        ts.tv_sec += ts.tv_nsec / 1000000000L;
        ts.tv_nsec %= 1000000000L;
        pthread_cond_timedwait(&s_db_cv, &s_db_mtx, &ts);
    }
    s_db_rung = 0;
    pthread_mutex_unlock(&s_db_mtx);
}
#endif

static DWORD WINAPI frame_clock(LPVOID)
{
#ifdef __ANDROID__
    hs_android_rsx_thread();   /* names the RSX FIFO's thread for profiles and placement */
#endif
    const char* title = getenv("PS3_TITLE");
    if (!title || !*title) title = "ps3recomp";

    int rsx_ok = (rsx_backend_init(WINDOW_WIDTH, WINDOW_HEIGHT, title) == 0);
    fprintf(stderr, "[rsx] %s backend init %s\n", RSX_BACKEND_NAME,
            rsx_ok ? "OK -- window open" : "FAILED");

    /* PS3_FRAMECLOCK_US: the sleep between passes. The title fences every render pass
     * on a label the drain writes, and it moves `put` from the PPU too, which rings no
     * doorbell, so this is added to each of those waits. A pass with nothing to do is
     * cheap. */
    int clock_us = 1000;
    { const char* e = getenv("PS3_FRAMECLOCK_US"); if (e && atoi(e) > 0) clock_us = atoi(e); }
    /* PS3_VBLANK_US: 59.94 Hz, as the console and a 60 Hz display. The whole 16 ms this
     * used to be is 62.5 Hz, which runs the title 4% fast and drifts against the display:
     * a repeated or dropped frame about every half second. */
    unsigned long long vblank_us = 16683;
    { const char* e = getenv("PS3_VBLANK_US"); if (e && atoi(e) > 0) vblank_us = (unsigned)atoi(e); }
    /* HS_GAME_SPEED=<50-100>: the whole game slower, in percent, by
     * stretching the vblank (from the Afro Samurai port). 100 is the
     * console's pace. PS3_VBLANK_US, when set, wins. */
    if (!getenv("PS3_VBLANK_US")) {
        const char* e = getenv("HS_GAME_SPEED");
        int pct = e && *e ? atoi(e) : 100;
        if (pct < 50) pct = 50;
        if (pct > 100) pct = 100;
        if (pct != 100) {
            vblank_us = vblank_us * 100ull / (unsigned)pct;
            fprintf(stderr, "[hs] game speed %d%% (vblank every %llu us)\n", pct, vblank_us);
        }
    }
    fprintf(stderr, "[rsx clock] FIFO poll %d us, vblank %llu us\n", clock_us, vblank_us);
    unsigned long long next_tick = mono_us(), last_pump = 0;
    /* The flip request count at the last present, and when: a flip already
     * presented through the pending flag must not be presented again when
     * its count is noticed (each guest frame used to go out twice: 55-60
     * presents a second for a 30 fps game, the second one after the drain
     * had moved on). */
    unsigned last_fc = 0;
    unsigned long long last_fc_present = 0;
    /* HS_PRESENT_TWICE=1: the old behaviour, for comparison. */
    int present_twice = 0;
    { const char* e = getenv("HS_PRESENT_TWICE"); present_twice = e && e[0] == '1'; }

    for (;;) {
        frame_clock_wait(clock_us);
        const unsigned long long now = mono_us();
        if (quit_signal_take()) ps3_host_quit("SIGINT/SIGTERM");

        int fired = 0;
        while ((long long)(now - next_tick) >= 0 && fired < 240) {
            cellGcmTickVBlank();
            cellGcmTickFlip();
            /* Present a pending flip BEFORE draining any further. The flip
             * fires at a get==put frame boundary on the guest thread, so the
             * batch held right now is exactly the completed frame; presenting
             * after the drain races the guest's next-frame writes and shows a
             * mixed one. */
            if (rsx_ok && cellGcm_take_flip_pending()) {
                present_guest_frame();
                if (!present_twice) { last_fc = cellGcm_flip_request_count(); last_fc_present = now; }
            }
            /* Drain the FIFO every tick. This is what writes the RSX sync-fence
             * labels the game's per-frame logic blocks on, so it has to keep
             * advancing at 60 Hz even while present() throttles. */
            if (rsx_ok) cellGcm_rsx_process_fifo();
            next_tick += vblank_us;
            fired++;
        }
        if (fired >= 240) next_tick = now;   /* fell too far behind -- resync */

        /* Drain at the outer cadence too, not only on the tick: titles fence every
         * render pass on a label the drain writes, and one wave of those at 16 ms
         * apiece paces the guest into single-figure frame rates. The real RSX writes
         * them in microseconds. */
        if (rsx_ok) {
            if (cellGcm_take_flip_pending()) {
                present_guest_frame();
                if (!present_twice) { last_fc = cellGcm_flip_request_count(); last_fc_present = now; }
            }
            cellGcm_rsx_process_fifo();

            /* Window events at most every 4 ms: a windowed pump is a dispatch_sync to
             * the main thread, and this loop runs far more often than that. */
            const int pump_due = now - last_pump >= 4000;
            if (pump_due) {
                last_pump = now;
                if (rsx_backend_pump() != 0) {
                    rsx_ok = 0;              /* window closed */
                    /* Quit the way the console's Quit Game does (and Cmd+Q
                     * already did): REQUEST_EXITGAME to the title's sysutil
                     * callbacks, then exit 0 after PS3_QUIT_GRACE_MS, never
                     * while a save is being written. Without it the guest
                     * kept running with no window, the process left behind
                     * until killed. */
                    ps3_host_quit("window closed");
                    continue;
                }
            }
            /* Present a flip the drain just reached. Before the first flip present
             * at the pump's cadence, so the window is not blank during boot.
             *
             * Also present when the flip request count moved (the v0.19 template
             * does the same): upstream's call-time cellGcmSetPrepareFlip counts
             * the flip without raising the pending flag, so with only the flag
             * this title flipped 600 times a second and nothing reached the
             * screen. At most one present per vblank, so the window paces. */
            const unsigned fc = cellGcm_flip_request_count();
            if (cellGcm_take_flip_pending()) {
                present_guest_frame();
                last_fc = fc; last_fc_present = now;
            } else if (fc != last_fc && now - last_fc_present >= vblank_us) {
                present_guest_frame();
                last_fc = fc; last_fc_present = now;
            } else if (pump_due && fc == 0)
                rsx_backend_present();
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * VFS root
 * -----------------------------------------------------------------------*/
/* Derive the directory holding PS3_GAME from the EBOOT path
 * <root>/PS3_GAME/USRDIR/EBOOT.elf -> <root>. $PS3_VFS_ROOT overrides. */
static char s_vfs_root[1024];

static void derive_vfs_root(const char* eboot)
{
    const char* env = getenv("PS3_VFS_ROOT");
    if (env && *env) { ppu_vfs_root = env; return; }

    strncpy(s_vfs_root, eboot, sizeof s_vfs_root - 1);
    for (char* p = s_vfs_root; *p; p++) if (*p == '\\') *p = '/';
    /* strip EBOOT.elf, USRDIR and PS3_GAME */
    for (int i = 0; i < 3; i++) { char* s = strrchr(s_vfs_root, '/'); if (s) *s = 0; }
    if (!s_vfs_root[0]) strcpy(s_vfs_root, ".");
    ppu_vfs_root = s_vfs_root;
}

/* ---------------------------------------------------------------------------
 * Guest VM
 * -----------------------------------------------------------------------*/
#ifdef _WIN32
/* Demand-paging for the flat VM: reserve the whole 4 GB guest space, which
 * costs no commit, and commit each 64 KB page on first access. Every 32-bit
 * guest offset is then valid, so a garbage guest pointer reads zero instead of
 * killing the process. Faults outside the arena fall through untouched. */
static LONG WINAPI vm_commit_veh(EXCEPTION_POINTERS* ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        ULONG_PTR fault = ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t base  = (uintptr_t)vm_base;
        if (vm_base && fault >= base && fault < base + VM_SIZE) {
            void* page = (void*)(fault & ~(uintptr_t)0xFFFF);
            if (VirtualAlloc(page, 0x10000, MEM_COMMIT, PAGE_READWRITE))
                return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

static bool alloc_guest_vm(void)
{
#ifdef _WIN32
    AddVectoredExceptionHandler(1, vm_commit_veh);
    vm_base = (uint8_t*)VirtualAlloc(NULL, VM_SIZE, MEM_RESERVE, PAGE_READWRITE);
    ppu_vm_size = 0;              /* the whole space is backed; no OOB guard needed */
#else
    /* No vectored exception handlers off Windows, so the arena is mapped up
     * front and lazily backed by the OS: only pages the title touches cost
     * anything. It stops below the 0xE0000000 mark, so ppu_vm_size arms the
     * loader's bounds check for what is left.
     *
     * mmap, not calloc: vm_commit() hands vm_base + addr to mprotect, which
     * takes page-aligned addresses only. glibc serves an allocation this big
     * from its own mmap chunk and returns a pointer 16 bytes past the page
     * start, so every commit failed with EINVAL and sys_memory_allocate
     * answered ENOMEM to every call. mmap's base is page-aligned and zeroed. */
    void* p = mmap(NULL, 0xE0000000u, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    vm_base = (p == MAP_FAILED) ? nullptr : (uint8_t*)p;
    ppu_vm_size = 0xE0000000u;
#endif
    return vm_base != nullptr;
}

#if !defined(_WIN32)
/* Ctrl+C in the terminal, or a plain kill: the first SIGINT/SIGTERM asks the
 * game to quit as Quit Game does (ps3_host_quit, from the vblank loop: a
 * signal handler may not print or start threads); a second one ends the
 * process at once. Before this, either signal killed it mid-frame, a save
 * being written included. */
static volatile sig_atomic_t s_quit_sig;
static void quit_signal(int sig)
{
    if (s_quit_sig) _exit(128 + sig);
    s_quit_sig = sig;
}
static int quit_signal_take(void)
{
    static int taken;
    if (!s_quit_sig || taken) return 0;
    taken = 1;
    return 1;
}
static void quit_signal_arm(void)
{
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_handler = quit_signal; sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}
#else
static int  quit_signal_take(void) { return 0; }
static void quit_signal_arm(void) {}
#endif

/* ---------------------------------------------------------------------------
 * Main
 * -----------------------------------------------------------------------*/
static void harness_guest_caller(uint32_t opd, uint64_t a0, uint64_t a1,
                                 uint64_t a2, uint64_t a3, uint64_t a4,
                                 uint64_t a5, uint64_t a6, uint64_t a7)
{
    ppu_guest_call(opd, a0, a1, a2, a3, a4, a5, a6, a7);
}

/* Portable env helpers: Windows has _putenv_s instead of POSIX setenv/unsetenv. */
static void hs_setenv(const char* name, const char* val, int overwrite)
{
#ifdef _WIN32
    if (!overwrite) {
        const char* cur = getenv(name);
        if (cur && *cur) return;
    }
    _putenv_s(name, val ? val : "");
#else
    setenv(name, val, overwrite);
#endif
}
static void hs_unsetenv(const char* name)
{
#ifdef _WIN32
    _putenv_s(name, "");
#else
    unsetenv(name);
#endif
}

/* Heavenly Sword's choices among the toolkit's env-gated behaviours. Set
 * before anything reads them; an explicit value in the environment still
 * wins. Only switches that make the emulation more faithful in general are on
 * from the start; anything title-shaped is added when a run shows the need,
 * with the reason beside it (see the Afro Samurai port's afro_defaults for
 * the ones that game needed: GCM pacing, SPURS chain waits, job context). */
static void hs_defaults(void)
{
    /* PS3_MMAPPER_TRACK    real map/unmap/free bookkeeping in the memory
     *     mapper, instead of a cursor that only moves forward. */
    hs_setenv("PS3_MMAPPER_TRACK", "1", 0);
    /* SPU_INTERP_UNLIFTED  SPU code with no lifted body (overlays, code
     *     loaded at run time) is interpreted rather than ending the job. */
    hs_setenv("SPU_INTERP_UNLIFTED", "1", 0);
    /* SAVEDATA_CBRESULT_STRICT  answer a save callback's ERR_NODATA the way
     *     the firmware does (ERROR_CBRESULT), so a first save gets created. */
    hs_setenv("SAVEDATA_CBRESULT_STRICT", "1", 0);
    /* GCM_ENGINE_3D_SUBCH  only subchannel-0 (NV4097) methods reach the draw
     *     engine's 3D register file; 2D blits on other subchannels cannot
     *     clobber its state. */
    hs_setenv("GCM_ENGINE_3D_SUBCH", "1", 0);
    /* SPURS_PM_STALL    when guest flips stop for this many seconds, dump
     *     every job-manager lane twice (spurs_policy.c). Costs nothing until
     *     the counter stalls; a freeze then leaves its state in the log. */
    hs_setenv("SPURS_PM_STALL", "8", 0);
#ifdef __ANDROID__
    /* The next five were measured on the tablet only (December 2026); on the
     * Mac and Windows they stay off until a run there says what they cost.
     *
     * PS3_PPU_RAWST_COH  the lifted raw stores (stvx, st*brx, dcbz, stvlx/
     *     stvrx) to a line an SPU has reserved lock and raise the
     *     lost-reservation event, as every vm_write* store already does. */
    hs_setenv("PS3_PPU_RAWST_COH", "1", 0);
    /* SPU_LLAR_BACKOFF   an SPU re-reading an unchanged line with GETLLAR
     *     (a poll) pauses after this many reads in a row instead of taking
     *     the lock-line machinery again at full speed. */
    hs_setenv("SPU_LLAR_BACKOFF", "64", 0);
    /* SPU_LLAR_PARK      a poll that outlasts the backoff's spin phase sleeps
     *     on the SPU's wait CV (woken by any write to the reserved line, at
     *     most 1 ms) instead of sched_yield, which returns at once while a
     *     core is idle and so kept every polling SPU thread on a core. */
    hs_setenv("SPU_LLAR_PARK", "1", 0);
    /* SPU_DMARING=1      each SPU keeps its last 32 transfers in its context
     *     (five stores per DMA), printed when a job-manager lane halts or the
     *     stall watchdog fires: a lane whose local store is found overwritten
     *     mid-job (Android, chapter 1) then names the transfer that did it. */
    hs_setenv("SPU_DMARING", "1", 0);
    /* SPU_SPIN_WATCH=0   the stuck-GETLLAR report reads two thread-locals per
     *     GETLLAR; in a dlopen'd library each is a __tlsdesc_dynamic call. */
    hs_setenv("SPU_SPIN_WATCH", "0", 0);
#endif
#ifdef _WIN32
    /* GCM_ENGINE_RUNS  the FIFO walker takes a run of methods at once instead
     *     of word by word. A battle loads about 30,000 vertex constant blocks
     *     a frame, half of the RSX thread's time one word at a time. Checked on
     *     Windows only so far. */
    hs_setenv("GCM_ENGINE_RUNS", "1", 0);
    /* VK_DRAW_BATCH_SLOTS  three batches in flight: a battle's frame takes
     *     two submissions, and with two slots its present waited ~6 ms for
     *     the GPU to finish the first. */
    hs_setenv("VK_DRAW_BATCH_SLOTS", "3", 0);
#endif
    /* PS3_LANG  the console language the title is told. The toolkit follows
     *     the host's UI language; this disc has English, French, German,
     *     Spanish and Italian only, and told Portuguese it showed German.
     *     English unless the environment says otherwise (PS3_LANG=fr...). */
    hs_setenv("PS3_LANG", "en", 0);
    /* PS3_MEM_TRUTH  sys_memory_get_user_memory_size answers the console's
     *     numbers (total 208 MB less containers, avail less the ELF's
     *     PT_LOAD footprint and the default pool's charges) instead of the
     *     historical 256/192 MB constants. This title sizes its heap from
     *     the total-avail gap: the constants made the gap read 64 MB, its
     *     heap came out 137 MB instead of the console's 180 MB, and the
     *     small-object arenas exhausted during the ch0 load (black screen
     *     after the prologue's first battle). */
    hs_setenv("PS3_MEM_TRUTH", "1", 0);
    /* PS3_ASPECT_HUD_AFTER  under PS3_ASPECT (ultrawide), the draws after the
     *     game's final composite into the display buffer (FP ac2a6b7cf0fa8b68,
     *     found with PS3RECOMP_ENG_HUDLOG in the fort battle, 2026-12-04) are
     *     its HUD and keep 16:9 in the middle. Read only when PS3_ASPECT asks
     *     for something wider. */
    hs_setenv("PS3_ASPECT_HUD_AFTER", "ac2a6b7cf0fa8b68", 0);
    /* PS3_RES_SCALE_SMALL=native  targets up to half the display (640x360)
     *     stay at the guest's size under PS3_RES_SCALE, their draws reading
     *     WPOS undivided. The exposure's luminance chain (64x64 down to the
     *     1x1 the PPU reads) stops halving at a scale that is not an integer:
     *     at 1.5 the fort battle read an exposure ~10x too dark (mean
     *     luminance 5-10 against 76-80 at 1 and 2). With it, 1.5 matches 1;
     *     2 and 3 unchanged (2026-12-07, sf15/sf2/sf3 probes). Read only when
     *     the scale is not 1. */
    hs_setenv("PS3_RES_SCALE_SMALL", "native", 0);
    /* PS3_RES_SCALE_BIG=fit  a target larger than the display (the title's
     *     2560x1440 scene, its own 2x2 supersample of 720p) is scaled only
     *     as far as the scaled display, not by the whole scale. At 3 the
     *     scene's GPU time per frame went from 24.3 to ~12 ms (fort battle,
     *     headless), the fullscreen picture unchanged in brightness; the
     *     shadow atlas, sampled with normalized coordinates, follows. The
     *     extra supersample above the display is what it gives up.
     *     (2026-12-07, bigexp/fitexp/fs3fit probes.) */
    hs_setenv("PS3_RES_SCALE_BIG", "fit", 0);
    /* PS3RECOMP_SPURS_WORKER_WAKE=1  a SPURS dispatch wakes the policy-module
     *     worker it filled, not the coordinator and all six workers, which
     *     then queued for the same lock (upstream fcfc3054). The main thread
     *     spins on the job manager's progress counters (func_00CAE0E8,
     *     ~2.8 ms a frame), so the hop is on its critical path: x3
     *     fullscreen fort 37.43 -> 40.26 fps and 35.50 -> 36.74 in reversed
     *     order, frames over 33 ms 132 -> 16 and 384 -> 170; New Game to
     *     chapter 1 with it held 58.7-59.4 flips/s, no job-manager stall
     *     (2026-12-07, engruns4/engruns5). */
    hs_setenv("PS3RECOMP_SPURS_WORKER_WAKE", "1", 0);
    /* GCM_WAITFLIP_PPU=2  cellGcmSetWaitFlip lets the PPU run one frame ahead
     *     (still at most one frame per vblank), as on the console, where the
     *     wait is a command for the RSX and not a stall of the PPU. Waiting
     *     for its own frame's present cost about 16 ms of each chapter 1
     *     frame; the title paces itself with its fence on the reference
     *     register. Menus and cinematics stay at its 30, the logos at 60. */
    hs_setenv("GCM_WAITFLIP_PPU", "2", 0);
    /* SPU_MFC_LOOKUP_CACHE=1  each SPU thread remembers its MFC engine
     *     instead of taking the shared registry lock and walking the engine
     *     list on every channel access. Havok's SPU tasks (about 12 a frame,
     *     six to nine at once) spent over half their time in that rwlock in
     *     chapter 1. */
    hs_setenv("SPU_MFC_LOOKUP_CACHE", "1", 0);
    /* Real worker QoS on macOS: clean same-save runs reached 58.54-59.63
     * rendered FPS without >50ms stalls (C1:55.37FPS). Override with 0 to
     * compare the original policy; no schedparam opt-out in the QoS path. */
    hs_setenv("PS3RECOMP_WORKER_QOS", "2", 0);
    /* Poll the command FIFO more promptly without changing the independent
     * 59.94Hz vblank. C6:59.47FPS over210s; 1000 restores the old idle wait. */
    hs_setenv("PS3_FRAMECLOCK_US", "100", 0);
    /* PS3RECOMP_RSX_PRESENT_THREAD=1  the present (the post filters, the copy
     *     to the drawable, and in a headless run the wait for the GPU) moves
     *     off the thread that walks the FIFO. That thread drained the RSX
     *     commands and presented each frame too: about 12.5 + 7 ms of every
     *     chapter 1 frame, 90% busy at 45 fps. With the present on its own
     *     thread the fight reaches 60 at its start and 47-52 at its heaviest,
     *     no frame dropped. */
    hs_setenv("PS3RECOMP_RSX_PRESENT_THREAD", "1", 0);
    /* SPU_FLOAT_RZ=1  lifted SPU code runs with the FPCR at round toward zero
     *     and flush to zero, the SPU's own single-precision mode, so the float
     *     helpers are the native NEON instructions instead of the exact
     *     software forms. The WWS jobs' hot loops (a spring solver: frsqest,
     *     fi, fma) and Havok's are float code: the chapter 1 fight went from
     *     47-52 to 51-56 fps at its heaviest, the picture unchanged. */
    hs_setenv("SPU_FLOAT_RZ", "1", 0);
    /* SPU_LOCKLINE_FUTEX=1  (Linux/Android; macOS ignores it) the lock-line
     *     lock spins on plain loads and parks on a futex instead of looping
     *     pthread_mutex_trylock and clock_gettime: on the tablet the SPU task
     *     threads' GETLLAR/PUTLLC loops spent half their time in that loop. */
    hs_setenv("SPU_LOCKLINE_FUTEX", "1", 0);
    /* PS3RECOMP_SPURS_READY_NOLOCK=1  cellSpursReadyCountStore stores the
     *     ready count under the lock-line lock only, as one atomic store on
     *     the console, instead of taking the SPURS instance and registry locks
     *     that the coordinator and the five policy-module workers hold all the
     *     time. The WWS job manager stores one for every batch it kicks: ~55
     *     calls a chapter 1 frame at 27 us each, 1.66 ms a frame.
     * PS3RECOMP_SPU_TASK_POOL=1  async SPU tasks (Havok's, ~12 a frame) run on
     *     reused host threads instead of a new detached thread each, created
     *     from the guest thread that starts them.
     * Together the chapter 1 fight holds 57-60 fps at its heaviest (51-56
     *     before); the ready-count store fell to 0.08 ms a frame and is called
     *     a twentieth as often, as the jobs it polls for finish sooner. */
    hs_setenv("PS3RECOMP_SPURS_READY_NOLOCK", "1", 0);
    hs_setenv("PS3RECOMP_SPU_TASK_POOL", "1", 0);
    /* PS3_ASPECT=auto (also unset)  fullscreen and borderless take the shape
     *     of the screen they fill: a MacBook's 3024x1964 panel (1.54:1) gets
     *     vert+ (the picture fills the height, the cameras see more above
     *     and below, the HUD stays 16:9 in the middle) instead of black bars
     *     above and below; an ultrawide gets hor+. A window and a headless
     *     run keep 16:9. Resolved here, before the Metal backend and
     *     aspect.cpp read it (2026-12-08, vplus2 probe at 3024:1964). */
    {
        const char* a = getenv("PS3_ASPECT");
        if (!a || !*a || !strcmp(a, "auto")) {
            const char* m = getenv("PS3_WINDOW_MODE");
            const char* hl = getenv("PS3RECOMP_METAL_HEADLESS");
            const bool whole = m && (!strcmp(m, "fullscreen") || !strcmp(m, "borderless") || !strcmp(m, "native"));
            const bool headless = hl && *hl && *hl != '0';
            unsigned w = 0, h = 0;
            if (whole && !headless && rsx_metal_screen_px(&w, &h)) {
                char b[32];
                snprintf(b, sizeof b, "%u:%u", w, h);
                hs_setenv("PS3_ASPECT", b, 1);
                fprintf(stderr, "[hs] PS3_ASPECT=auto: %s, the screen's shape\n", b);
            } else {
                hs_unsetenv("PS3_ASPECT");
            }
        }
    }
}

#ifdef __ANDROID__
/* SDLActivity enters libmain.so through SDL_main (C linkage). hs_android.cpp
 * makes the folders, the log and the environment tools/run.sh makes on the
 * Mac, and hands back the argv run.sh would pass. */
extern "C" int SDL_main(int argc, char** argv);
void hs_android_setup(int* argc, char*** argv);
#define main SDL_main
#elif defined(_WIN32)
void hs_windows_setup(int* argc, char*** argv);
#endif

int main(int argc, char** argv)
{
#ifdef __ANDROID__
    hs_android_setup(&argc, &argv);
#elif defined(_WIN32)
    hs_windows_setup(&argc, &argv);
#endif
    hs_defaults();
#ifdef __APPLE__
    /* A game, not background work: new threads inherit this. By default macOS lets a
     * thread that is not saturating a core drift to the efficiency cores and low clocks,
     * which here took one frame's RSX work from about 10 ms to about 24 ms, and the frame
     * from 60 fps to 30. PS3_QOS=0 leaves the default. */
    if (!getenv("PS3_QOS") || getenv("PS3_QOS")[0] != '0')
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    if (argc < 2) {
        printf("usage: %s <PPU ELF>\n", argv[0]);
        return 2;
    }

#ifdef _WIN32
#pragma comment(lib, "winmm.lib")
    /* 1 ms timer resolution. The default granularity is about 15.6 ms, which
     * inflates every shorter wait the title makes and throttles the whole
     * thing. POSIX timers are already fine-grained. */
    timeBeginPeriod(1);
    setvbuf(stdout, NULL, _IONBF, 0);   /* unbuffered: do not lose prints on a kill */
#endif

    printf("=== ps3recomp game runner ===\n");

    if (!alloc_guest_vm()) {
        fprintf(stderr, "ERROR: could not allocate the guest address space\n");
        return 1;
    }

    uint32_t entry = ppu_load_elf(argv[1]);
    if (!entry) {
        fprintf(stderr, "ERROR: could not load %s\n", argv[1]);
        return 1;
    }

    hs_apply_aspect();    /* aspect.cpp: PS3_ASPECT, the on-screen tests' 16:9 */

    derive_vfs_root(argv[1]);
    printf("[boot] VFS root: %s\n", ppu_vfs_root);

    /* Tell cellGame who we are before the guest can ask. Two candidates: the
     * disc's own copy under the mounted image, then the one staged beside the
     * ELF. A title that builds "/dev_hdd0/game/<id>..." paths from the id it
     * reads back out of cellGameBootCheck goes looking for a directory that
     * can never be there when that id is the placeholder. */
    {
        static const char* const cand[] = { "/PS3_GAME/PARAM.SFO", "/game/PARAM.SFO" };
        char sfo[1024];
        for (unsigned i = 0; i < sizeof cand / sizeof cand[0]; i++) {
            snprintf(sfo, sizeof sfo, "%s%s", ppu_vfs_root, cand[i]);
            FILE* f = fopen(sfo, "rb");
            if (!f) continue;
            fclose(f);
            cellGame_init_from_paramsfo(sfo);
            break;
        }
    }

    ppu_recomp_register();   /* lifted function table -> address map */
    ps3_load_prx_modules();  /* this game's lifted system PRX, if it has any */
    ppu_hle_init();          /* firmware import NID -> HLE handlers */
    ppu_sysprx_register();   /* boot-critical CRT */
    ppu_fs_register();       /* cellFs over the game directory */
    lv2_init_syscalls();     /* the lv2 syscall table */
    quit_signal_arm();       /* SIGINT/SIGTERM: quit like Quit Game */

    /* Install the guest-callback hook, then start the frame clock. It no-ops
     * until the title registers its vblank and flip handlers during init. */
    g_ps3_guest_caller = harness_guest_caller;
    if (!getenv("GCM_PUT_DOORBELL") || getenv("GCM_PUT_DOORBELL")[0] != '0')
        g_gcm_put_doorbell = put_doorbell;
    CreateThread(NULL, 4u * 1024 * 1024, frame_clock, NULL, 0, NULL);

    printf("\n[boot] dispatching entry OPD 0x%08X (stack top 0x%08X)\n\n",
           entry, STACK_TOP);

    int rc;
#if defined(__APPLE__)
    /* The Metal backend pumps the window's events with dispatch_sync onto the
     * main queue. With the guest on the main thread nothing ever services
     * that queue, so the frame clock blocks in its first event pump, the FIFO
     * never drains, and the guest spins for ever waiting for get to reach its
     * put (the first boot died exactly there: "GCM control spin", get stuck
     * at 0). The guest runs on its own thread instead (256 MB host stack,
     * like every other guest thread) and the main thread turns the run loop.
     * Same fix as the Deadpool, Resistance 2 and inFAMOUS 2 ports. */
    {
        struct boot_args { uint32_t entry; uint32_t stack_top; int rc; volatile int done; };
        static boot_args ba;
        ba.entry = entry; ba.stack_top = STACK_TOP; ba.rc = 0; ba.done = 0;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 256u * 1024u * 1024u);
        pthread_t th;
        auto body = [](void* a) -> void* {
            ps3_host_worker_qos();
            boot_args* b = (boot_args*)a;
            b->rc = ppu_run(b->entry, b->stack_top);
            __atomic_store_n(&b->done, 1, __ATOMIC_RELEASE);
            CFRunLoopStop(CFRunLoopGetMain());
            return nullptr;
        };
        if (pthread_create(&th, &attr, body, &ba) != 0) {
            fprintf(stderr, "[boot] could not start the guest thread\n");
            return 1;
        }
        pthread_attr_destroy(&attr);
        while (!__atomic_load_n(&ba.done, __ATOMIC_ACQUIRE))
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        pthread_join(th, nullptr);
        rc = ba.rc;
    }
#elif defined(__ANDROID__)
    /* SDL_main runs on a Java thread with a small stack; lifted code recurses
     * on the host stack as deep as the guest does. Its own thread, with the
     * 256 MB every other guest thread gets (mapped, committed as used). */
    {
        struct boot_args { uint32_t entry; uint32_t stack_top; int rc; };
        static boot_args ba;
        ba.entry = entry; ba.stack_top = STACK_TOP; ba.rc = 0;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 256u * 1024u * 1024u);
        pthread_t th;
        auto body = [](void* a) -> void* {
            boot_args* b = (boot_args*)a;
            /* The guest's main thread: the frame's critical path (ADPF, and
             * kept on the faster cores: hs_android.cpp). */
            hs_android_main_thread();
            ps3_host_worker_qos();
            b->rc = ppu_run(b->entry, b->stack_top);
            return nullptr;
        };
        if (pthread_create(&th, &attr, body, &ba) != 0) {
            fprintf(stderr, "[boot] could not start the guest thread\n");
            return 1;
        }
        pthread_attr_destroy(&attr);
        pthread_join(th, nullptr);
        rc = ba.rc;
    }
#elif defined(_WIN32)
    /* Windows defaults to a 1 MB main-thread stack; lifted PPU code recurses
     * on the host stack as deep as the guest does. Reserve 256 MB (committed
     * lazily as touched), matching macOS and Android. */
    {
        struct boot_args { uint32_t entry; uint32_t stack_top; int rc; };
        static boot_args ba;
        ba.entry = entry; ba.stack_top = STACK_TOP; ba.rc = 0;
        auto body = [](LPVOID a) -> DWORD {
            boot_args* b = (boot_args*)a;
            ps3_sampler_start();   /* PS3_SAMPLE: sample the guest main thread */
            b->rc = ppu_run(b->entry, b->stack_top);
            return 0;
        };
        HANDLE th = CreateThread(NULL, 256u * 1024u * 1024u, body, &ba,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
        if (!th) {
            fprintf(stderr, "[boot] could not start the guest thread (err %lu)\n", GetLastError());
            return 1;
        }
        WaitForSingleObject(th, INFINITE);
        CloseHandle(th);
        rc = ba.rc;
    }
#else
    rc = ppu_run(entry, STACK_TOP);
#endif
    printf("\n[boot] ppu_run returned %d (entry function unwound)\n", rc);

    /* A title that called sys_process_exit never reaches this line: that path
     * ends in the host exit(). Getting here means the entry function returned
     * instead, so hand back the status the guest published if it published
     * one. Returning a hardcoded 0 would report success for a run that never
     * got anywhere. */
    return g_sys_process_exit_called ? (int)g_sys_process_exit_code : 0;
}
