#include "game/sound_names.h"

#include "dice.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <windows.h>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>

namespace
{
    // getSndType (ENG 00676170), cdecl: the id of a sound by its name, compared without case with the game's sound
    // table (ENG 00964870, 6869 records {u32 id; char name[64]}, every name "SOUND_FX_..."); 0, and a line in the
    // game's own log, for a name the table lacks. Every way to a sound by its name goes through it: the lines by name
    // (00693FE0, which puts SOUND_FX_ before the name, 00692B70), the scripts' PlaySound (004A9730), PlayMusic
    // (004ADAA0) and PlayJingle (004ADD60), all of which play nothing for 0.
    Sacred::Cdecl<uint32_t(const char* name)> g_soundId{};
    decltype(g_soundId)::Ptr g_origSoundId = nullptr;

    // cMSS::playLine (ENG 00693FE0), ret 10h: a line by its name, SOUND_FX_ before it or not; one plays at a time, and
    // a name without "_SFX" in it stops the one that plays. The scripts' PlaySound outside a cutscene plays its sound so
    // (004A9B91), the heroes' remarks and battle cries and the companions' clicks too. Not 0 where it took the line.
    Sacred::Thiscall<uint32_t(void* sound, const char* name, uint32_t a, uint32_t speaker, uint32_t b)> g_playLine{};
    decltype(g_playLine)::Ptr g_origPlayLine = nullptr;

    // cMSS::update (ENG 0069B770), ret 4: the sound system's frame, in the menus and in the game.
    Sacred::Thiscall<void(void* sound, float seconds)> g_update{};
    decltype(g_update)::Ptr g_origUpdate = nullptr;

    const Sig::Entry kSigs[] = {
        {"getSndType", "53 8B 5C 24 08 56 57 33 FF BE ?? ?? ?? ?? 53 56 E8 ?? ?? ?? ?? 83 C4 08 85 C0 74", 0,
            Sig::Take::Match, &g_soundId},
        {"cMSS_playLine",
            "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 A0 ?? ?? ?? ?? 64 89 25 00 00 00 00 83 EC 2C 84 C0 56 57 8B F1", 0,
            Sig::Take::Match, &g_playLine},
        {"cMSS_update",
            "55 8B EC 83 E4 F8 6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 7C 53 56 8B F1 57 89 74 24 44 E8",
            0, Sig::Take::Match, &g_update},
    };

    constexpr char kPrefix[] = "SOUND_FX_";
    constexpr size_t kPrefixLength = sizeof(kPrefix) - 1;

