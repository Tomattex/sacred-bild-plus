#include "game/damage_numbers.h"

#include "config/ui.h"
#include "game/floating_texts.h"
#include "game/hero_step.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <iterator>

namespace
{
    using namespace Sacred;

    // The creature's handler of a strike (ENG 0052E590, its case 5), ebp the struck one, ebx the event (the attacker's id at +8),
    // [esp+10h] the strike's record. The number's color in eax: `sbb eax, eax; and eax, 0FF00h; add eax, 0FFFF0000h`, yellow
    // over a creature, red over a hero, magenta over a hero's companion; `mov edx, [ebp+20h]; mov ecx, [ebp+1Ch]` follows.
    uintptr_t g_color = 0, g_colorBack = 0;
    // The same handler where the damage came to 0: `mov ecx, [esp+10h]; mov edx, [ecx]`.
    uintptr_t g_noDamage = 0, g_noDamageBack = 0;
    // The strike's resolution (ENG 0056B130), ebp the struck one's stats (its creature at +4). The two rolls to hit leave by
    // three jumps to the end that answers 0, as do strikes that never could do harm.
    uintptr_t g_rolls[3] = {}, g_miss = 0;
    // The same number where a set of the attacker's adds damage of its own (ENG 005321EB): nine tenths of it in yellow (`push
    // 0FFFFFF00h`), then a tenth in the set's color.
    uintptr_t g_setColor = 0;

    constexpr const char* kColor = "3B CF 1B C0 25 00 FF 00 00 05 00 00 FF FF 8B 55 20 8B 4D 1C 6A 00 56 6A 00 52 51 50 6A 06";
    constexpr const char* kNoDamage = "8B 4C 24 10 8B 11 8B 0D ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 84 C0 0F 85 9E 02 00 00 8B 45 10 3D 18 02 00 00";
    constexpr const char* kFirstRoll = "DB 44 24 24 D8 0D ?? ?? ?? ?? D8 5C 24 30 DF E0 F6 C4 41 0F 84 ?? ?? ?? ?? 8B 94 24 28 02 00 00 83 7A";
    constexpr const char* kSecondRoll = "0F 85 ?? ?? ?? ?? 81 7B 10 BD 00 00 00 0F 85 ?? ?? ?? ?? 8B 55 04 81 7A 10 BC 00 00 00 0F 84 ?? ?? ?? ?? E9";
    constexpr const char* kSetColor = "6A 00 52 8B 55 20 6A 00 52 50 68 00 FF FF FF 6A 06";
    const Sig::Entry kSigs[] = {
        {"damageNumberColor", kColor, 14, Sig::Take::Match, &g_color},
        {"strikeNoDamage", kNoDamage, 0, Sig::Take::Match, &g_noDamage},
        {"strikeFirstRoll", kFirstRoll, 19, Sig::Take::Match, &g_rolls[0]},
        {"strikeSecondRoll", kSecondRoll, 13, Sig::Take::Match, &g_rolls[1]},
        {"strikeSecondRollEnd", kSecondRoll, 35, Sig::Take::Match, &g_rolls[2]},
        {"strikeMissed", kFirstRoll, 21, Sig::Take::Rel32, &g_miss},
        {"setNumberColor", kSetColor, 10, Sig::Take::Match, &g_setColor},
    };

    // The creature fields used here, beside those of cCreature.
    constexpr size_t kId = 0x0C, kPlaceX = 0x1C, kPlaceY = 0x20, kLinked = 0x1EC;
    // The strike's record: what it did of each kind (words), and the kind of a blow that is no weapon's, 17 the poison's own.
    constexpr size_t kKinds = 0x0C, kSource = 0x18;
    constexpr uint32_t kPoisonTick = 17;

