#include "game/attribute_panels.h"

#include "game/attributes.h"
#include "game/language.h"
#include "game/notices.h"
#include "game/own_text.h"
#include "game/sound_events.h"
#include "game/trade.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>

namespace
{
    using namespace Sacred;

    // The hero's window writes the panel of what the cursor is on: format(text, "\cFFFFFF80%s\n%s", name, description), for a skill
    // (ENG 006ABE82) and for an attribute (006AC204), and draws it in the font in esi; its small one is at [esp + 50h] of the frame, the
    // skill at [esp + 7Ch], the attribute at [esp + 0A8h].
    using FormatFn = int(__cdecl*)(void* text, const wchar_t* format, ...);
    uintptr_t g_skillCall = 0, g_attributeCall = 0, g_format = 0;
    // The raise of a skill posts one of two sounds that nothing plays (006A63D8 and 006A63F6: 9, 13h and, where it is at the level, 14h).
    uintptr_t g_raiseCall = 0, g_refuseCall = 0;
    // The life that comes back by itself: +138h of the stats times one of three rates over 4096 each second (005629DC): fighting, with an
    // enemy near, without.
    Global<int> g_fighting{}, g_near{}, g_peace{};

    constexpr const char* kSkill = "81 C2 B7 24 00 00 52 E8 ?? ?? ?? ?? 8B 00 57 50 8D 44 24 5C 68 ?? ?? ?? ?? 50 E8";
    constexpr const char* kAttribute = "81 C2 42 04 00 00 52 E8 ?? ?? ?? ?? 8B 00 57 50 8D 44 24 5C 68 ?? ?? ?? ?? 50 E8";
    const Sig::Entry kSigs[] = {
        {"skillPanelCall", kSkill, 26, Sig::Take::Match, &g_skillCall},
        {"attributePanelCall", kAttribute, 26, Sig::Take::Match, &g_attributeCall},
        {"heroPanelFormat", kAttribute, 27, Sig::Take::Rel32, &g_format},
        {"skillRaiseSound", "6A 13 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 6A 01 6A 01 56 8B CD E8", 11, Sig::Take::Match, &g_raiseCall},
        {"skillRefuseSound", "6A 14 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? EB 4D 66 83 7D 44 00", 11, Sig::Take::Match, &g_refuseCall},
        {"lifeRateFighting", "8B 41 0C DB 05 ?? ?? ?? ?? 83 F8 10 77 3B 85 B1 00 02 00 00", 5, Sig::Take::Abs32, &g_fighting},
        {"lifeRateNear", "85 B1 00 02 00 00 75 33 A1 ?? ?? ?? ?? DD D8 DB 05 ?? ?? ?? ?? 3B C7", 17, Sig::Take::Abs32, &g_near},
        {"lifeRatePeace", "7C 12 A1 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 3D E8 03 00 00 76 08 DB 05", 22, Sig::Take::Abs32, &g_peace},
    };

    template <class T>
    T at(const uint8_t* base, size_t offset)
    {
        T value;
        std::memcpy(&value, base + offset, sizeof(value));
        return value;
    }

    const uint8_t* heroStats(const cCreature*& hero)
    {
        cObjectManager* objects = cObjectManager::instance();
        hero = objects ? objects->hero() : nullptr;
        return hero ? reinterpret_cast<const uint8_t*>(hero) + 0x3A8 : nullptr;
    }

    template <class... Args>
    std::wstring filled(OwnText::Id id, Args... args)
    {
        wchar_t text[256];
        std::swprintf(text, std::size(text), OwnText::get(id), args...);
        return text;
    }
    template <class... Args>
    std::wstring format(const wchar_t* what, Args... args)
    {
        wchar_t text[256];
        std::swprintf(text, std::size(text), what, args...);
        return text;
    }

    // Each changed value as a line of its own.
    std::wstring onePoint(int attribute)
    {
        const Attributes::Answer answer = Attributes::ask(attribute);
        if (!answer.known)
        {
            return {};
        }
        const Attributes::Values &now = answer.now, &then = answer.then;
        std::wstring lines;
        const auto number = [&](const std::wstring& label, float a, float b)
        {
            if (std::lround(a * 10.0f) != std::lround(b * 10.0f))
            {
                lines += format(L"\n%ls: %.1f > %.1f", label.c_str(), a, b);
            }
        };
        const auto share = [&](const std::wstring& label, float a, float b)
        {
            const float more = a > 0.01f ? 100.0f * (b / a - 1.0f) : 0.0f;
            if (std::fabs(more) >= 0.05f)
            {
                lines += format(L"\n%ls: %+.1f%%", label.c_str(), more);
            }
        };
        constexpr uint32_t kHealthText = 0x0440462B;
        number(Language::text("1074"), now.attack, then.attack);
        number(Language::text("1075"), now.defense, then.defense);
        if (then.health != now.health)
        {
            lines += format(L"\n%ls: %d > %d", Language::text(kHealthText).c_str(), now.health, then.health);
        }
        const std::wstring damage[] = {Language::text("UI_PHY_DMG"), Language::text("UT_FIREDMG_BONUS"), OwnText::get(OwnText::Id::artMagicDamage),
            Language::text("UI_POI_DMG")};
        const std::wstring resistance[] = {Language::text("INVENTAR_RES_PHYSICAL"), Language::text("INVENTAR_RES_FIRE"), Language::text("INVENTAR_RES_MAGIC"),
            Language::text("INVENTAR_RES_POISON")};
        for (size_t i = 0; i < std::size(damage); ++i)
        {
            share(damage[i], now.damage[i], then.damage[i]);
        }
        for (size_t i = 0; i < std::size(resistance); ++i)
        {
            number(resistance[i], now.resistance[i], then.resistance[i]);
        }
        share(OwnText::get(OwnText::Id::attrArts), now.arts, then.arts);
        share(OwnText::get(OwnText::Id::attrSpells), now.spells, then.spells);
        return lines.empty() ? lines : L"\n\\cFFFFFF80" + std::wstring(OwnText::get(OwnText::Id::attrOnePoint)) + L"\\cFFFFFFFF" + lines;
    }

