# Verifies that every Detours hook declares as many stack arguments as the target pops (ret N), in the English build
# and, for targets with a signature (tools/data/addresses.json), in the German one if it is there (SACRED_DE).
# A mismatch corrupts the stack on the first call. Keep this table in sync with src/game/*.cpp.
import sys, bisect, json, os, re
sys.path.insert(0, 'tools')
from eng import *
from funcs import _A
import sigs
from gen_sigs import SACRED_DE

# address: (name, stack argument count excluding `this`[, end of the function where the function table has no next
# entry close enough: unlisted handler funclets follow, and a linear sweep runs into inline switch tables])
HOOKS = {
    0x00645260: ('dxDriver7::init', 3),
    0x006E81C0: ('cUI_Popup::setOwner', 1),
    0x00645E40: ('dxDriver7::flip', 0),
    0x00646150: ('dxDriver7::lockBack', 1),
    0x006468A0: ('dxDriver7::drawLoadingScreen', 2),
    0x00632140: ('cWorldView0::render', 1),
    0x00758ED0: ('cUI_Manager::render', 1),
    0x00644130: ('cDxDevices::findMode', 4),
    0x0066E280: ('getClientCursorPos (cdecl)', 0),
    0x00655450: ('cMouse::renderCursor', 2),
    0x004B1450: ('renderSavePortrait', 4),
    0x006A0EA0: ('playVideo', 5),
    0x006A0D80: ('openMovieStream (cdecl)', 0),
    0x00648660: ('dxDriver7::startCapture', 1),
    0x00811440: ('bringToFront', 2),
    # text_edit.cpp: hooks, and the call-site redirect target (the replacement takes the font id)
    0x00737AC0: ('cUI_EditControl::receiveEvent', 1),
    0x007382F0: ('cUI_EditControl::render', 1),
    0x00649CB0: ('cFontManager::get (called)', 1),
    # lobby_select.cpp: hooks, and the call-site redirect target (the replacement takes no stack arguments)
    0x007D8560: ('cNet::openScreen', 1),
    0x007EDEA0: ('cNet::loadSettings', 0),
    0x0081E400: ('cOptions::lobbyPort (called)', 0),
    0x0060E350: ('cEngine::renderThreadRun (fastcall)', 0),
    0x0060A9F0: ('frameLimiter (cdecl)', 0),
    0x0075EF40: ('menuWater::update', 1),
    0x00635FE0: ('layerRecordCache', 1),
    0x00635E50: ('recordCache', 1),
    0x00640410: ('recordMapFind (called)', 1),
    0x0063D910: ('recordMapErase (called)', 1),
    0x0065E7A0: ('cTextureManager::init', 1),
    0x0080E680: ('cTextTable::load', 1),
    0x00676200: ('cMSS::cMSS', 3),
    0x0062AE90: ('cWorldView::renderTileRow', 3),
    0x006328C0: ('cWorldView::initRowWalk', 2),
    0x0062D3C0: ('cWorldView::drawTileLayers', 1),
    0x00629340: ('cQuadBatcher::flush', 1),
    # ground_mesh.cpp
    0x00629180: ('cQuadBatcher::add', 2),
    0x006292C0: ('cQuadBatcher::setTexture', 2),
    0x00643430: ('renderFlags::set (called)', 2),
    0x00643110: ('renderFlags::instance (cdecl, called)', 0),
    0x00417E70: ('worldState::instance (cdecl, called)', 0),
    0x0065ED90: ('cTextureManager::get (called)', 2),
    0x0062DD00: ('cWorldView::drawWaterTiles (called)', 1),
    # world_passes.cpp ([Debug] D3DStats)
    0x0062E410: ('cWorldView::drawObjects', 1),
    0x0062FF60: ('cWorldView::drawObjects2', 1),
    0x0044A9D0: ('cObject3D::drawModel', 5),
    # item_sparkles.cpp
    0x00408B70: ('cGranny::drawSparkles', 5),
    0x006172C0: ('cEngine::worldMouse', 2),
    0x00623940: ('pixelsToWorld (cdecl)', 0),
    0x00623B60: ('worldToPixels (cdecl)', 0),
    # call-site redirect target: replacement takes the same (x, y) as cUI_Manager::isCursorOverUi
    0x0075AA90: ('cUI_Manager::isCursorOverUi', 2),
    # call-site redirect targets (ui_canvas.cpp): replacements take no stack arguments
    0x00655850: ('cMouse::getX', 0),
    0x00655860: ('cMouse::getY', 0),
    0x00654F60: ('cMouse::instance', 0),
    0x00655810: ('cMouse::getCursorPos', 2),
    # ui_anchor.cpp: hooks
    0x00759AF0: ('cUI_Manager::createGameWindows', 0),
    0x0075B4F0: ('cUI_Manager::showHelp', 2),
    0x006E6EA0: ('cUI_Popup::setText', 3),
    0x006E6FB0: ('cUI_Popup::setTextId', 3),
    0x006E7AF0: ('cUI_Popup::layout (fastcall)', 0),
    0x005DC430: ('cInventoryEntry::render', 2),
    0x00727B30: ('cUI_Window2::layoutChildren (called, fastcall)', 0),
    # ui_anchor.cpp: vtable slots of the anchored windows and popups (receiveEvent 1, render 1, isInside 2,
    # show 1, render2 3 arguments)
    **{a: (f'{n} +0x10 receiveEvent', 1) for n, a in (
        ('taskbar', 0x006E1BC0), ('inventory', 0x006C61C0), ('equipment', 0x006B6690), ('blacksmith', 0x006A4380),
        ('merchant', 0x006DBF50), ('minimap', 0x006D6C70), ('stats', 0x006A6110), ('console', 0x006ADF90),
        ('master', 0x006D1300), ('chest', 0x006ACFC0), ('netPortraits', 0x006D87B0), ('cube', 0x006E8BF0),
        ('trade', 0x006EA380), ('popup', 0x006E74E0))},
    0x006ADF90: ('console +0x10 receiveEvent', 1, 0x006AE46E),
    **{a: (f'{n} +0x14 render', 1) for n, a in (
        ('taskbar', 0x006E3D10), ('inventory', 0x006C63C0), ('equipment', 0x006B7700), ('cUI_Window2', 0x007277B0),
        ('minimap', 0x006D70F0), ('console', 0x006ADE60), ('master', 0x006D1180),
        ('chest', 0x006ACC00), ('netPortraits', 0x006D9020), ('cube', 0x006E8C00), ('trade', 0x006EAAE0),
        ('popup', 0x006E76C0))},
    0x006A9F20: ('stats +0x14 render', 1, 0x006AC2D1),
    **{a: (f'{n} +0x1c isInside', 2) for n, a in (('taskbar', 0x006DFD60), ('cUI_Control2', 0x00732420))},
    **{a: (f'{n} +0x24 show', 1) for n, a in (
        ('cUI_Window2', 0x00726E90), ('inventory', 0x006C5A50), ('blacksmith', 0x006A41F0), ('merchant', 0x006DBB70),
        ('stats', 0x006A5FA0), ('master', 0x006D1360), ('chest', 0x006ACD80), ('cube', 0x006E8BE0),
        ('trade', 0x006E98D0))},
    **{a: (f'{n} +0x44 render2', 3) for n, a in (
        ('blacksmith', 0x006A33A0), ('merchant', 0x006DBAC0), ('netPortraits', 0x006D8D70))},
    # aim_assist.cpp, ui_nav.cpp: the world pick (hooked) and what the controller calls
    0x00626C50: ('worldPick', 4),
    0x005FE000: ('cObjectManager::getData (called)', 1),
    0x00603E30: ('cObjectManager::hero (called)', 0),
    0x00548F60: ('cCreature::isEnemy (called)', 1),
    0x0084A961: ('rtDynamicCast (called, cdecl)', 0),
    # options_screen.cpp: the options window's vtable slots (render is cUI_Window2's) and the control functions
    0x00717040: ('cUI_Options +0x24 show', 1, 0x0071717D),
    0x00716E00: ('cUI_Options +0x44 render2', 3, 0x00717034),
    0x00732550: ('cUI_Control2::setFlags (called)', 1),
    0x007325C0: ('cUI_Control2::clearFlags (called)', 1),
    0x00732350: ('cUI_Control2::getAbsoluteRect (called)', 1),
    0x00753430: ('cUI_Slider::getValue (called, fastcall)', 0),
    0x007533B0: ('cUI_Slider::setValue (called)', 1),
    0x0060D6C0: ('cEngine::instance (called, cdecl)', 0),
    0x006113E0: ('cEngine::getViewOffset (called)', 2),
    0x006B3640: ('cUI_Book::lineAt (called)', 3),
    # effects_bar.cpp: what it calls, and the call-site redirect target
    0x00758DC0: ('cUI_Manager draws its popups', 2),
    0x00657360: ('cTextureNames::find (called)', 1),
    # object_refs.cpp: the call-site redirect target (the replacement takes no stack arguments) and the request
    0x007E4390: ('cNetPlayers::pump', 0),
    0x00600E20: ('cObjectManager::requestRefs (called)', 1),
    # quest_items.cpp: the hook and what the load's repair calls (cEngine::loadSavegame is hooked, listed below)
    0x005D8490: ('cInventoryEntry::hasMainQuestItem', 2),
    0x005D8280: ('cInventoryEntry::addMainQuestItem (called)', 3),
    # quest_scripts.cpp: what it calls (the runner is entered by a stub inside it)
    0x0046BA90: ('script function runner (cdecl, called)', 0),
    0x0048AE90: ('SetObjState (called)', 2),
    # quest_spawns.cpp: the call-site redirect target
    0x00464BD0: ('scripts find an object by name', 2),
    # quest_item_names.cpp: the hook
    0x00428830: ('item type name', 1),
    # quest_drops.cpp: the hook and what it calls
    0x004B06D0: ('script drop roll', 1),
    0x00427920: ('cTypes::carriable (called)', 1),
    # mounted_teleport.cpp: the hook and what it calls
    0x0054D9D0: ('sdk_ENGINE_TP', 4),
    0x00556F50: ('cCreature::slotObject (called)', 1),
    0x004266F0: ('cTypes::isHorse (called)', 1),
    0x00551E40: ('cCreature::throwOffRider (called)', 0),
    0x0055C640: ('cCreature::linkHorse (called)', 2),
    0x005796A0: ('cStats::remake (called)', 2),
    # region_kills.cpp: the hooks and what they call
    0x00619BF0: ('cEngine::writeSavegame', 1),
    0x0061B6F0: ('cEngine::loadSavegame', 2),
    0x00425290: ('cStatsManager::instance (cdecl, called)', 0),
    # save_buffer.cpp: the hook, and the call-site redirect target (the replacement takes size and flags)
    0x0065B1F0: ('cFile_ram::reserve', 2),
    0x0065AFF0: ('cFile_ram::create (called)', 2),
    # voice_lines.cpp
    0x00691460: ('std::string::compare', 3),
    # frame_time.cpp
    0x00424A60: ('statistics frame', 2),
    0x0041E520: ('cFloatingText::update', 1),
    0x007B7F10: ('war cry ghosts frame', 1),
    # rune_preview.cpp: the hook and what the preview calls
    0x00565DC0: ('skill shortens arts', 8),
    0x0043AF10: ('rune art (called)', 1),
    0x004D1AF0: ('weapon art record (called, cdecl)', 0),
    0x004D2310: ('spell record (called, cdecl)', 0),
    0x004D1B20: ('weapon art of class (called)', 2),
    0x004D24C0: ('spell of class (called)', 2),
    0x00581D40: ('art index (called)', 1),
    0x00582A20: ('art regeneration (called)', 3),
    # art_effects.cpp, smith_sockets.cpp
    0x00658400: ('format string (called, cdecl)', 0),
    0x0075B390: ('tooltip (call-site redirect target)', 6),
    0x006A27B0: ('smith takes out (call-site redirect target)', 1),
    0x005BE990: ('item sockets filled (called)', 0),
    0x005BEB30: ('item socketed (called)', 1),
    0x00426220: ('item category (called)', 1),
    # background_pause.cpp
    0x006413E0: ('clock (called, cdecl)', 0),
    0x00641720: ('clock set paused (called)', 1),
    # demon_illusion.cpp
    0x007A8A40: ('cParticleSystem_big_demon_illusion::start', 1),
    # wisp_lights.cpp: the call-site redirect target
    0x0044CBB0: ('cCreature body place', 2),
    # map_fog.cpp: the call-site redirect target
    0x00622B80: ('cSector explored mask', 1),
    # texture_repairs.cpp: the call-site redirect target
    0x00656DD0: ('texture load', 1),
    # potion_counts.cpp: the call-site redirect target and what the counts call
    0x006E3C30: ('cUI_Taskbar2 potions render', 1),
    0x0043F760: ('cItems potion kind (called)', 1),
    0x0081B280: ('options showPotions (called)', 0),
    # loaded_effects.cpp
    0x005A61A0: ('cObjectFX event', 2),
    0x005FE8D0: ('cObjectManager stamp of (called)', 1),
    # exit_granny.cpp: the call-site redirect target (the replacement takes no stack arguments)
    0x004016D0: ('Granny teardown (cdecl)', 0),
    # rain_sound.cpp: the hook, the call-site redirect target and what the hook calls (the drawing is weatherRender)
    0x0041A4F0: ('weather update', 1),
    0x006934E0: ('cMSS loop start', 7),
    0x006770E0: ('cMSS instance (called, cdecl)', 0),
    # sound_names.cpp
    0x00676170: ('getSndType (cdecl)', 0),
    0x00693FE0: ('cMSS::playLine', 4),
    0x0069B770: ('cMSS::update', 1),
    # shown_damage.cpp: the call-site redirect target (the replacement takes the hand) and what it calls
    0x00546F80: ('cCreature::weaponClass (called)', 1),
    0x00427CD0: ('cItems::isShield (called)', 1),
    # volume_sliders.cpp: hooks (and the show above), the call-site redirect target (no stack arguments) and the setters
    0x007172F0: ('cUI_Options +0x10 receiveEvent', 1),
    0x00717C20: ('cUI_Options save (OK)', 0),
    0x00655920: ('cMouse::leftHeld (called)', 0),
    0x00677A60: ('cMSS::setSfxVolume (called)', 1),
    0x00677FB0: ('cMSS::setVoiceVolume (called)', 1),
    0x00677750: ('cMSS::setMusicVolume (called)', 1),
    # hero_remarks.cpp: the call-site redirect target (the replacement takes the index) and what it calls
    0x0061DB10: ('cAreas::isPacified (called)', 1),
    0x00602250: ('regionOfArea (called, cdecl)', 0),
    # gpu_skin.cpp
    0x00767FB0: ('cParticleSystem model points', 4),
    # loaded_corpses.cpp
    0x0054B3D0: ('cCreature record', 3),
    0x0053ECA0: ('cCreature dying action', 0),
    # loaded_clips.cpp: what the replay calls through the model's virtual play
    0x005930B0: ('cCreature::play (called)', 3),
    0x0044A6C0: ('cModel::play (called)', 3),
    # loaded_doors.cpp
    0x0044FC50: ('cObject3D record', 3),
    # spell_zones.cpp (and cEngine::writeSavegame / loadSavegame above)
    0x00529780: ('spell zones grow (called)', 5),
    # loaded_loops.cpp: the hook, the call-site redirect target (the replacement takes the event's 10 arguments) and
    # what the replacement calls
    0x007CC3B0: ('cParticleSystemManager record', 2),
    0x0067A7A0: ('sound manager event (called)', 10),
    # render_waits.cpp
    0x00757060: ('cUI_Manager::runThread (fastcall)', 0),
    # sprite_frames.cpp: the call-site redirect target (the replacement takes the same two 64-bit numbers)
    0x0084A220: ('__alldiv (called)', 4),
}

