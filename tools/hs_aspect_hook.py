"""PS3_ASPECT lift hook: the main view's aspect, widened (port/aspect.cpp).

func_00732378 divides the render target's width by its height and stores the
result at ctx+0xD0, where the projection, the culling frustum and a few shader
constants take it from. The hook passes that quotient through
hs_aspect_camera(), which returns it unchanged unless PS3_ASPECT asks for a
wider picture. A stage for the toolkit's tools/lift_hooks.py: pinned to the
lifted body, verified to round-trip, applied after every PPU lift by
tools/rebuild.sh. Compiled out with -DHS_NO_ASPECT_HOOK.
"""
import os
import sys
from pathlib import Path

NAME = 'hs_aspect'
INCLUDE = 'extern "C" double hs_aspect_camera(double a);   /* tools/hs_aspect_hook.py */\n'
PINS = {
    'func_00732378': {
        'sha256': 'fb55100c452b25bf56eb074ef54c8ce3ef8a1944ba3eeb3836b7d2db4595c685',
        'file': 'ppu_recomp_015.cpp',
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


def _patches():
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
    return _lift_hooks().apply_patches(body, _patches(), f'{NAME} {name}')


def strip_body(body, name):
    return _lift_hooks().remove_patches(body, _patches())


def instrument_source(source):
    return _lift_hooks().instrument_source(source, sys.modules[__name__])
