/*
 * PS3_ASPECT=21:9|32:9|16:10|4:3|<w>:<h>|<w>x<h>|<ratio>: Heavenly Sword's
 * cameras built for another shape of screen. Wider than 16:9 is hor+ (the
 * vertical field of view kept, the horizontal one wider); narrower is vert+
 * (the horizontal one kept, the vertical one taller: a MacBook's 16:10 or
 * 3024x1964 panel filled without bars above and below). The toolkit's Metal
 * backend renders every target that much wider or taller (anamorphic) and
 * presents that image; this is the game's half. Unset, 16:9 or anything out
 * of range (8:9 to 64:9) leaves the game alone.
 *
 * Found 2026-12-04 (static reading of the EBOOT and the lift):
 *  - The rendered view's projection takes its aspect from the current render
 *    target: func_00732378 divides the target's width by its height
 *    (fdivs at 0x0073241C) and stores the result at ctx+0xD0, from which the
 *    projection (0x00711108 -> 0x00A426E0, a vertical fov through tanf), the
 *    culling frustum (0x007321F4 -> 0x00A5B168) and a few shader constants
 *    are built. That value is computed, not data, so a lift hook
 *    (tools/hs_aspect_hook.py) passes it through hs_aspect_camera().
 *  - The on-screen tests (is a point inside the view, world to screen) do
 *    their own "x * 16.0 / 9.0 * y" with a 16.0 each reads from its own TOC
 *    slot at run time; hs_apply_aspect() writes 9 * aspect into those slots,
 *    and the aspect itself into the one place it is folded (0x00F372F0).
 *    The three camera-framing slots (0x00EED22C, 0x00EEDB1C, 0x00EEF924)
 *    stay at 16.0, so the framing is the 16:9 one with more at the sides;
 *    the 9.0 at 0x00EEFAE8 and the 9/16 at 0x00EEFDB4 (authored horizontal
 *    fov to vertical) are left alone too.
 * Every slot is checked against this EBOOT's bytes before any is written.
 *
 * Vert+ (2026-12-08): the aspect at ctx+0xD0 alone would squeeze the 16:9
 * view's width into the narrower screen, so the projection (0x00A426E0) and
 * the frustum (0x00A5948C) also get the tangent of their vertical half-angle
 * divided by k (hs_aspect_tan, lift hooks after each one's tanf): the same
 * horizontal extent as 16:9, 1/k times the vertical. Only for the main
 * view's aspect, so other projections keep theirs. The on-screen tests'
 * slots stay 16:9: they bound the width, which vert+ keeps.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" uint8_t* vm_base;

static double s_aspect = 0.0;   /* the wide aspect asked for; 0 = 16:9 */
static double s_k = 1.0;        /* s_aspect / (16/9) */

static void aspect_parse(void)
{
    static int done;
    if (done) return;
    done = 1;
    const char* e = getenv("PS3_ASPECT");
    if (!e || !*e) return;
    double a = 0.0;
    unsigned w = 0, h = 0;
    if (sscanf(e, "%u:%u", &w, &h) == 2 && w && h) a = (double)w / (double)h;
    else if (sscanf(e, "%ux%u", &w, &h) == 2 && w && h) a = (double)w / (double)h;
    else { char* end = nullptr; a = strtod(e, &end); if (!end || *end) a = 0.0; }
    const double k = a / (16.0 / 9.0);
    if (!(k >= 0.5 && k <= 4.0) || std::fabs(k - 1.0) <= 0.001) return;   /* 16:9 or nonsense: the backend says which */
    s_aspect = a;
    s_k = k;
}

/* The lift hook in func_00732378: the render target's width / height, widened
 * (vert+: narrowed) when it is the 16:9 of the main view (other viewports keep
 * theirs). */
extern "C" double hs_aspect_camera(double a)
{
    aspect_parse();
    if (s_k == 1.0 || std::fabs(a - 16.0 / 9.0) > 1e-3) return a;
    return (double)(float)(a * s_k);
}

/* The lift hooks after the projection's and the frustum's tanf: vert+ only, and
 * only for the aspect hs_aspect_camera gave the main view; t is the tangent of
 * the vertical half-angle, a the aspect it is built with. */
extern "C" double hs_aspect_tan(double t, double a)
{
    aspect_parse();
    if (!(s_k < 1.0)) return t;
    static const float main_a = (float)((double)(float)(16.0 / 9.0) * s_k);
    if (std::fabs(a - (double)main_a) > 1e-3) return t;
    return (double)(float)(t / s_k);
}

static uint32_t rd32(uint32_t ea)
{
    const uint8_t* p = vm_base + ea;
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void wr32(uint32_t ea, uint32_t v)
{
    uint8_t* p = vm_base + ea;
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* After the EBOOT is loaded, before the game runs. */
extern "C" void hs_apply_aspect(void)
{
    aspect_parse();
    if (s_k == 1.0 || !vm_base) return;
    if (s_k < 1.0) {
        fprintf(stderr, "[patch] PS3_ASPECT: cameras at %.4f (vert+, %.4fx as tall)\n", s_aspect, 1.0 / s_k);
        return;
    }
    struct Slot { uint32_t ea, expect; float value; };
    const float nine_a = (float)(9.0 * s_aspect);
    const Slot slots[] = {
        { 0x00EECA5Cu, 0x41800000u, nine_a },          /* 0x00711DAC: inside the view */
        { 0x00EEFB20u, 0x41800000u, nine_a },          /* camera module: on screen */
        { 0x00EEFD28u, 0x41800000u, nine_a },          /* camera module: on screen */
        { 0x00F34750u, 0x41800000u, nine_a },          /* 0x008F5AE8: on screen */
        { 0x00F37BCCu, 0x41800000u, nine_a },          /* 0x00972FF8: on screen */
        { 0x00F372F0u, 0x3FE38E39u, (float)s_aspect }, /* 0x00958F38: 16/9 folded */
    };
    for (const Slot& s : slots) {
        if (rd32(s.ea) != s.expect) {
            fprintf(stderr, "[patch] PS3_ASPECT: 0x%08X holds 0x%08X, not 0x%08X: not the EBOOT "
                            "this was made for; the on-screen tests keep 16:9\n", s.ea, rd32(s.ea), s.expect);
            return;
        }
    }
    for (const Slot& s : slots) wr32(s.ea, f2u(s.value));
    fprintf(stderr, "[patch] PS3_ASPECT: cameras at %.4f (hor+, %.4fx as wide)\n", s_aspect, s_k);
}