    // The names as the code and the scripts write them, after SOUND_FX_ and without case, and the sounds they mean
    // (checked against the sound table: no wrong name is in it, every right one is). Found by OpenSacred (zarcsis), in
    // the scripts of all 20 campaign trees.
    struct Rename
    {
        const char* wrong;
        const char* right;
        uint16_t hundredths;    // a companion's line at a place: its length (s / 100, rounded up)
    };
    constexpr Rename kRenames[] = {
        // Wilbur's first click line (cMSS::receive_event's case 9/0x5C, ENG 0067EC99); his other three are named right.
        {"SFX_CLICKMYSH_WILBUR_1", "SFX_CLICKMYSHWILBUR_1", 0},
        // The quests' voice-overs cut short.
        {"HQ_3_3_NPC_AUFTRAG1_QZIEL", "HQ_3_3_NPC_AUFTRAG1_QZIEL_QSTART", 0},
        {"HQ_3_5_2_DELF_NPC_ZIEL_QOFF", "HQ_3_5_2_DELF_NPC_ZIEL_QOFFEN", 0},
        {"HQ_3_5_2_DELF_NPC_ZIEL_QSIE", "HQ_3_5_2_DELF_NPC_ZIEL_QSIEG", 0},
        {"HQ_3_5_2_GLAD_NPC_ZIEL_QOFF", "HQ_3_5_2_GLAD_NPC_ZIEL_QOFFEN", 0},
        {"HQ_3_5_2_GLAD_NPC_ZIEL_QSIE", "HQ_3_5_2_GLAD_NPC_ZIEL_QSIEG", 0},
        {"HQ_3_5_2_HELF_NPC_ZIEL_QOFF", "HQ_3_5_2_HELF_NPC_ZIEL_QOFFEN", 0},
        {"HQ_3_5_2_HELF_NPC_ZIEL_QSIE", "HQ_3_5_2_HELF_NPC_ZIEL_QSIEG", 0},
        {"HQ_3_5_2_MAGE_NPC_ZIEL_QOFF", "HQ_3_5_2_MAGE_NPC_ZIEL_QOFFEN", 0},
        {"HQ_3_5_2_MAGE_NPC_ZIEL_QSIE", "HQ_3_5_2_MAGE_NPC_ZIEL_QSIEG", 0},
        {"HQ_3_5_2_SERA_NPC_ZIEL_QOFF", "HQ_3_5_2_SERA_NPC_ZIEL_QOFFEN", 0},
        {"HQ_3_5_2_SERA_NPC_ZIEL_QSIE", "HQ_3_5_2_SERA_NPC_ZIEL_QSIEG", 0},
        {"HQ_3_5_2_VAMP_NPC_ZIEL_QOFF", "HQ_3_5_2_VAMP_NPC_ZIEL_QOFFEN", 0},
        {"HQ_3_5_2_VAMP_NPC_ZIEL_QSIE", "HQ_3_5_2_VAMP_NPC_ZIEL_QSIEG", 0},
        // The Dwarf's and the Daemon's own first words, named after the other classes' numbers.
        {"SCDWARF_AUDIO_3_4_1", "SCDWARF_AUDIO_1_1", 0},
        {"SCDWARF_AUDIO_3_4_2", "SCDWARF_AUDIO_2_1", 0},
        {"SCDEMON_AUDIO_3_4_1", "NPCDEMON_AUDIO_1_1", 0},
        {"SCDEMON_AUDIO_3_4_2", "NPCDEMON_AUDIO_2_1", 0},
        {"SCDEMON_AUDIO_3_4_3", "NPCDEMON_AUDIO_3_1", 0},
        // Underworld: Ashanti, Prutuk, the ritual, the demons' ambush and the Sakkara demon.
        {"HQ_2_2_NPC_AUFTRAG_QOFFEN", "HQ_2_2_NPC_AUFTRAG_OFFEN", 0},
        {"HQ_2_4_NPC_AUFTRAG_QZIEL", "HQ_2_3_NPC_AUFTRAG_QZIEL", 0},
        {"HQ_0_1_NPC_KOMMENTAR_ALCALATA2", "HQ_0_1_NPC_KOMMENTAR_ALCATATA2", 0},
        {"HQ_0_1_NPC_KOMMENTAR_ALCALATA3", "HQ_0_1_NPC_KOMMENTAR_ALCATATA3", 0},
        {"HQ_5_4_KOMMENTAR02", "HQ_5_4_NPC_KOMMENTAR02", 0},
        {"SAKKARA_DEMON", "BOSS_SAKKARA_DEMON", 0},
        // Two music cues (PlayMusic) without their underscores.
        {"MUSICFIGHTGIANTSPIDER", "MUSIC_FIGHT_GIANTSPIDER", 0},
        {"MUSICENTERKHORADNUR", "MUSIC_ENTER_KHORADNUR", 0},
        // The companions' lines at the places: the places' announcements (`*_audiomeldungen`) play them in the branch
        // that finds the companion with the hero, then queue the hero's line in the companion's queue. Two lack the
        // place's number, which the hero's line of their branch gives. Prince Valor's of the place 36 has no sample.
        {"SFX_LOC_SH3", "SFX_LOC03_SHVILYA", 395},
        {"SFX_LOC4_SH", "SFX_LOC04_SHVILYA", 403},
        {"SFX_LOC5_SH", "SFX_LOC05_SHVILYA", 343},
        {"SFX_LOC6_SH", "SFX_LOC06_SHVILYA", 481},
        {"SFX_LOC7_SH", "SFX_LOC07_SHVILYA", 413},
        {"SFX_LOC8_SH", "SFX_LOC08_SHWILBUR", 489},
        {"SFX_LOC9_SH", "SFX_LOC09_SHWILBUR", 225},
        {"SFX_LOC10_SH", "SFX_LOC10_SHWILBUR", 382},
        {"SFX_LOC11_SH", "SFX_LOC11_SHWILBUR", 71},
        {"SFX_LOC12_SH", "SFX_LOC12_SHWILBUR", 176},
        {"SFX_LOC13_SH", "SFX_LOC13_SHWILBUR", 523},
        {"SFX_LOC15_SH", "SFX_LOC15_SHWILBUR", 322},
        {"SFX_LOC16_SH", "SFX_LOC16_SHSHAREEFA", 638},
        {"SFX_LOC17_SH", "SFX_LOC17_SHSHAREEFA", 468},
        {"SFX_LOC18_SH", "SFX_LOC18_SHSHAREEFA", 596},
        {"SFX_LOC19_SH", "SFX_LOC19_SHSHAREEFA", 309},
        {"SFX_LOC21_SH", "SFX_LOC21_SHSHAREEFA", 215},
        {"SFX_LOC23_SH", "SFX_LOC23_SHSHAREEFA", 505},
        {"SFX_LOC24_SH", "SFX_LOC24_SHSHAREEFA", 557},
        {"SFX_LOC35_SH", "SFX_LOC35_SHVALOR", 196},
        {"SFX_LOC_SH", "SFX_LOC43_SHGLUBBA", 136},
        {"SFX_LOC46_SH", "SFX_LOC46_SHVILYA", 301},
        {"SFX_LOC67_SH", "SFX_LOC67_SHVILYA", 460},
    };

