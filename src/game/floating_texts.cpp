#include "game/floating_texts.h"
#include "config/ui.h"
#include "game/own_text.h"
#include "game/sacred_addr.h"
#include "sacred/engine.h"
#include "sacred/ui.h"
#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace
{
    using namespace Sacred;

    // cEngine::receiveEvent's floating text: kind 6, group 0x20 (vtable slot 2), code 6 at +4 (00619093).
    constexpr uint32_t kEngineEventKind = 6, kEngineCommands = 0x20, kFloatingText = 6;

    // The game's event for one (cEvent_engine, ENG 004FC760, thiscall): the vtable, the code, the color, the place, the text, the
    // value, the line it stands in, a list. The kernel (ENG 00808E50) hands it to the engine (ENG 008092F0).
    struct TextEvent
    {
        uint32_t vtable, code, color;
        int32_t x, y;
        uint32_t text;
        int32_t value;
        uint32_t line;
        uint32_t list;
    };
    Thiscall<void*(TextEvent* self, uint32_t code, uint32_t color, int x, int y, uint32_t text, int value, uint32_t line)> g_makeEvent{};
    Thiscall<void(TextEvent* self)> g_endEvent{};
    Cdecl<void*()> g_kernel{};
    Thiscall<uint32_t(void* kernel, TextEvent* event, uint32_t, uint32_t)> g_send{};

    // The draw of one (ENG 0041E590, thiscall): `test byte [esi+8], 1; ...; push 1; call fonts; mov ecx, eax; call font`, esi the
    // text; its second argument ([esp+40h] there) is the font whose height its label takes. The text by its id twice.
    uintptr_t g_fontCall = 0, g_textAlone = 0, g_textWithValue = 0;
    uintptr_t g_font = 0;       // the font of a number (ENG 00649CB0, thiscall on the fonts)
    Thiscall<const wchar_t* const*(void* texts, uint32_t id)> g_text{};

    // The texts' places on the screen, laid out anew in each frame (ENG 0041E74E in the draw, thiscall on that frame's list of
    // places: the wanted one, 0, 0, where it goes; ENG 006620F0): each text in its slot's order goes to the first free place of a
    // fixed row of tries (2 up, 2 down, 8 left, 8 right, ...), so a text that rises or goes makes the others jump, dozens of times
    // a second in a big fight.
    struct Box
    {
        int32_t x, y;
        int16_t width, height;
    };
    uintptr_t g_layCall = 0;

    constexpr const char* kLay = "8B 4C 24 50 85 C9 74 22 66 83 44 24 1E 02 8D 54 24 14 52 6A 00 8D 44 24 1C 66 83 C7 02 6A 00 50 66 89 7C 24 2C E8";
    constexpr const char* kSender = "6A 00 56 6A 00 52 51 50 6A 06 8D 8C 24 60 06 00 00 E8 ?? ?? ?? ?? 6A 00 6A 00 50 C7 84 24 94 19 00 00 27 00 00 "
                                    "00 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8D 8C 24 44 06 00 00 C7 84 24 88 19 00 00 FF FF FF FF E8";
    constexpr const char* kDraw = "F6 46 08 01 0F 84 FB 01 00 00 6A 01 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B D8 85 DB";
    constexpr const char* kTextAlone = "50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 00 50 68 ?? ?? ?? ?? EB 34 8B 06 85 C0 74 28 50 E8 ?? ?? ?? ?? 8B "
                                       "C8 E8 ?? ?? ?? ?? 8B 00 8D 4C 24 20 50 8B 46 04 50";
    const Sig::Entry kSigs[] = {
        {"textEventMake", kSender, 18, Sig::Take::Rel32, &g_makeEvent},
        {"textEventKernel", kSender, 39, Sig::Take::Rel32, &g_kernel},
        {"textEventSend", kSender, 46, Sig::Take::Rel32, &g_send},
        {"textEventEnd", kSender, 69, Sig::Take::Rel32, &g_endEvent},
        {"floatingFontCall", kDraw, 19, Sig::Take::Match, &g_fontCall},
        {"floatingFont", kDraw, 20, Sig::Take::Rel32, &g_font},
        {"floatingTextAlone", kTextAlone, 8, Sig::Take::Match, &g_textAlone},
        {"floatingTextWithValue", kTextAlone, 37, Sig::Take::Match, &g_textWithValue},
        {"floatingTextLay", kLay, 37, Sig::Take::Match, &g_layCall},
        {"floatingTextById", kTextAlone, 9, Sig::Take::Rel32, &g_text},
    };

    // Our own texts' ids, where the game has none: a miss, and life won back with the amount in the low bits.
    constexpr uint32_t kGold = 0x3EC, kExperience = 0x42F;
    constexpr uint32_t kMiss = 0xE5BD0001, kHealing = 0xE6000000, kInParts = 0xE7000000, kOwnKinds = 0xFF000000;

    // The texts' letters by the size asked for, a miss's one size smaller: AntiquaSSK 8, 13 and 16.
    constexpr uint16_t kFonts[] = {7, 1, 3}, kMissFonts[] = {7, 7, 1};

    // The damage numbers in parts, by the number in their color's low bits (an alpha of kPartsAlpha marks it) and in their text's id.
    constexpr uint32_t kPartsAlpha = 0xFD;
    constexpr size_t kMostParts = 5;
    struct Parts
    {
        FloatingTexts::Part parts[kMostParts];
        size_t count;
        int total;
    };
    Parts g_parts[64];
    uint32_t g_nextParts = 0;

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

    bool wanted(const TextEvent& event)
    {
        const Config::Ui& ui = Config::ui;
        if (event.text == 0 || (event.text & kOwnKinds) == kInParts)
        {
            return ui.floatingDamage;
        }
        if (event.text == kMiss)
        {
            return ui.floatingMisses;
        }
        if ((event.text & kOwnKinds) == kHealing)
        {
            return ui.floatingHealing;
        }
        return event.text == kGold ? ui.floatingGold : event.text == kExperience ? ui.floatingExperience : true;
    }

    // The slot the engine's search will find (the first free one), the oldest text's when none is free; nullptr before they are made.
    cFloatingText* makeRoom(cEngine* engine)
    {
        cFloatingText* oldest = nullptr;
        for (cFloatingText* text : engine->floatingTexts)
        {
            if (!text)
            {
                return nullptr;     // not made yet: leave the engine alone
            }
            if (!(text->flags & cFloatingText::inUse))
            {
                return text;
            }
            if (!oldest || text->age > oldest->age)
            {
                oldest = text;
            }
        }
        oldest->flags &= ~cFloatingText::inUse;
        return oldest;
    }

    uint32_t __fastcall hookReceiveEvent(cEngine* engine, void* edx, cEvent* event)
    {
        if (engine && floatingText(event))
        {
            TextEvent& text = *reinterpret_cast<TextEvent*>(event);
            if (!wanted(text))
            {
                return 0;       // as the game answers when it has no slot
            }
            if (text.text == 0 && (text.color >> 24) == kPartsAlpha)
            {
                const uint32_t number = text.color % std::size(g_parts);
                g_parts[number].total = text.value;
                text.color = 0xFF000000 | (g_parts[number].parts[0].color & 0xFFFFFF);
                if (g_fontCall && g_parts[number].count > 1)
                {
                    text.text = kInParts | number;
                    text.value = 0;
                }
            }
            makeRoom(engine);
        }
        return g_origReceiveEvent(engine, edx, event);
    }

    // Render thread, as the texts are drawn.
    uint32_t __cdecl fontOf(const cFloatingText* text)
    {
        const int size = Config::ui.floatingSize;
        return (text->text == kMiss ? kMissFonts : kFonts)[size < 0 || size > 2 ? 1 : size];
    }

    // In place of the draw's `call font` (thiscall, the number 1 on the stack): the text's own font, whose height its label takes
    // too, so that larger numbers don't lie on each other.
    __declspec(naked) void fontCall()
    {
        __asm
        {
            push ecx
            push esi
            call fontOf
            add esp, 4
            pop ecx
            cmp eax, 1
            je original
            push eax
            call dword ptr [g_font]
            test eax, eax
            jz none
            mov dword ptr [esp + 0x48], eax
        none:
            ret 4
        original:
            jmp dword ptr [g_font]
        }
    }

    // "120+38", each part in its color with the alpha that the text has left (`\\cAARRGGBB` in the game's texts).
    void writeParts(const Parts& of, uint32_t alpha, wchar_t* out, size_t room)
    {
        uint32_t sum = 0;
        for (size_t i = 0; i < of.count; ++i)
        {
            sum += of.parts[i].weight;
        }
        int values[kMostParts] = {}, left = of.total;
        for (size_t i = 1; i < of.count; ++i)
        {
            values[i] = sum ? static_cast<int>(static_cast<double>(of.total) * of.parts[i].weight / sum + 0.5) : 0;
            left -= values[i];
        }
        values[0] = left;
        size_t length = 0;
        for (size_t i = 0; i < of.count; ++i)
        {
            if (values[i] > 0 && length + 24 < room)
            {
                length += std::swprintf(out + length, room - length, length ? L"\\c%02X%06X+%d" : L"\\c%02X%06X%d", alpha,
                    of.parts[i].color & 0xFFFFFF, values[i]);
            }
        }
    }

    // In place of the draw's two calls for a text by its id; `text` the floating text.
    const wchar_t* const* __cdecl textOf(void* texts, uint32_t id, const cFloatingText* text)
    {
        static wchar_t buffer[160];
        static const wchar_t* shown = buffer;
        if (id == kMiss)
        {
            shown = OwnText::get(OwnText::Id::miss);
            return &shown;
        }
        if ((id & kOwnKinds) == kHealing)
        {
            std::swprintf(buffer, std::size(buffer), L"+%u", id & ~kOwnKinds);
            shown = buffer;
            return &shown;
        }
        if ((id & kOwnKinds) == kInParts)
        {
            buffer[0] = 0;
            writeParts(g_parts[(id & ~kOwnKinds) % std::size(g_parts)], text->color >> 24, buffer, std::size(buffer));
            shown = buffer;
            return &shown;
        }
        return g_text(texts, id);
    }

    __declspec(naked) void textById()
    {
        __asm
        {
            mov eax, [esp + 4]
            push esi
            push eax
            push ecx
            call textOf
            add esp, 12
            ret 4
        }
    }

    // Each text's place, found once: beside the texts that are there, and kept as it rises. They all rise alike, so none comes over
    // another later.
    struct Placed
    {
        const cFloatingText* text = nullptr;
        uint32_t id = 0;            // what it writes and where it began: another text took the slot
        int32_t value = 0, x = 0, y = 0;
        float age = 0.0f;
        bool laid = false;
        int32_t dx = 0, dy = 0;
        Box box{};
    };
    Placed g_placed[cEngine::floatingTextCount];

    Placed& placedOf(const cFloatingText* text)
    {
        int32_t start[2];
        std::memcpy(start, reinterpret_cast<const uint8_t*>(text) + 0x0C, sizeof(start));
        Placed* found = nullptr;
        for (Placed& p : g_placed)
        {
            if (p.text == text || (!found && !p.text))
            {
                found = &p;
                if (p.text == text)
                {
                    break;
                }
            }
        }
        Placed& p = found ? *found : g_placed[0];
        if (p.text != text || p.id != text->text || p.value != text->value || p.x != start[0] || p.y != start[1] || text->age < p.age)
        {
            p = Placed{text, text->text, text->value, start[0], start[1], text->age};
        }
        p.age = text->age;
        return p;
    }

    bool touch(const Box& a, const Box& b)
    {
        return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
    }

    void findPlace(Placed& placed, const Box& wanted)
    {
        constexpr int kFarthestX = 200, kFarthestY = 90;
        const Box* others[cEngine::floatingTextCount];
        size_t count = 0;
        for (const Placed& p : g_placed)
        {
            if (p.text && &p != &placed && p.laid && (p.text->flags & cFloatingText::inUse) && std::abs(p.box.x - wanted.x) < 2 * kFarthestX &&
                std::abs(p.box.y - wanted.y) < 2 * kFarthestY)
            {
                others[count++] = &p.box;
            }
        }
        // Where it was wanted, or as near as one side of another text allows; rather over and under them than beside.
        int xs[2 * cEngine::floatingTextCount + 1] = {wanted.x}, ys[2 * cEngine::floatingTextCount + 1] = {wanted.y};
        size_t n = 1;
        for (size_t i = 0; i < count; ++i, n += 2)
        {
            xs[n] = others[i]->x + others[i]->width;
            xs[n + 1] = others[i]->x - wanted.width;
            ys[n] = others[i]->y + others[i]->height;
            ys[n + 1] = others[i]->y - wanted.height;
        }
        int best = INT_MAX;
        for (size_t i = 0; i < n; ++i)
        {
            for (size_t j = 0; j < n; ++j)
            {
                const int dx = xs[i] - wanted.x, dy = ys[j] - wanted.y;
                const int cost = std::abs(dx) + std::abs(dy);
                if (cost >= best || std::abs(dx) > kFarthestX || std::abs(dy) > kFarthestY)
                {
                    continue;
                }
                const Box there{xs[i], ys[j], wanted.width, wanted.height};
                if (std::none_of(others, others + count, [&](const Box* o) { return touch(there, *o); }))
                {
                    best = cost;
                    placed.dx = dx;
                    placed.dy = dy;
                }
            }
        }
        placed.laid = true;
    }

    constexpr int kBetween = 4;     // the game's boxes are as high as a capital: the letters under the line meet the next text

    void __cdecl layText(Box* box, const cFloatingText* text)
    {
        Placed& placed = placedOf(text);
        const Box wanted{box->x, box->y, box->width, static_cast<int16_t>(box->height + kBetween)};
        if (!placed.laid)
        {
            findPlace(placed, wanted);
        }
        box->x += placed.dx;
        box->y += placed.dy;
        placed.box = {box->x, box->y, wanted.width, wanted.height};
    }

    __declspec(naked) void layCall()
    {
        __asm
        {
            mov eax, [esp + 0x10]
            push esi
            push eax
            call layText
            add esp, 8
            mov al, 1
            ret 0x10
        }
    }

    void send(uint32_t color, int x, int y, uint32_t text)
    {
        if (!g_send.address || !g_fontCall)
        {
            return;
        }
        TextEvent event{};
        g_makeEvent(&event, kFloatingText, color, x, y, text, 0, 0);
        g_send(g_kernel(), &event, 0, 0);
        g_endEvent(&event);
    }
}