# The typed functions in src/game/sacred_addr.h (Thiscall<R(Self, Args...)> / Cdecl<R(Args...)>, with "ENG address"
# in the comment on their line or the line above): their stack arguments come from the signature, so every one is
# checked whether or not the table above lists it, and a table entry that disagrees with it is an error.
def declared():
    path = os.path.join(os.path.dirname(__file__), '..', 'src', 'game', 'sacred_addr.h')
    with open(path, encoding='utf-8') as f:
        text = f.read()
    out = {}
    for m in re.finditer(r'inline (Thiscall|Cdecl)<', text):
        depth, i = 1, m.end()
        while depth:
            depth += {'<': 1, '>': -1}.get(text[i], 0)
            i += 1
        signature = text[m.end():i - 1]
        name = re.match(r'\s*(\w+)\{\};', text[i:]).group(1)
        line_end = text.find('\n', i)
        line_start = text.rfind('\n', 0, m.start()) + 1
        above = text[text.rfind('\n', 0, line_start - 1) + 1:line_start]
        eng = re.search(r'ENG ([0-9A-F]{8})', text[line_start:line_end]) or re.search(r'//.*ENG ([0-9A-F]{8})', above)
        if not eng:
            continue
        args, depth, cur = [], 0, ''
        for c in signature[signature.index('(') + 1:signature.rindex(')')]:
            depth += {'<': 1, '(': 1, '>': -1, ')': -1}.get(c, 0)
            if c == ',' and depth == 0:
                args.append(cur.strip())
                cur = ''
            else:
                cur += c
        if cur.strip():
            args.append(cur.strip())
        slots = 0
        if m.group(1) == 'Thiscall':
            slots = sum(2 if re.match(r'(const )?(double|u?int64_t)\b', a) else 1 for a in args[1:])
        out[int(eng.group(1), 16)] = (name, slots)
    return out

