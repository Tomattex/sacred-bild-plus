#include "game/talk_close.h"

#include "game/focus.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace
{
    // The hero's update while a talk without answers is open (ENG 0052BED1): `push VK_RETURN; call [GetAsyncKeyState]; test ah, 80h` closes
    // it, then `cMouse_instance()->leftHeld()` (00655920, thiscall) does.
    constexpr const char* kTalk = "38 1D ?? ?? ?? ?? 75 59 6A 0D FF 15 ?? ?? ?? ?? F6 C4 80 74 1E A0";
    constexpr const char* kMouse = "E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 84 C0 74 1E A0 ?? ?? ?? ?? 66 89 B5 52 01 00 00";
    uintptr_t g_enter = 0, g_heldCall = 0;
    Sacred::Thiscall<uint32_t(void* mouse)> g_held{};
    const Sig::Entry kSigs[] = {
        {"talkEnter", kTalk, 8, Sig::Take::Match, &g_enter},
        {"talkMouseCall", kMouse, 7, Sig::Take::Match, &g_heldCall},
        {"talkMouseHeld", kMouse, 8, Sig::Take::Rel32, &g_held},
    };

    enum Key { Enter, Mouse, Keys };
    bool g_free[Keys] = {};             // it was up since the talk opened
    ULONGLONG g_opened = 0, g_asked = 0;

    bool pressed(Key key, bool down)
    {
        constexpr ULONGLONG kApart = 400, kLeast = 200;     // not asked for so long: another talk; what a talk stays at least
        const ULONGLONG now = GetTickCount64();
        if (now - g_asked > kApart)
        {
            g_opened = now;
            g_free[Enter] = g_free[Mouse] = false;
        }
        g_asked = now;
        g_free[key] = g_free[key] || !down;
        if (!down || !g_free[key] || now - g_opened < kLeast)
        {
            return false;
        }
        static int s_logged = 0;
        if (s_logged++ < 5)
        {
            LOG("Talks: one without answers closed by {} after {} ms", key == Enter ? "Enter" : "a click", now - g_opened);
        }
        // The next talk may begin at once.
        g_opened = now;
        g_free[Enter] = g_free[Mouse] = false;
        return true;
    }

    SHORT __cdecl enter()
    {
        return pressed(Enter, Focus::keyDown(VK_RETURN)) ? static_cast<SHORT>(0x8000) : 0;
    }

    uint32_t __fastcall mouse(void* self)
    {
        return pressed(Mouse, (g_held(self) & 0xFF) != 0) ? 1 : 0;
    }
}

void TalkClose::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Talks: their end is not as expected, a held button still closes them at once");
        return;
    }
    uint8_t code[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&enter) - (g_enter + 5));
    std::memcpy(code + 1, &distance, sizeof(distance));
    const bool keys = Patch::write(g_enter, code, sizeof(code));
    const bool click = Patch::redirectCall(g_heldCall, reinterpret_cast<const void*>(&mouse));
    LOG("Talks: closed by a new click {}, by a new Enter {}", click ? "on" : "off", keys ? "on" : "off");
}
