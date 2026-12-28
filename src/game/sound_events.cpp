#include "game/sound_events.h"

#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace
{
    // The game's sounds by their numbers.
    constexpr uint32_t kDoorClosed = 331;               // and 332
    constexpr uint32_t kClick = 7000, kFailed = 7009, kRuneRead = 7011, kBookOpen = 7104, kWriting = 7117;

    Sacred::Cdecl<void*()> g_sound{};                   // the sound system (ENG 006770E0)
    // playSFX (ENG 00693510): the pitch and `pan` are 0.5 as recorded; a placed one sounds from an object, `reach` times as far as
    // others. Only the creatures and the doors near the hero have a place for it (ENG 006781D0); anything else is at volume 0.
    Sacred::Thiscall<uint32_t(void* sound, uint32_t id, uint32_t force, float pitch, float pan, uint32_t placed, uint32_t object, float reach,
        uint32_t loop, uint32_t a)> g_play{};

    void play(uint32_t id)
    {
        if (void* sound = g_sound())
        {
            g_play(sound, id, 0, 0.5f, 0.5f, 0, 0xFFFFFFFF, 1.0f, 0, 0);
        }
    }
    void playAt(uint32_t object, uint32_t id)
    {
        if (void* sound = g_sound())
        {
            g_play(sound, id, 0, 0.5f, 0.5f, 1, object, 1.0f, 0, 0);
        }
    }

    // The Daemon takes wing (ENG 00519AEA: the adder of the effects, 00582D50, thiscall on her stats, eight values: the effect 32h). Her
    // other forms make an object that sounds, DEMON_CAST; this one makes none.
    uintptr_t g_wingsCall = 0;
    Sacred::Thiscall<uint32_t(void* stats, uint32_t kind, uint32_t amount, float value, float seconds, uint32_t key, uint32_t net, uint32_t word,
        uint32_t forced)> g_addEffect{};
    uint32_t __fastcall wings(void* stats, void*, uint32_t kind, uint32_t amount, float value, float seconds, uint32_t key, uint32_t net, uint32_t word,
        uint32_t forced)
    {
        constexpr uint32_t kDaemonCast = 2122;
        const uint32_t added = g_addEffect(stats, kind, amount, value, seconds, key, net, word, forced);
        const Sacred::cCreature* daemon = nullptr;
        std::memcpy(&daemon, static_cast<const uint8_t*>(stats) + 4, sizeof(daemon));
        if (daemon)
        {
            playAt(daemon->id, kDaemonCast);
        }
        return added;
    }

    // True at most once in so many milliseconds.
    class Rest
    {
    public:
        explicit Rest(ULONGLONG ms) : m_ms(ms) {}
        bool over()
        {
            const ULONGLONG now = GetTickCount64();
            ULONGLONG next = m_next.load(std::memory_order_relaxed);
            return now >= next && m_next.compare_exchange_strong(next, now + m_ms, std::memory_order_relaxed);
        }

    private:
        const ULONGLONG m_ms;
        std::atomic<ULONGLONG> m_next{0};
    };

    uint32_t heroId()
    {
        auto* objects = Sacred::cObjectManager::instance();
        const Sacred::cCreature* hero = objects ? objects->hero() : nullptr;
        return hero ? hero->id : 0;
    }

    // --- Quests ---

    // The orange lines go to the interface as an event (ENG 008092F0, thiscall on its queue): `text` is a text's number, or a
    // string with the kind's top bit set. From the scripts' InfoPlayer (ENG 004AE350, its kinds 0 and 1) and a counted kill's
    // two lines (ENG 004AA630).
    struct Line
    {
        const void* vtable;
        uint32_t event, sub, kind, text;
    };
    Sacred::Thiscall<uint32_t(void* queue, const Line* line, uint32_t a, uint32_t b)> g_post{};
    uintptr_t g_infoCalls[2] = {}, g_killCalls[2] = {};
    constexpr uint32_t kNewObjective = 17642, kQuestFailed = 17656;
    Rest g_failRest{2500};

    uint32_t __fastcall postInfo(void* queue, void*, const Line* line, uint32_t a, uint32_t b)
    {
        const uint32_t text = line->text;
        const uint32_t posted = g_post(queue, line, a, b);
        if (text == kNewObjective)
        {
            play(kWriting);
        }
        else if (text == kQuestFailed)
        {
            SoundEvents::questFailed();
        }
        return posted;
    }

    uint32_t __fastcall postKill(void* queue, void*, const Line* line, uint32_t a, uint32_t b)
    {
        const uint32_t posted = g_post(queue, line, a, b);
        play(kWriting);
        return posted;
    }

    // --- The escape menu's entries (cUI_StaticText64, ENG 00754390): `mov edx, [ecx]; call [edx+4]`, the entry's command. ---

    uintptr_t g_entryCommand = 0;

    void __cdecl clicked() { play(kClick); }

    __declspec(naked) void entryStub()
    {
        __asm
        {
            push ecx
            call clicked
            pop ecx
            mov edx, [ecx]
            jmp dword ptr [edx + 4]
        }
    }

    // --- Fights ---

    // The struck creature's handler (ENG 005320D2), ebp the creature: `jne` past the sound of the blow and the cry for a damage
    // that is an effect's; the cry (ENG 0053214B) has its own roll and rests.
    uintptr_t g_effectJump = 0, g_cry = 0, g_noCry = 0;

    bool __cdecl criesOut(const Sacred::cCreature* creature)
    {
        // A zone hurts many times a second.
        struct Hurt
        {
            uint32_t id;
            ULONGLONG until;
        };
        static Hurt s_hurt[64];
        const ULONGLONG now = GetTickCount64();
        Hurt& hurt = s_hurt[creature->id % std::size(s_hurt)];
        if (hurt.id == creature->id && now < hurt.until)
        {
            return false;
        }
        hurt = {creature->id, now + 1000};
        return true;
    }

    __declspec(naked) void effectStub()
    {
        __asm
        {
            pushad
            push ebp
            call criesOut
            add esp, 4
            test al, al
            popad
            je silent
            jmp dword ptr [g_cry]
        silent:
            jmp dword ptr [g_noCry]
        }
    }

    // A strike without damage (ENG 005328B6 with a weapon, 00532882 with the fists), ebp the target: a sound of a list's group
    // (0 a miss, 2 a parry) of the weapon's type, or of the fists' list.
    Sacred::Thiscall<uint32_t(void* types, uint32_t weapon, uint32_t group, uint32_t a)> g_weaponSound{};    // ENG 00425EC0, ret 0Ch
    Sacred::Thiscall<uint32_t(void* types, uint32_t list, uint32_t group)> g_listSound{};
    uintptr_t g_parryCall = 0, g_fistCall = 0;
    constexpr uint32_t kMiss = 0;

    // Nothing in either hand to parry with.
    bool emptyHands(const uint8_t* creature)
    {
        uint32_t hands[2];
        std::memcpy(hands, creature + 0x1D4, sizeof(hands));
        return hands[0] == 0 && hands[1] == 0;
    }

    uint32_t __fastcall missOrParry(void* types, const uint8_t* target, uint32_t weapon, uint32_t group, uint32_t a)
    {
        const uint32_t miss = emptyHands(target) ? g_weaponSound(types, weapon, kMiss, a) : 0;
        return miss & 0xFFFF ? miss : g_weaponSound(types, weapon, group, a);
    }

    uint32_t __fastcall missOrParryFist(void* types, const uint8_t* target, uint32_t list, uint32_t group)
    {
        const uint32_t miss = emptyHands(target) ? g_listSound(types, list, kMiss) : 0;
        return miss & 0xFFFF ? miss : g_listSound(types, list, group);
    }

    __declspec(naked) void parryStub()
    {
        __asm
        {
            mov edx, ebp
            jmp missOrParry
        }
    }
    __declspec(naked) void fistStub()
    {
        __asm
        {
            mov edx, ebp
            jmp missOrParryFist
        }
    }

    // --- Things of the world ---

    // A door's click (ENG 0044BE1F), its trigger barred, the state in ax (bit 0 open), the door in esi, the event in edi (+8 who
    // sent it): `and eax, 0FFh`.
    uintptr_t g_barred = 0;
    Rest g_doorRest{900};

    void __cdecl tried(const Sacred::cObject* door, const uint32_t* event, uint32_t state)
    {
        if (!(state & 1) && event[2] != 0 && event[2] == heroId() && g_doorRest.over())
        {
            playAt(door->id, kDoorClosed + (GetTickCount() >> 4 & 1));
        }
    }

    __declspec(naked) void barredStub()
    {
        __asm
        {
            pushad
            push eax
            push edi
            push esi
            call tried
            add esp, 12
            popad
            and eax, 0xFF
            ret
        }
    }

    // A rune's use (ENG 005CD446), after the art is learned: the call that finds the reader's pack, esi the reader.
    uintptr_t g_learnedCall = 0, g_pack = 0;

    void __cdecl learned(const Sacred::cCreature* reader)
    {
        if (reader->id == heroId())
        {
            play(kRuneRead);
        }
    }

    __declspec(naked) void learnedStub()
    {
        __asm
        {
            pushad
            push esi
            call learned
            add esp, 4
            popad
            jmp dword ptr [g_pack]
        }
    }

    // --- The sound system ---

    // The creatures' idle noises (ENG 0069CB00), at the head of its loop: `mov ecx, [ebx+0AF2Ch]`. The list and the number of the
    // noise ([esp+10h], [esp+14h]) and its wait ([esp+4Ch], a double) are cleared before the loop only.
    uintptr_t g_noiseHead = 0;

    __declspec(naked) void noiseStub()
    {
        __asm
        {
            mov dword ptr [esp + 4 + 0x10], 0
            mov dword ptr [esp + 4 + 0x14], 0
            mov dword ptr [esp + 4 + 0x4C], 0
            mov dword ptr [esp + 4 + 0x50], 0x3FF00000
            mov ecx, [ebx + 0xAF2C]
            ret
        }
    }

    // A sound's volume by its distance (ENG 00678260, thiscall on the sound system, in esi here): `fld qword ptr [esp+28h]; fdiv
    // st, st(1)` after the volume is stored. A shot counts five times as far, which also made its middle five times as loud.
    uintptr_t g_curveEnd = 0;
    uintptr_t g_volume = 0;

    __declspec(naked) void curveStub()
    {
        __asm
        {
            push eax
            push ecx
            mov ecx, g_volume
            mov eax, [esi + 0x84]       // beside the listener; both are positive, so their bits compare as numbers
            cmp eax, [ecx]
            jge quieter
            mov [ecx], eax
        quieter:
            pop ecx
            pop eax
            fld qword ptr [esp + 4 + 0x28]
            fdiv st(0), st(1)
            ret
        }
    }

    constexpr const char* kStruck = "8B 0D ?? ?? ?? ?? 8B 16 52 E8 ?? ?? ?? ?? 84 C0 0F 85 8E 00 00 00 8B 44 24 48";
    constexpr const char* kParry = "6A 00 6A 00 6A 02 50 E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? E9";
    constexpr const char* kFist = "6A 00 6A 02 68 F6 01 00 00 E8 ?? ?? ?? ?? 50 E8";
    constexpr const char* kLearned = "E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 3B C3 0F 84 8F 00 00 00 8B 54 24 10 53 8B 4A 0C 51";
    constexpr const char* kInfoFirst = "89 9C 24 B0 01 00 00 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 84 24 F0 00 00 00";
    constexpr const char* kWings = "6A 32 E8 ?? ?? ?? ?? 8B 4C 24 50 8B 44 24 3C 81 E1 FF FF 00 00";
    const Sig::Entry kSigs[] = {
        {"soundUiSystem", "6A 04 68 CB 00 00 00 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? D9 44 24 1C", 10, Sig::Take::Rel32, &g_sound},
        {"daemonTakesWing", kWings, 2, Sig::Take::Match, &g_wingsCall},
        {"effectAdder", kWings, 3, Sig::Take::Rel32, &g_addEffect},
        {"soundPlay", "68 00 00 00 3F 68 00 00 00 3F 6A 00 68 63 1B 00 00 8B CD E8", 20, Sig::Take::Rel32, &g_play},
        {"infoLineFirst", kInfoFirst, 14, Sig::Take::Match, &g_infoCalls[0]},
        {"infoLineSecond", "C7 84 24 B0 01 00 00 01 00 00 00 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 84 24 84 00 00 00", 18,
            Sig::Take::Match, &g_infoCalls[1]},
        {"infoLinePost", kInfoFirst, 15, Sig::Take::Rel32, &g_post},
        {"killLineLast", "53 51 89 5C 24 54 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 44 24 3C C7 44 24 48 FF FF FF FF", 13,
            Sig::Take::Match, &g_killCalls[1]},
        {"menuEntryCommand", "8B 8E 98 00 00 00 85 C9 74 0D 8B 11 FF 52 04 5F 5E B0 01 5B C2 04 00", 10, Sig::Take::Match,
            &g_entryCommand},
        {"struckByEffect", kStruck, 16, Sig::Take::Match, &g_effectJump},
        {"struckCry", "8B 55 0C 8B 85 B0 03 00 00 6A 00 6A 02 52 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 43 08", 0, Sig::Take::Match,
            &g_cry},
        {"struckNoCry", kStruck, 18, Sig::Take::Rel32, &g_noCry},
        {"strikeParried", kParry, 7, Sig::Take::Match, &g_parryCall},
        {"weaponSound", kParry, 8, Sig::Take::Rel32, &g_weaponSound},
        {"fistParried", kFist, 9, Sig::Take::Match, &g_fistCall},
        {"listSound", kFist, 10, Sig::Take::Rel32, &g_listSound},
        {"doorBarred", "F6 C4 80 74 0F 25 FF 00 00 00 83 E0 01 D1 E0 89 47 04 EB 11", 5, Sig::Take::Match, &g_barred},
        {"runeLearned", kLearned, 0, Sig::Take::Match, &g_learnedCall},
        {"runeReadersPack", kLearned, 1, Sig::Take::Rel32, &g_pack},
        {"idleNoises", "8B D0 8B 8B 2C AF 00 00 C1 E2 04 03 D0 8B 84 D3 B4 0D 00 00", 2, Sig::Take::Match, &g_noiseHead},
        {"distanceVolume", "DD 44 24 28 D8 F1 D9 15 ?? ?? ?? ?? DD 44 24 28", 0, Sig::Take::Match, &g_curveEnd},
        {"distanceVolumeKept", "D9 1D ?? ?? ?? ?? EB 0A C7 05 ?? ?? ?? ?? 00 00 00 00 DD 44 24 28 D8 F1", 2, Sig::Take::Abs32, &g_volume},
    };

    bool callAt(uintptr_t site, size_t size, const void* target)
    {
        uint8_t code[8];
        std::memset(code, 0x90, sizeof(code));
        code[0] = 0xE8;
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }
    const char* onOff(bool on) { return on ? "on" : "off"; }
}

