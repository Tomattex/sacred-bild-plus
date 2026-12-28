#include "game/voice_events.h"

#include "dice.h"
#include "game/language.h"
#include "game/sound_events.h"
#include "game/sound_names.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace
{
    // cMSS::receive_event (ENG 0067A7A0, thiscall, ret 28h): the sound system's events, a kind, a sub-kind and eight values.
    // Sacred Gear finds it by its first bytes, in memory where the exe is encrypted on disk, so it is looked into after them:
    // `mov ebp, ecx; je leave; lea ecx, [ebp+60h]; test ecx, ecx` (ENG 0067A7C6), the arguments at [esp+0D8h] there.
    struct Event
    {
        uint32_t kind, sub, a, b, c, d, e, f, g, h;
    };
    constexpr size_t kLookedOver = 5;
    uintptr_t g_eventLook = 0, g_eventGoOn = 0, g_eventLeave = 0;
    uintptr_t g_receiveEvent = 0;
    Sacred::Cdecl<void*()> g_sound{};           // the sound system (ENG 006770E0)

    // Whether the hero is out of a fight, as the game asks before its own comments on places (ENG 00678F80).
    Sacred::Thiscall<uint8_t(void* sound)> g_noFight{};

    // The scripts' RejectQuest (ENG 00696060, thiscall): a roll over REJECTNQ<class>01 to 11 for the classes 1 to 7.
    Sacred::Thiscall<void(void* sound)> g_reject{};
    decltype(g_reject)::Ptr g_origReject = nullptr;

    // The comment on foes in flight (ENG 0068E36B): the class - 1 in eax, the roll of 15 in edx, `cmp eax, 6; ja` past it.
    // From ENG 0068E8BA on, a sound's id in esi is played with the comment's own tests and waits.
    uintptr_t g_fleeJump = 0, g_fleeNone = 0, g_fleePlay = 0;

    // The mark of a boss or a champion (ENG 0059440A) for the events of its steps: `mov dx, [ebp+2B7h]; mov ecx, [ebp+0Ch]; and
    // edx, 4000h; push 0; dec dx; push 0; neg dx; ...; sbb edx, edx; ...; inc edx`: 0 for both, meant to be 1 for one of them.
    uintptr_t g_bossMark = 0;

    // NOWEAPON's event in the strike (ENG 0056DF73): edi holds the struck creature at +4.
    uintptr_t g_weaponCall = 0;

    // ENEMYTYPE's test for deserters (ENG 00686946, `call text` with an object's id in place of a text's number): it looks
    // for "desertiert" in what comes back.
    uintptr_t g_deserterCall = 0;
    Sacred::Thiscall<const void*(void* texts, uint32_t number)> g_text{};
    Sacred::Thiscall<uint32_t(void* object)> g_nameNumber{};      // sdk_REFKEY (ENG 0044A1C0)

    // Whether a creature type is of a class of Creature.pak's; 5 are the undead (ENG 00426A80, thiscall on the types).
    Sacred::Thiscall<uint8_t(void* types, int32_t type)> g_undead{};
    Sacred::Global<void*> g_types{};

    const Sig::Entry kSigs[] = {
        {"soundEventLook", "8B E9 0F 84 ?? ?? ?? ?? 8D 4D 60 85 C9 89 4C 24 1C 74 ?? E8 ?? ?? ?? ?? 8B 8C 24 D8 00 00 00 83 CB FF", 8,
            Sig::Take::Match, &g_eventLook},
        {"soundEventLeave", "8B E9 0F 84 ?? ?? ?? ?? 8D 4D 60 85 C9 89 4C 24 1C 74 ?? E8 ?? ?? ?? ?? 8B 8C 24 D8 00 00 00 83 CB FF", 4,
            Sig::Take::Rel32, &g_eventLeave},
        {"soundReceiveEventCall", "6A 04 68 CB 00 00 00 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? D9 44 24 1C", 17, Sig::Take::Rel32,
            &g_receiveEvent},
        {"rejectQuestLine", "A0 ?? ?? ?? ?? 56 84 C0 8B F1 0F 85 ?? ?? ?? ?? A0 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 8A 46 11 84 C0 0F 85 "
            "?? ?? ?? ?? 8A 86 89 00 00 00 84 C0 0F 85 ?? ?? ?? ?? 66 83 BE 9C 06 00 00 01 0F 84 ?? ?? ?? ?? 66 83 BE 82 00 00 00 00 0F 84", 0, Sig::Take::Match, &g_reject},
        {"soundNoFight", "8B CD E8 ?? ?? ?? ?? 3C 01 0F 85 ?? ?? ?? ?? 6A 01 68 00 00 24 42 68 00 00 96 43 68 CC 00 00 00", 3,
            Sig::Take::Rel32, &g_noFight},
        {"fleeCommentJump", "33 C0 66 8B 83 42 AF 00 00 48 83 F8 06 0F 87 86 06 00 00", 13, Sig::Take::Match, &g_fleeJump},
        {"fleeCommentNone", "33 C0 66 8B 83 42 AF 00 00 48 83 F8 06 0F 87 86 06 00 00", 15, Sig::Take::Rel32, &g_fleeNone},
        {"fleeCommentPlay", "66 83 BB E0 B7 00 00 FF 0F 85 ?? ?? ?? ?? 56 8B CB E8 ?? ?? ?? ?? 84 C0 0F 85 ?? ?? ?? ?? 56 C6 44 24 6C 10",
            0, Sig::Take::Match, &g_fleePlay},
        {"bossMark", "66 8B 95 B7 02 00 00 8B 4D 0C 81 E2 00 40 00 00 6A 00 66 4A 6A 00 66 F7 DA", 0, Sig::Take::Match, &g_bossMark},
        {"noWeaponEvent", "6A 04 68 CB 00 00 00 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? D9 44 24 1C", 16, Sig::Take::Match,
            &g_weaponCall},
        {"soundSystem", "6A 04 68 CB 00 00 00 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? D9 44 24 1C", 10, Sig::Take::Rel32, &g_sound},
        {"deserterText", "8B 54 24 34 8B 82 A8 0D 00 00 50 E8 ?? ?? ?? ?? 8B C8 E8", 18, Sig::Take::Match, &g_deserterCall},
        {"textByNumber", "8B 54 24 34 8B 82 A8 0D 00 00 50 E8 ?? ?? ?? ?? 8B C8 E8", 19, Sig::Take::Rel32, &g_text},
        {"creatureUndead", "8B 54 24 04 85 D2 7E 3A 81 FA 60 7E 00 00 7D 32 C1 E2 07 33 C0 53 66 8B 44 0A 1A 8B 89 08 30 56 00 8D 14 C5 "
            "00 00 00 00 2B D0 8D 14 52 8D 04 50 33 D2 8A 5C 41 04 80 FB 05", 0, Sig::Take::Match, &g_undead},
        {"objectNameNumber", "53 52 8B C8 E8 ?? ?? ?? ?? 50 8B 44 24 78 50 6A 5C 6A 09", 5, Sig::Take::Rel32, &g_nameNumber},
        {"creatureTypes", "8B 47 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 84 C0 75 0D 81 7F 10 57 07 00 00", 5, Sig::Take::Abs32,
            &g_types},
    };

    // The sound system's fields: what the hero's lines go by.
    template <class T>
    T field(void* sound, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(sound) + offset, sizeof(value));
        return value;
    }
    uint32_t heroType(void* sound) { return field<uint16_t>(sound, 0xAF42); }
    bool inFight(void* sound) { return g_noFight(sound) != 1; }

    const char* heroVoice(void* sound)
    {
        // By the hero's type: 1 Seraphim, 2 Gladiator, 3 Battle Mage, 4 Dark Elf, 5 Wood Elf, 6 and 7 Vampiress, 8 Dwarf,
        // 9 Daemon.
        constexpr const char* kVoices[] = {nullptr, "SERA", "GLAD", "MAGE", "DELF", "HELF", "VAMP", "VAMP", "DWARF", "DEMON"};
        const uint32_t type = heroType(sound);
        return type < std::size(kVoices) ? kVoices[type] : nullptr;
    }

    // Plays at the hero, as the game's own comments do.
    bool say(void* sound, const char* line)
    {
        return SoundNames::play(sound, line, field<uint32_t>(sound, 0x8C), field<uint16_t>(sound, 0xAF40));
    }

    using Dice::roll;

    // Lines that wait for silence.
    struct Waiting
    {
        std::string line;
        ULONGLONG from;
        ULONGLONG until;
        bool alone;     // dropped if somebody speaks as its time comes
    };
    std::vector<Waiting> g_waiting;

    void sayLater(std::string line, ULONGLONG in, ULONGLONG within, bool alone = false)
    {
        const ULONGLONG now = GetTickCount64();
        g_waiting.push_back({std::move(line), now + in, now + in + within, alone});
    }

    void askCompanion(void* sound);
    void tavern(void* sound);

    void afterUpdate(void* sound)
    {
        askCompanion(sound);
        tavern(sound);
        if (g_waiting.empty())
        {
            return;
        }
        const ULONGLONG now = GetTickCount64();
        const bool speaks = SoundNames::lineSounds(sound);
        for (size_t i = 0; i < g_waiting.size(); ++i)
        {
            const Waiting& w = g_waiting[i];
            if (now < w.from)
            {
                continue;
            }
            if (now > w.until || (speaks && w.alone))
            {
                g_waiting.erase(g_waiting.begin() + static_cast<ptrdiff_t>(i));
                return;
            }
            if (!speaks)
            {
                const std::string line = w.line;
                g_waiting.erase(g_waiting.begin() + static_cast<ptrdiff_t>(i));
                say(sound, line.c_str());
            }
            return;     // one after the other
        }
    }

    std::string numbered(const char* format, int number, const char* who)
    {
        char line[64];
        std::snprintf(line, sizeof(line), format, number, who);
        return line;
    }

    // Quests done: (9, 42h), 1 for a main quest.
    void questDone(void* sound, bool main)
    {
        const char* voice = heroVoice(sound);
        if (voice && (main || roll(2) == 0))
        {
            // After the last talk's window; a main quest's next scene often has words of its own.
            sayLater(numbered("QUESTSOLVED%02d_%s", 1 + roll(6), voice), main ? 2500 : 1200, main ? 500 : 12000, main);
        }
    }

    // A man's, a woman's or no voice, by the creature's type.
    struct Types
    {
        uint16_t first, last;
    };
    constexpr Types kWomen[] = {{1, 1}, {4, 7}, {82, 82}, {105, 105}, {108, 108}, {132, 134}, {176, 177}, {216, 219}, {227, 228},
        {233, 233}, {259, 259}, {304, 306}, {309, 309}, {311, 311}, {314, 314}, {316, 316}, {318, 321}, {324, 327}, {364, 364},
        {645, 651}, {657, 663}, {672, 679}, {685, 687}, {691, 691}, {693, 695}, {697, 699}};
    constexpr Types kMen[] = {{2, 3}, {8, 8}, {78, 79}, {104, 104}, {171, 175}, {220, 221}, {225, 226}, {232, 232}, {239, 244},
        {257, 257}, {260, 260}, {272, 303}, {307, 308}, {310, 310}, {312, 313}, {315, 315}, {317, 317}, {322, 323}, {328, 328},
        {356, 357}, {640, 644}, {652, 656}, {665, 671}, {680, 684}, {688, 690}, {692, 692}, {696, 696}, {700, 700}};

    template <size_t n>
    bool among(const Types (&types)[n], uint32_t type)
    {
        return std::any_of(std::begin(types), std::end(types), [type](const Types& t) { return type >= t.first && type <= t.last; });
    }

    // A companion's line of the family, if it follows the hero and has a human voice.
    void companionSays(void* sound, uint32_t object, const char* family)
    {
        auto* manager = Sacred::cObjectManager::instance();
        Sacred::cCreature* creature = manager ? manager->creature(object) : nullptr;
        if (!creature || creature->health <= 0 || SoundNames::lineSounds(sound))
        {
            return;
        }
        // +1F4h: 4 follows the hero (a script's), 100h was hired.
        const uint32_t flags = *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(creature) + 0x1F4);
        const bool woman = among(kWomen, creature->type), man = among(kMen, creature->type);
        if (!(flags & 0x104) || (!woman && !man))
        {
            return;
        }
        char line[64];
        std::snprintf(line, sizeof(line), "%s_HIRELING_%s%02d", woman ? "FEMNQ" : "NQ_MALE", family, 1 + roll(4));
        SoundNames::play(sound, line, field<uint32_t>(sound, 0x8C), object & 0xFFFF);
    }

    // Taverns: the game has music for them, which no sector of the world names, so what tells one is its innkeeper near the
    // hero (type 696; a tile is about 54 units).
    constexpr uint32_t kInnkeeper = 696;
    constexpr int32_t kNear = 330, kAway = 600;
    constexpr int kFirstTavernLine = 47, kTavernLines = 8;
    constexpr ULONGLONG kTavernRestMs = 10 * 60 * 1000;
    struct TavernCompanion
    {
        uint16_t type;
        int line;
        const char* voice;
    };
    constexpr TavernCompanion kTavernCompanions[] = {
        {698, 47, "SHVILYA"}, {699, 47, "SHVILYA"}, {224, 47, "SHVILYA"}, {83, 48, "SHWILBUR"}, {697, 49, "SHSHAREEFA"},
        {322, 50, "SHVALOR"}, {77, 51, "SHGLUBBA"}, {83, 52, "SHWILBUR"}, {83, 53, "SHWILBUR"}, {697, 54, "SHSHAREEFA"},
    };

    // The sound system's record of the nearest creature of a type: it keeps one for each near the hero (two lists of 88h bytes
    // each from +0DA4h, 32 and 256 long: the flags, the id, the type, at +14h how far it is), a follower's flag is 2.
    struct Heard
    {
        int32_t distance = INT32_MAX;
        bool follows = false;
    };
    Heard heard(void* sound, uint32_t type)
    {
        struct List
        {
            size_t offset;
            size_t count;
        };
        Heard nearest;
        for (const List& list : {List{0xDA4, 32}, List{0x1EA4, 256}})
        {
            for (size_t i = 0; i < list.count; ++i)
            {
                const size_t at = list.offset + i * 0x88;
                const uint32_t id = field<uint32_t>(sound, at + 4);
                if (id == 0 || id == 0xFFFFFFFF || field<uint32_t>(sound, at + 8) != type)
                {
                    continue;
                }
                const int32_t distance = field<int32_t>(sound, at + 0x14);
                nearest.distance = std::min(nearest.distance, distance);
                nearest.follows = nearest.follows || (field<uint8_t>(sound, at) & 2) != 0;
            }
        }
        return nearest;
    }

    void tavern(void* sound)
    {
        static ULONGLONG s_next = 0, s_last = 0;
        static bool s_inside = true;        // a game loaded in a tavern starts without a word
        const ULONGLONG now = GetTickCount64();
        if (now < s_next)
        {
            return;
        }
        s_next = now + 500;
        const int32_t distance = heroType(sound) ? heard(sound, kInnkeeper).distance : 0;
        const bool before = s_inside;
        s_inside = before ? distance < kAway : distance < kNear;
        if (before || !s_inside || inFight(sound) || (s_last != 0 && now - s_last < kTavernRestMs))
        {
            return;
        }
        const char* voice = heroVoice(sound);
        if (!voice)
        {
            return;
        }
        // A companion's line goes with the hero's of the same number.
        std::vector<const TavernCompanion*> companions;
        for (const TavernCompanion& c : kTavernCompanions)
        {
            if (heard(sound, c.type).follows)
            {
                companions.push_back(&c);
            }
        }
        const TavernCompanion* companion = companions.empty() ? nullptr : companions[static_cast<size_t>(roll(static_cast<int>(
            companions.size())))];
        const std::string line = numbered("SFX_LOC%02d_SC%s", companion ? companion->line : kFirstTavernLine + roll(kTavernLines),
            voice);
        const bool hero = SoundNames::known(line.c_str());      // the Dwarf has none
        if (hero)
        {
            sayLater(line, 1500, 15000);
        }
        if (companion)
        {
            sayLater(numbered("SFX_LOC%02d_%s", companion->line, companion->voice), hero ? 2200 : 1500, 20000);
        }
        if (hero || companion)
        {
            s_last = now;
        }
    }

    constexpr uint32_t kNoWeapon = 0xCB;
    bool g_struckUndead = false;        // of the next NOWEAPON

    // A companion that may have to speak: the game's own line for it, if it has one, starts with the event.
    struct Asked
    {
        uint32_t object = 0;
        const char* family = nullptr;
    };
    Asked g_asked;

    void askCompanion(void* sound)
    {
        if (g_asked.family)
        {
            const Asked asked = std::exchange(g_asked, {});
            companionSays(sound, asked.object, asked.family);
        }
    }

    // Each event before the game takes it; true if it is done with. It runs under the caller's locks, the lines wait for the
    // sound system's next frame.
    bool __cdecl look(void* sound, const Event* event)
    {
        const Event& e = *event;
        if (e.kind == 8 && e.sub == 0x11)
        {
            g_asked = {e.a, "EQUIPINVALID"};        // a weapon refused
        }
        else if (e.kind == 8 && e.sub == 0x10 && (e.b < 41 || e.b >= 70))
        {
            g_asked = {e.a, e.b < 41 ? "EQUIPINVALID" : "EQUIPVALID"};      // a worse and a better one
        }
        else if (e.kind == 9 && e.sub == 0x5C && e.c != 0 && !SoundNames::lineSounds(sound))
        {
            g_asked = {e.c, "ONCLICK"};             // (type, name, object)
        }
        else if (e.kind == 9 && e.sub == 0x42)
        {
            questDone(sound, e.a != 0);
        }
        else if (e.kind == 9 && e.sub == 0x43)
        {
            SoundEvents::questFailed();
        }
        else if (e.kind == 9 && e.sub == kNoWeapon)
        {
            // The comments' clock (+B7E8h) lets it through once in 400 s, whatever the line.
            const char* voice = std::exchange(g_struckUndead, false) ? heroVoice(sound) : nullptr;
            if (voice && field<double>(sound, 0xB7E8) >= 400.0)
            {
                sayLater(std::string("NOWEAPONUNDEAD_") + voice, 0, 1000);
                const double none = 0.0;
                std::memcpy(static_cast<uint8_t*>(sound) + 0xB7E8, &none, sizeof(none));
                return true;
            }
        }
        return false;
    }

    __declspec(naked) void lookStub()
    {
        __asm
        {
            pushad
            lea eax, [esp + 0xD8 + 32]
            push eax
            push ebp
            call look
            add esp, 8
            test al, al
            popad
            jnz done
            lea ecx, [ebp + 0x60]
            test ecx, ecx
            jmp dword ptr [g_eventGoOn]
        done:
            jmp dword ptr [g_eventLeave]
        }
    }

    void __fastcall reject(void* sound, void* edx)
    {
        g_origReject(sound, edx);
        const uint32_t type = heroType(sound);
        if ((type == 8 || type == 9) && field<uint16_t>(sound, 0x82) != 0)
        {
            say(sound, type == 8 ? numbered("REJECTNQDWARF%02d%s", 1 + roll(10), "").c_str() :
                numbered("REJECTNQDEMON%02d%s", 1 + roll(11), "").c_str());
        }
    }

    // The id of a line on a foe's flight for the Dwarf (7, the class - 1) and the Daemon (8).
    uint32_t __cdecl fleeLine(uint32_t index, uint32_t roll15)
    {
        if (index != 7 && index != 8)
        {
            return 0;
        }
        return SoundNames::id(numbered("ENEMYFLEES%02d_%s", 1 + static_cast<int>(roll15 % 5), index == 7 ? "DWARF" : "DEMON").c_str());
    }

    __declspec(naked) void fleeOthers()
    {
        __asm
        {
            push edx
            push eax
            call fleeLine
            add esp, 8
            test eax, eax
            jz none
            mov esi, eax
            jmp dword ptr [g_fleePlay]
        none:
            jmp dword ptr [g_fleeNone]
        }
    }

    // In place of the call that posts NOWEAPON: whom the hero struck.
    void __cdecl noteStruck(const Sacred::cObject* struck)
    {
        g_struckUndead = struck && g_undead(*g_types, static_cast<int32_t>(struck->type)) != 0;
    }

    __declspec(naked) void weaponEvent()
    {
        __asm
        {
            push ecx
            push dword ptr [edi + 4]
            call noteStruck
            add esp, 4
            pop ecx
            jmp dword ptr [g_receiveEvent]
        }
    }

    // The game's wide string.
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* capacity;
    };

    // In place of the text of an object's id: the word the game looks for where the soldier's name is a deserter's.
    const void* __fastcall deserterText(void* texts, void*, uint32_t object)
    {
        constexpr uint32_t kDeserters[] = {0x9D74D, 0x60F8B488};    // "Deserting Soldier", "Deserting Mascarell Soldier"
        static constexpr wchar_t kWord[] = L"desertiert";
        static const String s_word{kWord, kWord + std::size(kWord) - 1, kWord + std::size(kWord) - 1};
        auto* manager = Sacred::cObjectManager::instance();
        Sacred::cObject* soldier = manager ? manager->object(object) : nullptr;
        const auto* name = soldier ? static_cast<const String*>(g_text(texts, g_nameNumber(soldier))) : nullptr;
        if (!name || !name->begin)
        {
            static const String s_none{kWord, kWord, kWord};
            return &s_none;
        }
        const std::wstring shown(name->begin, name->end);
        for (uint32_t id : kDeserters)
        {
            if (!shown.empty() && shown == Language::text(id))
            {
                return &s_word;
            }
        }
        return name;
    }

    bool markBosses()
    {
        // dx = the bit 80000h of +1F4h (a boss) as 8; less one, twice itself: a carry only without it. So 1 for a boss and 0 for
        // a champion.
        constexpr uint8_t kBefore[] = {0x66, 0x8B, 0x95, 0xB7, 0x02, 0x00, 0x00, 0x8B, 0x4D, 0x0C, 0x81, 0xE2, 0x00, 0x40, 0x00, 0x00,
            0x6A, 0x00, 0x66, 0x4A, 0x6A, 0x00, 0x66, 0xF7, 0xDA};
        uint8_t code[sizeof(kBefore)];
        std::memcpy(code, reinterpret_cast<const void*>(g_bossMark), sizeof(code));
        if (std::memcmp(code, kBefore, sizeof(code)) != 0)
        {
            return false;
        }
        code[3] = 0xF6, code[4] = 0x01;                         // [ebp+1F6h]
        code[12] = 0x08, code[13] = 0x00;                       // and edx, 8
        code[22] = 0x66, code[23] = 0x01, code[24] = 0xD2;      // add dx, dx
        return Patch::write(g_bossMark, code, sizeof(code));
    }
}

