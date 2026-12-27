#include "install_check.h"

#include "config/ddraw.h"
#include "config/language.h"
#include "config/ui.h"
#include "ui/translate.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string_view>

namespace fs = std::filesystem;

namespace
{
    using InstallCheck::Finding;
    using InstallCheck::Level;
    using Ui::tr;
    using Ui::trf;

    // Without one of these the game does not start, or stops at the first look at what it holds.
    constexpr const wchar_t* kFiles[] = {L"PAK\\Creature.pak", L"PAK\\Items.pak", L"PAK\\MOTIONS.PAK", L"PAK\\Models.tmp",
        L"PAK\\Texture.TMP", L"PAK\\Weapon.pak", L"PAK\\mixed.pak", L"PAK\\models.pak", L"PAK\\sndProfiles.pak", L"PAK\\sound.pak",
        L"PAK\\texture.pak", L"PAK\\tiles.pak", L"World\\Floor.PAK", L"World\\Static.PAK", L"World\\sectors.keyx",
        L"World\\sectors.wldx", L"bin\\Balance.bin", L"bin\\World.bin", L"granny.dll", L"ijl15.dll", L"libxml2.dll", L"mss32.dll",
        L"tincat2.dll"};

    bool canWrite(const fs::path& folder)
    {
        const fs::path probe = folder / L"SacredBild-write-test.tmp";
        const HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
            FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            return false;
        }
        CloseHandle(file);
        return true;
    }

    // The compatibility mode set for the exe in its properties ("~ WINXPSP3 HIGHDPIAWARE"), only what emulates an old Windows
    // or screen.
    std::wstring compatibilityMode()
    {
        wchar_t exe[MAX_PATH] = {}, value[512] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        for (const HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
        {
            DWORD size = sizeof value;
            if (RegGetValueW(root, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers", exe,
                    RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, value, &size) == ERROR_SUCCESS)
            {
                for (const wchar_t* old : {L"WIN95", L"WIN98", L"WINXP", L"VISTA", L"WIN7", L"WIN8", L"WINSRV", L"256COLOR",
                         L"16BITCOLOR", L"640X480"})
                {
                    if (const wchar_t* at = wcsstr(value, old))
                    {
                        const std::wstring_view mode(at);
                        return std::wstring(mode.substr(0, mode.find(L' ')));
                    }
                }
            }
        }
        return {};
    }

    void crashes(const fs::path& folder, std::vector<Finding>& out)
    {
        int count = 0;
        fs::file_time_type last{};
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(folder, error))
        {
            if (entry.path().extension() == L".dmp" && entry.path().filename().wstring().starts_with(L"SacredBild-"))
            {
                ++count;
                last = std::max(last, entry.last_write_time(error));
            }
        }
        if (count)
        {
            FILETIME utc{}, local{};
            SYSTEMTIME day{};
            const auto ticks = static_cast<uint64_t>(last.time_since_epoch().count());
            utc = {static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)};
            FileTimeToLocalFileTime(&utc, &local);
            FileTimeToSystemTime(&local, &day);
            out.push_back({Level::Note, trf(L"The game crashed or froze before, the last time on {:04}-{:02}-{:02}. A report takes the "
                                            L"newest crash dumps along.",
                                            day.wYear, day.wMonth, day.wDay)});
        }
    }
}

std::vector<InstallCheck::Finding> InstallCheck::run(const std::wstring& gameDir, bool known)
{
    std::vector<Finding> out;
    const fs::path game = gameDir;
    std::error_code error;
    if (!known)
    {
        out.push_back({Level::Problem, tr(L"SacredBild doesn't know this version of the game: most of what it does stays off. It "
                                          L"knows Sacred Gold 2.28 from GOG and Steam, in English and German, and Sacred ReBorn.")});
    }
    constexpr size_t kNamed = 5;
    std::wstring missing;
    size_t count = 0;
    for (const wchar_t* file : kFiles)
    {
        const uintmax_t size = fs::file_size(game / file, error);
        if (error || size == 0)
        {
            if (++count <= kNamed)
            {
                missing += (missing.empty() ? L"" : L", ") + std::wstring(file);
            }
        }
    }
    if (count)
    {
        if (count > kNamed)
        {
            missing += trf(L" and {} more", count - kNamed);
        }
        out.push_back({Level::Problem, trf(L"These files of the game are missing or empty: {}. Steam and GOG can repair the install.",
                                           missing)});
    }
    if (!canWrite(game) || (fs::exists(game / L"Save", error) && !canWrite(game / L"Save")))
    {
        out.push_back({Level::Problem, tr(L"The game's folder can't be written to: settings and savegames may get lost. Give your "
                                          L"Windows user the right to change it, or move the game out of Program Files.")});
    }
    if (const std::wstring mode = compatibilityMode(); !mode.empty())
    {
        out.push_back({Level::Problem, trf(L"Windows runs the game in a compatibility mode ({}). SacredBild doesn't need it, and it can "
                                           L"make the game crash: turn it off in the properties of the game's exe.", mode)});
    }
    if (!Config::ddraw.d3d9 && !Config::ddraw.chain.empty() && !fs::exists(game / Config::ddraw.chain, error))
    {
        out.push_back({Level::Problem, trf(L"The other ddraw.dll that is set to draw the game is not there: {}.", Config::ddraw.chain)});
    }
    if (Config::ui.classic && !Config::ui.classicFolder.empty() &&
        !fs::exists(fs::path(Config::ui.classicFolder) / L"PAK" / L"Texture.TMP", error))
    {
        out.push_back({Level::Note, trf(L"The Sacred 1.x folder has no textures of Sacred: {}.", Config::ui.classicFolder)});
    }
    if (const std::wstring& speech = Config::language.speech; !speech.empty() && _wcsicmp(speech.c_str(), L"own") != 0 &&
        !fs::exists(game / L"PAK" / (L"sound." + speech + L".pak"), error))
    {
        out.push_back({Level::Note, trf(L"The voices chosen ({}) are not there: the game uses its own.", speech)});
    }
    for (const wchar_t* dll : {L"d3d9.dll", L"dxgi.dll", L"d3d8.dll", L"opengl32.dll", L"dinput8.dll", L"winmm.dll", L"version.dll"})
    {
        if (fs::exists(game / dll, error))
        {
            out.push_back({Level::Note, trf(L"There is a {} in the game's folder, from another mod or a graphics tool such as DXVK or "
                                            L"ReShade. If the picture is wrong, try without it.", std::wstring(dll))});
        }
    }
    crashes(game, out);
    if (std::ranges::none_of(out, [](const Finding& f) { return f.level == Level::Problem; }))
    {
        out.insert(out.begin(), {Level::Good, tr(L"Everything is in place: the game's version, its files and the right to save.")});
    }
    return out;
}
