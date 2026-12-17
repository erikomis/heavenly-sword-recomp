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
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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