void SoundEvents::questFailed()
{
    if (g_play.address && g_failRest.over())
    {
        play(kFailed);
    }
}

void SoundEvents::mapOpened()
{
    if (g_play.address)
    {
        play(kBookOpen);
    }
}

void SoundEvents::click()
{
    if (g_play.address)
    {
        play(kClick);
    }
}

void SoundEvents::refused()
{
    if (g_play.address)
    {
        play(kFailed);
    }
}

void SoundEvents::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_play.address = 0;
        LOG("Sound events: the code is not the expected one, what was silent stays so");
        return;
    }
    const auto address = [](auto* function) { return reinterpret_cast<const void*>(function); };
    bool quests = true;
    for (uintptr_t site : g_infoCalls)
    {
        quests = Patch::redirectCall(site, address(&postInfo)) && quests;
    }
    // The line of a kill before the last lies a little before the last one's (the items' function has its like).
    g_killCalls[0] = g_killCalls[1] - 0xAF;
    for (uintptr_t site : g_killCalls)
    {
        quests = Patch::redirectCall(site, address(&postKill)) && quests;
    }
    const bool menu = callAt(g_entryCommand, 5, address(&entryStub));
    const auto cry = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&effectStub) - (g_effectJump + 6));
    const bool cries = Patch::value<int32_t>(g_effectJump + 2, cry);
    const bool misses = Patch::redirectCall(g_parryCall, address(&parryStub)) && Patch::redirectCall(g_fistCall, address(&fistStub));
    const bool doors = callAt(g_barred, 5, address(&barredStub));
    const bool runes = Patch::redirectCall(g_learnedCall, address(&learnedStub));
    const bool noises = callAt(g_noiseHead, 6, address(&noiseStub));
    const bool shots = callAt(g_curveEnd, 6, address(&curveStub));
    const bool flight = Patch::redirectCall(g_wingsCall, address(&wings));
    LOG("Sound events: the Daemon's flight {}", onOff(flight));
    LOG("Sound events: quests {}, the menu {}, cries at spells {}, misses {}, barred doors {}, runes read {}, each creature's "
        "own noises {}, far shots {}", onOff(quests), onOff(menu), onOff(cries), onOff(misses), onOff(doors), onOff(runes),
        onOff(noises), onOff(shots));
}
