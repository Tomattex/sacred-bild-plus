#include "game/world_overlay.h"

#include "game/resolution.h"
#include "log.h"
#include "patch.h"
#include "sacred/engine.h"
#include "sig.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
    // The texts over the world (ENG 0060E8A0): their list of places is made anew (ENG 006620B0, thiscall (width, height)) once the
    // world is drawn, edi the device. (Resolution has put the screen's size in it.)
    uintptr_t g_textsCall = 0, g_texts = 0;
    constexpr const char* kTexts = "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8D 8C 24 58 01 00 00 E8 ?? ?? ?? ?? 89 9C 24 78 03 00 00";
    const Sig::Entry kSigs[] = {
        {"worldTextsList", kTexts, 17, Sig::Take::Match, &g_textsCall},
        {"worldTextsListMade", kTexts, 18, Sig::Take::Rel32, &g_texts},
    };

    std::vector<WorldOverlay::Drawing>& drawings()
    {
        static std::vector<WorldOverlay::Drawing> s_drawings;
        return s_drawings;
    }

    void __cdecl draw(IDirect3DDevice7* device)
    {
        for (const WorldOverlay::Drawing drawing : drawings())
        {
            if (device)
            {
                drawing(device);
            }
        }
    }

    __declspec(naked) void textsStub()
    {
        __asm
        {
            pushad
            push edi
            call draw
            add esp, 4
            popad
            jmp dword ptr [g_texts]
        }
    }
}

void WorldOverlay::add(Drawing drawing)
{
    drawings().push_back(drawing);
}

void WorldOverlay::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_textsCall, reinterpret_cast<const void*>(&textsStub)))
    {
        LOG("World overlay: the texts over the world are not as expected, no marks of ours there");
        return;
    }
    LOG("World overlay: {} drawings", drawings().size());
}

bool WorldOverlay::toScreen(double x, double y, float& screenX, float& screenY, float& zoom)
{
    constexpr double kIsoX = 48.0 / 53.66563, kIsoY = 24.0 / 53.66563;
    const Sacred::cEngine* engine = Sacred::cEngine::instance();
    const auto* view = engine ? reinterpret_cast<const uint8_t*>(engine->worldView()) : nullptr;
    if (!view)
    {
        return false;
    }
    // The view's origin (+14h, on the plane) stands at the screen's middle; a pixel is `zoom` (+B60h) units of the plane.
    int32_t origin[2];
    std::memcpy(origin, view + 0x14, sizeof(origin));
    std::memcpy(&zoom, view + 0xB60, sizeof(zoom));
    if (!(zoom > 0.0f))
    {
        return false;
    }
    screenX = Resolution::width() / 2.0f + static_cast<float>(((x - y) * kIsoX - origin[0]) / zoom);
    screenY = Resolution::height() / 2.0f + static_cast<float>(((x + y) * kIsoY - origin[1]) / zoom);
    return true;
}