    int __cdecl attribute(void* text, const wchar_t* format_, const wchar_t* name, const wchar_t* description, uint32_t which)
    {
        constexpr OwnText::Id kWhat[] = {OwnText::Id::attrStrength, OwnText::Id::attrEndurance, OwnText::Id::attrDexterity, OwnText::Id::attrPhysical,
            OwnText::Id::attrMental, OwnText::Id::attrCharisma};
        constexpr uint32_t kPhysical = 3, kCharisma = 5;
        const auto write = reinterpret_cast<FormatFn>(g_format);
        const cCreature* hero = nullptr;
        const uint8_t* stats = heroStats(hero);
        which &= 0xFFFF;
        if (!stats || which >= std::size(kWhat))
        {
            return write(text, format_, name, description);
        }
        // The stats: the numbers shown, each attribute's own at the first level, the points spent on it.
        constexpr size_t kTotal = 0x10, kSpent = 0x1C, kOwn = 0x4A, kLife = 0x138;
        const int total = at<uint16_t>(stats, kTotal + 2 * which), spent = stats[kSpent + which], base = at<uint16_t>(stats, kOwn + 2 * which);
        const int own = base + base * (hero->level - 1) / 10;
        std::wstring all = OwnText::get(kWhat[which]);
        all += L"\n" + filled(OwnText::Id::attrSources, own, spent, total - own - spent);
        if (which == kPhysical)
        {
            const float life = static_cast<float>(at<int>(stats, kLife)) / 4096.0f;
            all += L"\n" + filled(OwnText::Id::attrLife, life * *g_fighting, life * *g_near, life * *g_peace);
        }
        const int most = which == kCharisma ? Trade::most(hero) : 0;
        if (most)
        {
            all += L"\n" + filled(OwnText::Id::tradeMost, most);
        }
        all += onePoint(static_cast<int>(which));
        return write(text, format_, name, all.c_str());
    }

    int __cdecl skill(void* text, const wchar_t* format_, const wchar_t* name, const wchar_t* description, uint32_t which)
    {
        const auto write = reinterpret_cast<FormatFn>(g_format);
        const cCreature* hero = nullptr;
        const uint8_t* stats = heroStats(hero);
        // Eight places: the skills' numbers, the points in them, what items add.
        constexpr size_t kPlaces = 8, kSkills = 0x24, kPoints = 0x2C, kItems = 0x34;
        std::wstring all = description;
        for (size_t i = 0; stats && i < kPlaces; ++i)
        {
            if (stats[kSkills + i] == (which & 0xFF) && which)
            {
                all += L"\n" + filled(OwnText::Id::skillSources, static_cast<int>(stats[kPoints + i]), static_cast<int>(stats[kItems + i]));
                if (stats[kPoints + i] >= hero->level)
                {
                    all += L"\n\\cFFFFB0A0" + std::wstring(OwnText::get(OwnText::Id::skillAtLevel));
                }
                break;
            }
        }
        return write(text, format_, name, all.c_str());
    }

    // In the small font, as the game takes it for the skills' long panels.
    __declspec(naked) void attributeStub()
    {
        __asm
        {
            mov eax, [esp + 14h + 0A8h]
            mov esi, [esp + 14h + 50h]
            push eax
            push dword ptr [esp + 4 + 10h]
            push dword ptr [esp + 8 + 0Ch]
            push dword ptr [esp + 0Ch + 8]
            push dword ptr [esp + 10h + 4]
            call attribute
            add esp, 14h
            ret
        }
    }

    __declspec(naked) void skillStub()
    {
        __asm
        {
            mov eax, [esp + 14h + 7Ch]
            mov esi, [esp + 14h + 50h]
            push eax
            push dword ptr [esp + 4 + 10h]
            push dword ptr [esp + 8 + 0Ch]
            push dword ptr [esp + 0Ch + 8]
            push dword ptr [esp + 10h + 4]
            call skill
            add esp, 14h
            ret
        }
    }

    // In place of the events: thiscall on the sound system with ten values.
    uint32_t __fastcall raised(void*, void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)
    {
        SoundEvents::click();
        return 0;
    }
    uint32_t __fastcall refused(void*, void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)
    {
        SoundEvents::refused();
        Notices::answer(OwnText::get(OwnText::Id::skillAtLevel));
        return 0;
    }
}

void AttributePanels::install()
{
    const bool ok = Sig::resolve(kSigs) == 0 && Patch::redirectCall(g_attributeCall, reinterpret_cast<const void*>(&attributeStub)) &&
        Patch::redirectCall(g_skillCall, reinterpret_cast<const void*>(&skillStub)) && Patch::redirectCall(g_raiseCall, reinterpret_cast<const void*>(&raised)) &&
        Patch::redirectCall(g_refuseCall, reinterpret_cast<const void*>(&refused));
    LOG("Attribute panels: what they do, in numbers {}", ok ? "on" : "off");
}