    // The name after SOUND_FX_ (any case), or the name itself.
    const char* stem(const char* name)
    {
        return _strnicmp(name, kPrefix, kPrefixLength) == 0 ? name + kPrefixLength : name;
    }

    const Rename* renameOf(const char* stem)
    {
        for (const Rename& r : kRenames)
        {
            if (_stricmp(stem, r.wrong) == 0)
            {
                return &r;
            }
        }
        return nullptr;
    }

    // A line at a place, "SFX_LOC<n>_<who>": a hero's has <who> "SC<class>", a companion's "SH<companion>".
    struct PlaceLine
    {
        int place = 0;
        int digits = 0;
        const char* who = nullptr;
    };

    bool placeLine(const char* stem, PlaceLine& line)
    {
        if (_strnicmp(stem, "SFX_LOC", 7) != 0)
        {
            return false;
        }
        const char* p = stem + 7;
        line = {};
        while (std::isdigit(static_cast<unsigned char>(*p)) && line.digits < 3)
        {
            line.place = line.place * 10 + (*p++ - '0');
            ++line.digits;
        }
        if (line.digits == 0 || *p != '_')
        {
            return false;
        }
        line.who = p + 1;
        return true;
    }

    bool heroLineAtPlace(const char* stem)
    {
        PlaceLine line;
        return placeLine(stem, line) && _strnicmp(line.who, "SC", 2) == 0;
    }

    // "SC<class>_AUDIO_6_6_2", the hero's words at the coming to Shaddar-Nur: the samples are 6_7_2.
    bool shaddarNur(const char* stem, char (&out)[96])
    {
        constexpr char kWrong[] = "_AUDIO_6_6_2";
        const size_t length = std::strlen(stem);
        if (length <= sizeof(kWrong) - 1 || length >= 32 || _strnicmp(stem, "SC", 2) != 0 ||
            _stricmp(stem + length - (sizeof(kWrong) - 1), kWrong) != 0)
        {
            return false;
        }
        std::snprintf(out, sizeof(out), "%s%.*s_AUDIO_6_7_2", kPrefix, static_cast<int>(length - (sizeof(kWrong) - 1)), stem);
        return true;
    }

    // The heroes' remarks are numbered lines of a family, one of which the code rolls: "KILLENEMY_06_DELF". For some rolls the
    // class has no sample, and nothing was heard; another number of the family plays then.
    bool otherOfFamily(const char* stem, char (&out)[96])
    {
        const char* digits = stem;
        while (*digits && !std::isdigit(static_cast<unsigned char>(*digits)))
        {
            ++digits;
        }
        if (!std::isdigit(static_cast<unsigned char>(digits[0])) || !std::isdigit(static_cast<unsigned char>(digits[1])) ||
            digits[2] != '_' || std::strlen(stem) > 48)
        {
            return false;
        }
        constexpr const char* kFamilies[] = {"KILLENEMY_", "CANCELMYIDLE_", "REGIONTOOWEAK_", "CANTCARRYMORE", "NOTMYITEMLVL",
            "NOTMYITEM"};
        const size_t length = static_cast<size_t>(digits - stem);
        bool known = false;
        for (const char* family : kFamilies)
        {
            known = known || (std::strlen(family) == length && _strnicmp(stem, family, length) == 0);
        }
        if (!known)
        {
            return false;
        }
        constexpr int kMost = 15;
        const int first = Dice::roll(kMost);
        for (int i = 0; i < kMost; ++i)
        {
            std::snprintf(out, sizeof(out), "%s%.*s%02d%s", kPrefix, static_cast<int>(length), stem, 1 + (first + i) % kMost,
                digits + 2);
            if (g_origSoundId(out))
            {
                return true;
            }
        }
        return false;
    }