void VoiceEvents::craftsman(const char* line)
{
    static ULONGLONG s_last = 0;
    const ULONGLONG now = GetTickCount64();
    if (!g_eventGoOn || now - s_last < 4000)
    {
        return;
    }
    void* sound = g_sound();
    if (sound && !SoundNames::lineSounds(sound) && say(sound, line))
    {
        s_last = now;
    }
}

void VoiceEvents::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Voice events: the sound system's code is not the expected one, some recorded lines stay unheard");
        return;
    }
    const bool events = Patch::verify(g_eventLook, {0x8D, 0x4D, 0x60, 0x85, 0xC9});
    if (events)
    {
        g_eventGoOn = g_eventLook + kLookedOver;
        uint8_t jump[kLookedOver] = {0xE9};
        const auto to = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&lookStub) - g_eventGoOn);
        std::memcpy(jump + 1, &to, sizeof(to));
        if (Patch::write(g_eventLook, jump, sizeof(jump)))
        {
            SoundNames::onUpdate(&afterUpdate);
        }
    }
    Patch::begin();
    Patch::hook(g_origReject, g_reject, &reject, "RejectQuest's line");
    Patch::commit();
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&fleeOthers) - (g_fleeJump + 6));
    const bool flee = Patch::value<int32_t>(g_fleeJump + 2, rel);
    const bool bosses = markBosses();
    const bool weapon = events && Patch::redirectCall(g_weaponCall, reinterpret_cast<const void*>(&weaponEvent));
    const bool deserters = Patch::redirectCall(g_deserterCall, reinterpret_cast<const void*>(&deserterText));
    LOG("Voice events: quests, companions and taverns {}, foes' flight {}, bosses {}, the undead {}, deserters {}",
        events ? "on" : "off", flee ? "on" : "off", bosses ? "on" : "off", weapon ? "on" : "off", deserters ? "on" : "off");
}
