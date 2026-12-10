#include "game/floating_texts.h"
#include "game/sacred_addr.h"
#include "sacred/engine.h"
#include "sacred/ui.h"
#include "log.h"
#include "patch.h"

#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;

    // cEngine::receiveEvent's floating text: kind 6, group 0x20 (vtable slot 2), code 6 at +4 (00619093).
    constexpr uint32_t kEngineEventKind = 6, kEngineCommands = 0x20, kFloatingText = 6;

    decltype(Addr::cEngine_receiveEvent)::Ptr g_origReceiveEvent = nullptr;

    bool floatingText(cEvent* event)
    {
        if (!event || event->kind() != kEngineEventKind)
        {
            return false;
        }
        const auto group = reinterpret_cast<uint32_t(__fastcall* const*)(cEvent*, void*)>(event->vtable)[2](event, nullptr);
        uint32_t code = 0;
        std::memcpy(&code, reinterpret_cast<const uint8_t*>(event) + 4, sizeof(code));
        return group == kEngineCommands && code == kFloatingText;
    }

    // Frees the oldest text when none is free, for the engine's search to find.
    void makeRoom(cEngine* engine)
    {
        cFloatingText* oldest = nullptr;
        for (cFloatingText* text : engine->floatingTexts)
        {
            if (!text)
            {
                return;     // not made yet: leave the engine alone
            }
            if (!(text->flags & cFloatingText::inUse))
            {
                return;
            }
            if (!oldest || text->age > oldest->age)
            {
                oldest = text;
            }
        }
        oldest->flags &= ~cFloatingText::inUse;
    }

    uint32_t __fastcall hookReceiveEvent(cEngine* engine, void* edx, cEvent* event)
    {
        if (engine && floatingText(event))
        {
            makeRoom(engine);
        }
        return g_origReceiveEvent(engine, edx, event);
    }
}

void FloatingTexts::install()
{
    if (!Addr::cEngine_receiveEvent)
    {
        return;
    }
    Patch::begin();
    Patch::hook(g_origReceiveEvent, Addr::cEngine_receiveEvent, &hookReceiveEvent, "cEngine::receiveEvent (floating texts)");
    if (Patch::commit())
    {
        LOG("Floating texts: a new one takes the oldest's slot when all 32 are in use");
    }
}