ok = True
for addr, (name, args) in declared().items():
    if addr in HOOKS:
        if HOOKS[addr][1] != args:
            print(f'BAD {addr:08x} {name:34} sacred_addr.h declares {args} args, the table {HOOKS[addr][1]}')
            ok = False
    else:
        HOOKS[addr] = (f'{name} (declared)', args)


def rets_of(read, addr, length):
    code = read(addr, length)
    rets = set()
    for ins in md.disasm(code, addr):
        if ins.mnemonic != 'ret':
            continue
        rets.add(int(ins.op_str, 16) if ins.op_str else 0)
        # nop/int3 padding up to the next 16-byte boundary: the function ends here (the table misses some functions)
        nxt = ins.address + ins.size
        pad = code[nxt - addr:((nxt + 15) & ~15) - addr]
        if pad and set(pad) <= {0x90, 0xCC}:
            break
    return rets


# English address -> German address, from the signature report
with open(os.path.join(os.path.dirname(__file__), 'data', 'addresses.json')) as f:
    resolved = json.load(f)['sacred.exe']
de = sigs.Image(SACRED_DE) if os.path.exists(SACRED_DE) else None
if de is None:
    print(f'warning: {SACRED_DE} not found, checking the English build only', file=sys.stderr)
de_of = {int(v['452F85C7'], 16): int(v[f'{de.timestamp:08X}'], 16)
         for v in resolved.values() if de and f'{de.timestamp:08X}' in v}

for addr, (name, args, *known_end) in sorted(HOOKS.items()):
    i = bisect.bisect_right(_A, addr)
    end = known_end[0] if known_end else _A[i] if i < len(_A) else addr + 0x4000
    rets = rets_of(rd, addr, end - addr)
    good = rets == {args * 4}
    line = f"{'OK ' if good else 'BAD'} {addr:08x} {name:34} declared {args} args, ret {sorted(rets)}"
    if addr in de_of:
        d = de_of[addr]
        de_rets = rets_of(de.rd, d, end - addr)
        good &= de_rets == {args * 4}
        line += f"; DE {d:08x} ret {sorted(de_rets)}"
    elif de:
        line += "; DE: no signature"
    ok &= good
    print(('OK ' if good else 'BAD') + line[3:])
sys.exit(0 if ok else 1)