    template <class T>
    T at(const void* object, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(object) + offset, sizeof(value));
        return value;
    }

    // Whom the last strike that missed was for. Game thread, as all of this.
    const void* g_missed = nullptr;

    // Physical, fire, magic, poison.
    constexpr uint32_t kKindColors[] = {0xFFFFFF00, 0xFFFF9020, 0xFF70B0FF, 0xFF70E030};

    // Two thirds of the way to a light grey.
    uint32_t paler(uint32_t color)
    {
        uint32_t out = color & 0xFF000000;
        for (int shift = 0; shift < 24; shift += 8)
        {
            out |= ((((color >> shift) & 0xFF) + 2 * 0xD8) / 3) << shift;
        }
        return out;
    }

    // Whether the blow is the local hero's own, or his horse's.
    bool ours(uint32_t attacker)
    {
        cObjectManager* objects = cObjectManager::instance();
        cCreature* hero = objects ? objects->hero() : nullptr;
        if (!hero || !attacker || at<uint32_t>(hero, kId) == attacker)
        {
            return true;
        }
        cCreature* other = objects->creature(attacker);
        return other && at<uint32_t>(other, kLinked) == at<uint32_t>(hero, kId);
    }

    // The number over an enemy is in as many parts as the blow has kinds of damage, each in its color.
    uint32_t __cdecl numberColor(uint32_t color, const void*, const void* record, uint32_t attacker)
    {
        if (!Config::ui.damageColors || color != 0xFFFFFF00 || !record)
        {
            return color;
        }
        const bool own = ours(attacker);
        FloatingTexts::Part parts[std::size(kKindColors)];
        size_t count = 0;
        const bool poisonTick = at<uint32_t>(record, kSource) == kPoisonTick;
        for (size_t i = 0; i < std::size(kKindColors); ++i)
        {
            const uint32_t weight = poisonTick ? i == 3 : at<uint16_t>(record, kKinds + 2 * i);
            if (weight)
            {
                parts[count++] = {weight, own ? kKindColors[i] : paler(kKindColors[i])};
            }
        }
        return count > 1 ? FloatingTexts::inParts(parts, count) : count == 1 ? parts[0].color : own ? color : paler(color);
    }

    // In place of the `push 0FFFFFF00h`: five words are on the stack already, the record under them.
    __declspec(naked) void setColorCall()
    {
        __asm
        {
            mov eax, [esp]
            push eax
            mov ecx, [esp + 0x2C]
            push dword ptr [ebx + 8]
            push ecx
            push ebp
            push 0xFFFFFF00
            call numberColor
            add esp, 0x10
            mov [esp + 4], eax
            ret
        }
    }

    __declspec(naked) void colorStub()
    {
        __asm
        {
            mov ecx, [esp + 0x10]
            push dword ptr [ebx + 8]
            push ecx
            push ebp
            push eax
            call numberColor
            add esp, 0x10
            mov edx, [ebp + 0x20]
            mov ecx, [ebp + 0x1C]
            jmp dword ptr [g_colorBack]
        }
    }

    // Only the hero's own misses and those of the blows at him: a big fight would be full of the others'.
    void __cdecl noDamage(const void* struck, uint32_t attacker)
    {
        if (g_missed == struck && (ours(at<uint32_t>(struck, kId)) || (attacker && ours(attacker))))
        {
            FloatingTexts::miss(at<int32_t>(struck, kPlaceX), at<int32_t>(struck, kPlaceY));
        }
        g_missed = nullptr;
    }

    __declspec(naked) void noDamageStub()
    {
        __asm
        {
            pushad
            push dword ptr [ebx + 8]
            push ebp
            call noDamage
            add esp, 8
            popad
            mov ecx, [esp + 0x10]
            mov edx, [ecx]
            jmp dword ptr [g_noDamageBack]
        }
    }

    // Where the rolls' jumps go now; the end they go to sets eax itself.
    __declspec(naked) void missStub()
    {
        __asm
        {
            mov eax, [ebp + 4]
            mov dword ptr [g_missed], eax
            jmp dword ptr [g_miss]
        }
    }

    // The hero's life after his last step: what is more at the next one was given to him in between. (What he gets back by
    // himself is in the step.)
    struct Life
    {
        const void* hero;
        int32_t health, most;
        int32_t won;                // and has not shown yet
        ULONGLONG since;
    } g_life{};

    void beforeStep(cCreature* hero)
    {
        // A weapon that steals life gives a little with each blow: added up for a second.
        constexpr ULONGLONG kTogether = 1000;
        const int32_t won = hero->health - g_life.health;
        const ULONGLONG now = GetTickCount64();
        if (g_life.hero != hero || g_life.most != hero->maxHealth || g_life.health <= 0)
        {
            g_life.won = 0;             // another game, a new level, a rise from the dead
            return;
        }
        if (won > 0)
        {
            g_life.since = g_life.won ? g_life.since : now;
            g_life.won += won;
        }
        if (g_life.won > 0 && (g_life.won >= hero->maxHealth / 20 || now - g_life.since >= kTogether))
        {
            FloatingTexts::healing(hero->x, hero->y, static_cast<uint32_t>(g_life.won));
            g_life.won = 0;
        }
    }

    void afterStep(cCreature* hero)
    {
        g_life.hero = hero;
        g_life.health = hero->health;
        g_life.most = hero->maxHealth;
    }

    bool jumpTo(uintptr_t site, size_t size, void (*stub)())
    {
        uint8_t code[16] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(stub) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }
}

void DamageNumbers::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Damage numbers: the strike is not as expected, they stay as the game has them");
        return;
    }
    // The three jumps: `je` and `jne` (two bytes before their distance), `jmp` (one).
    bool misses = true;
    for (size_t i = 0; i < std::size(g_rolls); ++i)
    {
        const uintptr_t distance = g_rolls[i] + (i == 2 ? 1 : 2);
        const uint32_t was = static_cast<uint32_t>(g_miss - (distance + 4));
        misses = Patch::imm32(distance, was, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&missStub) - (distance + 4))) && misses;
    }
    g_noDamageBack = g_noDamage + 6;
    misses = jumpTo(g_noDamage, 6, &noDamageStub) && misses;
    g_colorBack = g_color + 6;
    const bool colors = jumpTo(g_color, 6, &colorStub);
    uint8_t call[5] = {0xE8};
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&setColorCall) - (g_setColor + sizeof(call)));
    std::memcpy(call + 1, &rel, sizeof(rel));
    const bool sets = Patch::write(g_setColor, call, sizeof(call));
    HeroStep::before(&beforeStep);
    HeroStep::after(&afterStep);
    LOG("Damage numbers: misses {}, colors {}, with a set's own damage {}", misses ? "on" : "off", colors ? "on" : "off", sets ? "on" : "off");
}
