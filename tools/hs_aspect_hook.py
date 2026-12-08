"""PS3_ASPECT lift hooks: the main view's aspect and field of view (port/aspect.cpp).

func_00732378 divides the render target's width by its height and stores the
result at ctx+0xD0, where the projection, the culling frustum and a few shader
constants take it from. The first hook passes that quotient through
hs_aspect_camera(), which returns it unchanged unless PS3_ASPECT asks for
another shape (hor+ wider, vert+ narrower than 16:9).

Vert+ also needs a taller view: the projection (func_00A426E0) and the
culling frustum (func_00A5948C) each take tanf of the camera's vertical fov
(func_00B2B0C8); the other two hooks pass that tangent through
hs_aspect_tan() with the aspect each was given, which divides it by k for
the main view's vert+ aspect and leaves everything else alone. Both, so what
is drawn and what is culled stay the same view.

A stage for the toolkit's tools/lift_hooks.py: pinned to the lifted bodies,
verified to round-trip, applied after every PPU lift by tools/rebuild.sh.
Compiled out with -DHS_NO_ASPECT_HOOK.
"""
import os
import sys
from pathlib import Path

NAME = 'hs_aspect'
INCLUDE = ('extern "C" double hs_aspect_camera(double a);   /* tools/hs_aspect_hook.py */\n'
           'extern "C" double hs_aspect_tan(double t, double a);   /* tools/hs_aspect_hook.py */\n')
PINS = {
    'func_00732378': {
        'sha256': 'fb55100c452b25bf56eb074ef54c8ce3ef8a1944ba3eeb3836b7d2db4595c685',
        'file': 'ppu_recomp_015.cpp',
    },
    'func_00A426E0': {   # the projection
        'sha256': 'd283daee379d8f4b357b73a08cc896e782e1a7f0da6b030c5040832436506f78',
        'file': 'ppu_recomp_022.cpp',
    },
    'func_00A5948C': {   # the culling frustum's corners
        'sha256': '0f1a947326a6ec51a7aff61a7fc3b300c4ee89f48cccaa3e0b701151c06b0691',
        'file': 'ppu_recomp_022.cpp',
    },
}
DEPENDENCIES = {}

# 0x0073241C fdivs f0,f13,f0 (width / height), then 0x00732420 stfs f0,0xD0(r10).
SEAM = ('        ctx->fpr[0] = ppu_fp_single(ppu_fdiv(ctx->fpr[13], ctx->fpr[0]));\n'
        '        { float ftmp = (float)ctx->fpr[0]; uint32_t tmp; memcpy(&tmp, &ftmp, 4); '
        'vm_write32(ctx->gpr[10] + 0xD0, tmp); }\n')
HOOK = ('#if !defined(HS_NO_ASPECT_HOOK)\n'
        '        ctx->fpr[0] = hs_aspect_camera(ctx->fpr[0]);   /* PS3_ASPECT: hor+ */\n'
        '#endif\n')


# 0x00A42714 bl tanf, the aspect in f29 (from f2): f1 = tan(fov * c).
PROJ_TAN = '        ctx->lr = 0x00A42718; func_00B2B0C8(ctx); DRAIN_TRAMPOLINE(ctx);\n'
PROJ_HOOK = ('#if !defined(HS_NO_ASPECT_HOOK)\n'
             '        ctx->fpr[1] = hs_aspect_tan(ctx->fpr[1], ctx->fpr[29]);   /* PS3_ASPECT: vert+ */\n'
             '#endif\n')
# 0x00A594E4 bl tanf, the frustum (r28) holding its aspect at +0x4: f1 = tan(fov * c).
FRUS_TAN = '        ctx->lr = 0x00A594E8; func_00B2B0C8(ctx); DRAIN_TRAMPOLINE(ctx);\n'
FRUS_HOOK = ('#if !defined(HS_NO_ASPECT_HOOK)\n'
             '        { uint32_t tmp = vm_read32(ctx->gpr[28] + 0x4); float ftmp; memcpy(&ftmp, &tmp, 4);\n'
             '          ctx->fpr[1] = hs_aspect_tan(ctx->fpr[1], ftmp); }   /* PS3_ASPECT: vert+ */\n'
             '#endif\n')


def _patches(name):
    if name == 'func_00A426E0':
        return [(PROJ_TAN, PROJ_TAN + PROJ_HOOK)]
    if name == 'func_00A5948C':
        return [(FRUS_TAN, FRUS_TAN + FRUS_HOOK)]
    first, second = SEAM.split('\n', 1)
    return [(SEAM, first + '\n' + HOOK + second)]


def _lift_hooks():
    root = os.environ.get('PS3RECOMP_DIR') or Path(__file__).resolve().parents[2] / 'ps3recomp-hs'
    toolkit = Path(root) / 'tools'
    if str(toolkit) not in sys.path:
        sys.path.insert(0, str(toolkit))
    import lift_hooks
    return lift_hooks


def instrument_body(body, name):
    return _lift_hooks().apply_patches(body, _patches(name), f'{NAME} {name}')


def strip_body(body, name):
    return _lift_hooks().remove_patches(body, _patches(name))


def instrument_source(source):
    return _lift_hooks().instrument_source(source, sys.modules[__name__])