    // "APPROACHQLOC0<n>_<class>": the code rolls 1 to 5 of the six recorded lines.
    bool sixthOfPlace(const char* stem, char (&out)[96])
    {
        constexpr char kFamily[] = "APPROACHQLOC0";
        constexpr size_t kLength = sizeof(kFamily) - 1;
        if (_strnicmp(stem, kFamily, kLength) != 0 || !std::isdigit(static_cast<unsigned char>(stem[kLength])) ||
            stem[kLength + 1] != '_' || Dice::roll(6) != 0)
        {
            return false;
        }
        std::snprintf(out, sizeof(out), "%s%s6%s", kPrefix, kFamily, stem + kLength + 1);
        return true;
    }

    // The name the game means by `name`, if it names a sound wrongly.
    bool rightName(const char* name, char (&out)[96])
    {
        const char* s = stem(name);
        if (shaddarNur(s, out) || sixthOfPlace(s, out))
        {
            return true;
        }
        if (const Rename* r = renameOf(s))
        {
            std::snprintf(out, sizeof(out), "%s%s", kPrefix, r->right);
            return true;
        }
        // The hero's lines at the places: the number without its leading zero, the Wood Elf's SCHELF written SCelf.
        PlaceLine line;
        if (!placeLine(s, line) || line.digits > 2 || _strnicmp(line.who, "SC", 2) != 0)
        {
            return false;
        }
        const bool woodElf = _stricmp(line.who, "SCELF") == 0;
        if (!woodElf && line.digits == 2)
        {
            return false;
        }
        std::snprintf(out, sizeof(out), "%sSFX_LOC%02d_%s", kPrefix, line.place, woodElf ? "SCHELF" : line.who);
        return true;
    }

    std::mutex g_logMutex;
    std::unordered_set<std::string> g_logged;
    uint32_t g_renamed = 0;

