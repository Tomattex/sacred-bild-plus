#include "game/music.h"

#include "config/game.h"
#include "dice.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace
{
    // The sound system's event of a quest done (ENG 0067E3DC): `test eax, eax; jne leave`, eax 0 for a side quest, 1 for the
    // main story's. A side quest's fanfare follows.
    uintptr_t g_doneTest = 0, g_doneSide = 0, g_doneLeave = 0;
    // Lets the music go to a part of its volume within so many seconds (ENG 006792A0, thiscall). The game brings it back itself:
    // when a voice has ended, and as the seconds at +0B7D8h run out after a fanfare.
    Sacred::Thiscall<void(void* sound, float seconds, float part)> g_fade{};
    // Plays a piece once over the music (ENG 00694FE0, thiscall).
    Sacred::Thiscall<uint32_t(void* sound, uint32_t id, uint32_t force, uint32_t a)> g_playOnce{};
    // The step of that change of volume (ENG 006794C0), at its end: over once both streams' speeds (+4, +0Ch) are at most
    // 0.001, which a fall's always are: `fld [ebp+4]; fcomp; pop edi; pop ebx; ...; mov [ebp], -1.0`.
    uintptr_t g_fadeOver = 0;
    // A fight's end (ENG 00697710): `mov ecx, eax; and ecx, 80000001h; jns $+5; dec ecx; or ecx, -2; inc ecx`, rand() % 2 as the
    // number of a list of jingles: 0 is empty, 1 has the first eight, 2 the others.
    uintptr_t g_overRoll = 0;
    // The turns of the music and the land's sounds (ENG 0069BD89): `fld qword ptr [ebx+0B7B8h]`, the seconds of this turn,
    // against 180; the phase in cx (3 the music, 2 the land's sounds), ebx the sound system.
    uintptr_t g_turnTime = 0;

    const Sig::Entry kSigs[] = {
        {"questDoneTest", "8B 84 24 E0 00 00 00 85 C0 0F 85 ?? ?? ?? ?? E8 ?? ?? ?? ?? 99 B9 03 00 00 00 F7 F9 66 39 8D 98 06 00 00", 7,
            Sig::Take::Match, &g_doneTest},
        {"questDoneLeave", "8B 84 24 E0 00 00 00 85 C0 0F 85 ?? ?? ?? ?? E8 ?? ?? ?? ?? 99 B9 03 00 00 00 F7 F9 66 39 8D 98 06 00 00",
            11, Sig::Take::Rel32, &g_doneLeave},
        {"musicFade", "68 00 00 00 3F 68 00 00 00 3F 8B CD E8 ?? ?? ?? ?? C7 85 D8 B7 00 00 00 00 00 00 C7 85 DC B7 00 00 00 00 14 40 85 "
            "F6 75 15 6A 00 6A 01 68 8D 19 00 00", 13, Sig::Take::Rel32, &g_fade},
        {"musicOnce", "85 F6 75 15 6A 00 6A 01 68 8D 19 00 00 8B CD E8", 16, Sig::Take::Rel32, &g_playOnce},
        {"musicFadeOver", "D9 45 04 D8 1D ?? ?? ?? ?? 5F 5B DF E0 F6 C4 41 74 17 D9 45 0C D8 1D ?? ?? ?? ?? DF E0 F6 C4 41 74 07 C7 45 00 "
            "00 00 80 BF", 0, Sig::Take::Match, &g_fadeOver},
        {"fightOverRoll", "8B C8 81 E1 01 00 00 80 79 05 49 83 C9 FE 41 D9 46 7C", 0, Sig::Take::Match, &g_overRoll},
        {"musicTurnTime", "DD 83 B8 B7 00 00 DC 1D ?? ?? ?? ?? DF E0 F6 C4 41 75 5E 66 83 F9 03", 0, Sig::Take::Match, &g_turnTime},
    };

    template <class T>
    T& field(void* sound, size_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<uint8_t*>(sound) + offset);
    }
    constexpr size_t kPhase = 0x698, kRegionMusic = 0x692, kFight = 0xAF4A, kTurn = 0xB7B8, kBackIn = 0xB7D8, kChanging = 0x64;
    constexpr uint16_t kLand = 2, kMusic = 3;

    void __cdecl storyDone(void* sound)
    {
        constexpr uint32_t kFirst = 6666;       // JINGLE_MAINQUEST_DONE01
        constexpr int kFanfares = 10;
        if (field<uint16_t>(sound, kPhase) == kMusic || field<uint8_t>(sound, kFight) == 1)
        {
            // As for a side quest's.
            g_fade(sound, 0.5f, 0.5f);
            field<double>(sound, kBackIn) = 5.0;
        }
        // A piece that is none of the side quests' fanfares would end the music's turn.
        const double turn = field<double>(sound, kTurn);
        g_playOnce(sound, kFirst + static_cast<uint32_t>(Dice::roll(kFanfares)), 1, 0);
        field<double>(sound, kTurn) = turn;
    }

    __declspec(naked) void doneStub()
    {
        __asm
        {
            test eax, eax
            je side
            cmp eax, 1
            jne leave_
            push ebp
            call storyDone
            add esp, 4
        leave_:
            jmp dword ptr [g_doneLeave]
        side:
            jmp dword ptr [g_doneSide]
        }
    }

    void __cdecl steady(void* sound)
    {
        constexpr uint32_t kCrossfade = 4;
        constexpr double kTurnOver = 200.0;
        constexpr ULONGLONG kAgainMs = 3000;    // if a piece could not be opened
        static ULONGLONG s_next = 0;
        const uint16_t phase = field<uint16_t>(sound, kPhase);
        if (phase == kMusic)
        {
            field<double>(sound, kTurn) = 0.0;
        }
        else if (phase == kLand && field<uint16_t>(sound, kRegionMusic) && !(field<uint32_t>(sound, kChanging) & kCrossfade))
        {
            const ULONGLONG now = GetTickCount64();
            if (now >= s_next)
            {
                s_next = now + kAgainMs;
                field<double>(sound, kTurn) = kTurnOver;
            }
        }
    }

    __declspec(naked) void turnStub()
    {
        __asm
        {
            pushad
            push ebx
            call steady
            add esp, 4
            popad
            fld qword ptr [ebx + 0xB7B8]
            ret
        }
    }

    bool callAt(uintptr_t site, size_t size, const void* target, uint8_t opcode)
    {
        uint8_t code[8];
        std::memset(code, 0x90, sizeof(code));
        code[0] = opcode;
        const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        return Patch::write(site, code, size);
    }
}