uint32_t FloatingTexts::inParts(const Part* parts, size_t count)
{
    const uint32_t number = g_nextParts++ % std::size(g_parts);
    Parts& of = g_parts[number];
    of.count = std::min(count, kMostParts);
    std::copy_n(parts, of.count, of.parts);
    of.total = 0;
    return (kPartsAlpha << 24) | number;
}

void FloatingTexts::miss(int x, int y)
{
    send(0xFFC8C8C8, x, y, kMiss);
}

void FloatingTexts::healing(int x, int y, uint32_t life)
{
    send(0xFF40E040, x, y, kHealing | (life < 0x00FFFFFF ? life : 0x00FFFFFF));
}

void FloatingTexts::install()
{
    if (!Addr::cEngine_receiveEvent)
    {
        return;
    }
    if (Sig::resolve(kSigs) == 0)
    {
        const bool drawn = Patch::redirectCall(g_textAlone, reinterpret_cast<const void*>(&textById)) &&
            Patch::redirectCall(g_textWithValue, reinterpret_cast<const void*>(&textById)) &&
            Patch::redirectCall(g_fontCall, reinterpret_cast<const void*>(&fontCall)) &&
            Patch::redirectCall(g_layCall, reinterpret_cast<const void*>(&layCall));
        LOG("Floating texts: their size, their places and our own ones {}", drawn ? "on" : "off");
        if (!drawn)
        {
            g_fontCall = 0;
        }
    }
    else
    {
        g_fontCall = 0;
        LOG("Floating texts: their drawing is not as expected, only the game's own ones show");
    }
    Patch::begin();
    Patch::hook(g_origReceiveEvent, Addr::cEngine_receiveEvent, &hookReceiveEvent, "cEngine::receiveEvent (floating texts)");
    if (Patch::commit())
    {
        LOG("Floating texts: a new one takes the oldest's slot when all 32 are in use");
    }
}
