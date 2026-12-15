"""Where things are in the repository, for the tools taken from upstream (kirides/sacred-bild), which find everything here:
upstream keeps its code in src/core, src/bild and src/gear; this fork keeps SacredBild and the shared code in src/ and Sacred
Gear in gear/ (upstream's src/gear, folder for folder).

    import paths
    paths.GEAR_ENGINE      # folder with gear_addr.h and the generated .inc files
    paths.rel(paths.X)     # the same as a repository-relative path with forward slashes (for messages)
"""
import os

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TOOLS)
DATA = os.path.join(TOOLS, 'data')

# The three code roots: the code both DLLs link (sacred_core), ddraw.dll, SacredGear.dll.
CORE = os.path.join(ROOT, 'src')
BILD = os.path.join(ROOT, 'src')
GEAR = os.path.join(ROOT, 'gear')

# SacredBild
BILD_ENGINE = os.path.join(BILD, 'game')            # sacred_addr.h, sacred_sigs.inc, gameserver_sigs.inc
SACRED_ADDR = os.path.join(BILD_ENGINE, 'sacred_addr.h')
SACRED_SIGS = os.path.join(BILD_ENGINE, 'sacred_sigs.inc')
GAMESERVER_SIGS = os.path.join(BILD_ENGINE, 'gameserver_sigs.inc')
RESOLUTION_SITES = os.path.join(BILD_ENGINE, 'resolution_sites.inc')

# Sacred Gear
GEAR_ENGINE = os.path.join(GEAR, 'engine')          # gear_addr.h and the generated .inc files
GEAR_ADDR = os.path.join(GEAR_ENGINE, 'gear_addr.h')
GEAR_SIGS = os.path.join(GEAR_ENGINE, 'gear_sigs.inc')
GEAR_SITES = os.path.join(GEAR_ENGINE, 'gear_sites.inc')
GEAR_DROPS = os.path.join(GEAR_ENGINE, 'gear_drops.inc')
GEAR_PFX = os.path.join(GEAR_ENGINE, 'gear_pfx.inc')
GEAR_LUA = os.path.join(GEAR, 'lua')                # kernel.lua and the libraries embedded in the DLL
KERNEL = os.path.join(GEAR_LUA, 'kernel.lua')
LUA_HOST = os.path.join(GEAR, 'lua_host.cpp')
GEAR_META = os.path.join(GEAR, 'meta')
GEAR_MDK_SRC = os.path.join(GEAR, 'mdk')
GEAR_EXAMPLES = os.path.join(GEAR, 'examples')
GEAR_MDK_OUT = os.path.join(ROOT, 'out', 'mdk', 'sacred-gear-mdk')   # generated, not committed

# Documentation
DOCS = os.path.join(ROOT, 'docs')
GEAR_API_MD = os.path.join(DOCS, 'GearApi.md')
GEAR_API_HEAD = os.path.join(DOCS, 'GearApi.head.md')
GEAR_MD = os.path.join(DOCS, 'Gear.md')
GEAR_PFX_TYPES_MD = os.path.join(DOCS, 'GearPfxTypes.md')


def rel(path):
    return os.path.relpath(path, ROOT).replace(os.sep, '/')


def kernel_sources():
    """The kernel's parts in the order they are joined (gear/lua/kernel.parts)."""
    with open(os.path.join(GEAR_LUA, 'kernel.parts'), encoding='utf-8') as f:
        names = [l.strip() for l in f if l.strip() and not l.startswith('#')]
    return [os.path.join(GEAR_LUA, n) for n in names]


def host_sources():
    """The C++ files that register natives for the kernel: lua_host.cpp and every *_lua.cpp under Gear."""
    out = [LUA_HOST]
    for base, _, files in os.walk(GEAR):
        out += [os.path.join(base, f) for f in sorted(files) if f.endswith('_lua.cpp')]
    return out
