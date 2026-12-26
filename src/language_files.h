#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

// The files a language of the game consists of: the texts (scripts\<code>\global.res), the speech (PAK\sound.<code>.pak)
// and the letters (scripts\<code>\font\*.ttf). Reading them, finding them in another install or a download, and putting
// them into this one. Nothing here needs the game to run: the settings window uses it before the game starts.
namespace LanguageFiles
{
    using Bytes = std::vector<uint8_t>;

    // The game's language codes and their names in English.
    struct Language
    {
        const char* code;
        const wchar_t* name;
    };
    inline constexpr Language kLanguages[] = {{"US", L"English"}, {"DE", L"German"}, {"FR", L"French"}, {"SP", L"Spanish"},
        {"IT", L"Italian"}, {"PL", L"Polish"}, {"HU", L"Hungarian"}, {"CZ", L"Czech"}, {"RU", L"Russian"}, {"JP", L"Japanese"},
        {"VC", L"Vietnamese"}};
    // The name of a code, the code itself for an unknown one.
    std::wstring name(const std::string& code);

    // global.res as the game reads it: uint32 count, count entries {id, offset, flags, bytes} by ascending id, each string
    // (UTF-16) at 4 + offset inside the file.
    bool isTextTable(const Bytes& data, uint32_t& count);
    // The texts built into a sacred.exe (BINARY resource 107), empty if it has none.
    Bytes textsOfExe(HMODULE exe);
    Bytes textsOfExe(const std::wstring& path);
    // `texts` with what it lacks taken from `own`, the game's: another version of Sacred has fewer of them. A text whose
    // printf arguments are others than the game's is the game's too: the game would print it with the wrong ones.
    struct Merged
    {
        Bytes texts;
        uint32_t fromOwn = 0;       // texts the language lacks
        uint32_t otherArguments = 0;
    };
    Merged merge(const Bytes& texts, const Bytes& own);
    // The code of the language the texts are written in, by its most common words; empty if none stands out.
    std::string detect(const Bytes& texts);
    // The letters beyond ASCII the texts use more than now and then.
    std::wstring letters(const Bytes& texts);

    // What another install, a folder, an archive or a single file has of a language.
    struct Pack
    {
        Bytes texts;
        std::wstring speech;                // a sound.pak
        std::vector<std::wstring> fonts;    // .ttf files
        std::string code;                   // of the texts, empty if unknown
        std::wstring temporary;             // the folder an archive was unpacked into; discard() deletes it
    };
    bool find(const std::wstring& path, Pack& pack, std::wstring& error);
    void discard(Pack& pack);
    // Puts the pack into the game under `code`. The speech gets the sounds it lacks from the game's own sound.pak. Shows its
    // progress over `owner`. False with `error` set, or empty if the user stopped it.
    bool install(const Pack& pack, const std::wstring& gameDir, const std::string& code, HWND owner, std::wstring& error);

    // What is there: every code with texts or speech of its own.
    struct Installed
    {
        std::string code;
        bool texts = false;
        bool speech = false;
        std::string language;       // what the texts are written in (detect), empty without texts
    };
    std::vector<Installed> installed(const std::wstring& gameDir);
}