void Music::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Music: the sound system's code is not the expected one, the music stays as it was");
        return;
    }
    g_doneSide = g_doneTest + 8;
    const bool story = callAt(g_doneTest, 8, reinterpret_cast<const void*>(&doneStub), 0xE9);
    // pop edi; pop ebx; mov eax, [ebp+4]; or eax, [ebp+0Ch]; test eax, 7FFFFFFFh; jne $+9; mov dword ptr [ebp], -1.0: over once
    // both have arrived, where the game sets the speeds to 0.
    uint8_t over[] = {0x5F, 0x5B, 0x8B, 0x45, 0x04, 0x0B, 0x45, 0x0C, 0xA9, 0xFF, 0xFF, 0xFF, 0x7F, 0x75, 0x07, 0xC7, 0x45, 0x00, 0x00, 0x00,
        0x80, 0xBF, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    static_assert(sizeof(over) == 41);
    const bool fades = Patch::write(g_fadeOver, over, sizeof(over));
    // mov ecx, eax; and ecx, 1; inc ecx
    const uint8_t roll[] = {0x8B, 0xC8, 0x83, 0xE1, 0x01, 0x41, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    const bool fights = Patch::write(g_overRoll, roll, sizeof(roll));
    const bool turns = Config::game.steadyMusic && callAt(g_turnTime, 6, reinterpret_cast<const void*>(&turnStub), 0xE8);
    LOG("Music: the main story's fanfares {}, lower while somebody speaks {}, each fight's end {}, without pauses {}", story ? "on" : "off",
        fades ? "on" : "off", fights ? "on" : "off", turns ? "on" : "off");
}