    // One line for each wrong name the first time it plays.
    void noteRenamed(const char* name, const char* right)
    {
        std::lock_guard lock(g_logMutex);
        ++g_renamed;
        std::string key = name;
        for (char& c : key)
        {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        if (g_logged.insert(std::move(key)).second)
        {
            LOG("Sound names: {} plays as {} ({} so far)", name, right, g_renamed);
        }
    }

    uint32_t __cdecl soundId(const char* name)
    {
        char right[96];
        if (name && rightName(name, right))
        {
            if (const uint32_t id = g_origSoundId(right))
            {
                noteRenamed(name, right);
                return id;
            }
        }
        const uint32_t id = g_origSoundId(name);
        return id || !name || !otherOfFamily(stem(name), right) ? id : g_origSoundId(right);
    }

    // A companion's line at a place is followed at once by the hero's (the companion's queue runs the hero's line at
    // its next tick), which would stop it; the hero's waits until the companion's has ended.
    constexpr ULONGLONG kLineMarginMs = 150;

    struct PendingLine
    {
        void* sound;
        std::string name;
        uint32_t a, speaker, b;
    };

    std::mutex g_lineMutex;
    ULONGLONG g_companionUntil = 0;     // GetTickCount64 at which the companion's line ends
    std::optional<PendingLine> g_pending;

    // One line by name plays at a time, and a new one stops it: a remark or a battle cry of the hero cut off whoever was
    // telling a quest. The words of a quest (the scripts' names begin so) are heard out now.
    bool questWords(const char* stem)
    {
        return _strnicmp(stem, "HQ_", 3) == 0 || _strnicmp(stem, "NPC", 3) == 0 || _strnicmp(stem, "DQ_", 3) == 0 ||
            (std::toupper(static_cast<unsigned char>(stem[0])) == 'R' && std::isdigit(static_cast<unsigned char>(stem[1])) &&
                std::isdigit(static_cast<unsigned char>(stem[2])));
    }
    // The heroes' own remarks and cries: "<family>...<class>", and none of the scripts' lines "SC<class>_AUDIO_...".
    bool heroRemark(const char* stem)
    {
        constexpr const char* kClasses[] = {"_GLAD", "_SERA", "_HELF", "_DELF", "_VAMP", "_REALVAMP", "_MAGE", "_DEMON", "_DWARF"};
        if (_strnicmp(stem, "HQ_", 3) == 0 || _strnicmp(stem, "SC", 2) == 0 || _strnicmp(stem, "SFX_LOC", 7) == 0)
        {
            return false;
        }
        const size_t length = std::strlen(stem);
        for (const char* c : kClasses)
        {
            const size_t l = std::strlen(c);
            if (length > l && _stricmp(stem + length - l, c) == 0)
            {
                return true;
            }
        }
        return false;
    }
    // The voice of the line by name that plays (cMSS +0xB7E0), -1 if none does.
    int16_t lineVoice(void* sound)
    {
        return *reinterpret_cast<const int16_t*>(static_cast<const uint8_t*>(sound) + 0xB7E0);
    }
    bool g_questWords = false;      // the last line taken was a quest's

    uint32_t __fastcall playLine(void* sound, void* edx, const char* name, uint32_t a, uint32_t speaker, uint32_t b)
    {
        const char* s = name ? stem(name) : "";
        if (g_questWords && lineVoice(sound) != -1 && heroRemark(s))
        {
            return 0;
        }
        if (heroLineAtPlace(s))
        {
            std::lock_guard lock(g_lineMutex);
            if (GetTickCount64() < g_companionUntil)
            {
                g_pending = PendingLine{sound, name, a, speaker, b};
                return 1;
            }
        }
        const uint32_t result = g_origPlayLine(sound, edx, name, a, speaker, b);
        const Rename* r = renameOf(s);
        if (result & 0xFF)
        {
            g_questWords = questWords(s);
        }
        if ((result & 0xFF) && (r ? r->hundredths != 0 : !std::strstr(s, "_SFX")))
        {
            // The companion's line, or another line that stopped it.
            std::lock_guard lock(g_lineMutex);
            g_companionUntil = r ? GetTickCount64() + r->hundredths * 10ull + kLineMarginMs : 0;
        }
        return result;
    }

    void (*g_afterUpdate)(void* sound) = nullptr;

    void __fastcall update(void* sound, void* edx, float seconds)
    {
        g_origUpdate(sound, edx, seconds);
        if (g_afterUpdate)
        {
            g_afterUpdate(sound);
        }
        std::optional<PendingLine> due;
        {
            std::lock_guard lock(g_lineMutex);
            if (g_pending && GetTickCount64() >= g_companionUntil)
            {
                due.swap(g_pending);
            }
        }
        if (due)
        {
            g_origPlayLine(due->sound, nullptr, due->name.c_str(), due->a, due->speaker, due->b);
        }
    }
}

uint32_t SoundNames::id(const char* name)
{
    if (!g_origSoundId || !name)
    {
        return 0;
    }
    char full[96];
    std::snprintf(full, sizeof(full), "%s%s", kPrefix, stem(name));
    const uint32_t id = g_origSoundId(full);
    char right[96];
    return id || !rightName(full, right) ? id : g_origSoundId(right);
}

bool SoundNames::known(const char* name)
{
    return id(name) != 0;
}

bool SoundNames::lineSounds(void* sound)
{
    return lineVoice(sound) != -1;
}

bool SoundNames::play(void* sound, const char* name, uint32_t a, uint32_t speaker)
{
    return g_origPlayLine && (playLine(sound, nullptr, name, a, speaker, 0) & 0xFF) != 0;
}

void SoundNames::onUpdate(void (*callback)(void* sound))
{
    g_afterUpdate = callback;
}

void SoundNames::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Sound names: the sound system's code is not there, misnamed sounds stay silent");
        return;
    }
    Patch::begin();
    Patch::hook(g_origSoundId, g_soundId, &soundId, "getSndType (sounds by name)");
    Patch::hook(g_origPlayLine, g_playLine, &playLine, "cMSS::playLine");
    Patch::hook(g_origUpdate, g_update, &update, "cMSS::update");
    if (Patch::commit())
    {
        LOG("Sound names: misnamed sounds play as the sounds they mean");
    }
}
