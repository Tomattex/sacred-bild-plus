#include "settings_window.h"
#include "config.h"
#include "config/camera.h"
#include "config/controller.h"
#include "config/ddraw.h"
#include "config/debug.h"
#include "config/discord.h"
#include "config/display.h"
#include "config/game.h"
#include "config/language.h"
#include "config/launcher.h"
#include "config/net.h"
#include "config/render.h"
#include "config/screenshot.h"
#include "config/ui.h"
#include "firewall.h"
#include "font_letters.h"
#include "game/game_keys.h"
#include "input/key_names.h"
#include "install_check.h"
#include "language_files.h"
#include "log.h"
#include "report.h"
#include "settings_cfg.h"
#include "ui/banner.h"
#include "ui/form.h"
#include "ui/translate.h"
#include "update_check.h"
#include "version_info.h"

#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

namespace
{
    using Ui::Choice;
    using Ui::Form;
    using Ui::tr;
    using Ui::trf;

    std::string ascii(const std::wstring& s)
    {
        std::string out;
        for (wchar_t c : s)
        {
            out += c < 0x80 ? static_cast<char>(c) : '?';
        }
        return out;
    }

    std::wstring widen(const std::string& s)
    {
        return {s.begin(), s.end()};
    }

    // The ini's own MediaFoundation value: Config::ddraw has it forced on with Backend=d3d9.
    bool iniMediaFoundation(const std::wstring& ini)
    {
        wchar_t buf[16] = {};
        GetPrivateProfileStringW(L"DDraw", L"MediaFoundation", L"1", buf, static_cast<DWORD>(std::size(buf)), ini.c_str());
        for (const wchar_t* no : {L"0", L"false", L"no", L"off"})
        {
            if (_wcsicmp(buf, no) == 0)
            {
                return false;
            }
        }
        return true;
    }

    int displayRefresh()
    {
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        return EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1
            ? static_cast<int>(mode.dmDisplayFrequency) : 0;
    }

    // "W,H" for [Display] Width,Height: the primary display's modes the UI fits into, largest first; "0,0" = desktop.
    std::vector<Choice> resolutions()
    {
        std::vector<std::pair<int, int>> sizes{{1024, 768}};
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
        {
            if (mode.dmPelsWidth >= 1024 && mode.dmPelsHeight >= 768)
            {
                sizes.emplace_back(mode.dmPelsWidth, mode.dmPelsHeight);
            }
        }
        std::ranges::sort(sizes, std::greater{});
        sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
        std::vector<Choice> choices{
            {trf(L"Desktop ({} x {})", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)), L"0,0"}};
        for (const auto [w, h] : sizes)
        {
            choices.push_back({w == 1024 && h == 768 ? trf(L"{} x {} (original)", w, h) : Fmt::format(L"{} x {}", w, h), Fmt::format(L"{},{}", w, h)});
        }
        return choices;
    }

    std::wstring resolution()
    {
        return Config::display.width > 0 && Config::display.height > 0 ? Fmt::format(L"{},{}", Config::display.width, Config::display.height) : L"0,0";
    }

    // Percent in the list, the ini's factor as the value.
    std::vector<Choice> uiScales()
    {
        std::vector<Choice> choices{{tr(L"Fit to the screen height"), L"0"}};
        for (int percent : {100, 125, 150, 175, 200, 250, 300})
        {
            choices.push_back({percent == 100 ? std::wstring(tr(L"100 % (native pixels)")) : Fmt::format(L"{} %", percent),
                Fmt::format(L"{}", percent / 100.0)});
        }
        return choices;
    }

    // A zoom factor in percent in the list, the ini's factor as the value.
    std::vector<Choice> zoomChoices(std::initializer_list<double> values, float original)
    {
        std::vector<Choice> choices;
        for (double v : values)
        {
            const int percent = static_cast<int>(std::lround(v * 100.0));
            choices.push_back({std::abs(v - original) < 1e-6 ? trf(L"{} % (original)", percent) : Fmt::format(L"{} %", percent),
                Fmt::format(L"{}", static_cast<float>(v))});
        }
        return choices;
    }

    std::wstring fps(int n)
    {
        return n ? Fmt::format(L"{} fps", n) : std::wstring(tr(L"Off"));
    }

    struct HudWindow
    {
        const wchar_t* key;
        const wchar_t* label;
        Config::Ui::Position Config::Ui::*position;
        const wchar_t* tip = L"";
    };

    constexpr HudWindow kHudWindows[] = {
        {L"Taskbar", L"Taskbar", &Config::Ui::taskbar},
        {L"Chat", L"Chat", &Config::Ui::chat},
        {L"Inventory", L"Inventory", &Config::Ui::inventory},
        {L"Stats", L"Stats", &Config::Ui::stats},
        {L"Equipment", L"Equipment", &Config::Ui::equipment},
        {L"Minimap", L"Minimap", &Config::Ui::minimap},
        {L"Portraits", L"Party portraits", &Config::Ui::portraits, L"Party portraits (multiplayer)."},
        {L"Shops", L"Shops and chests", &Config::Ui::shops, L"Blacksmith, merchant, combat art master, chest, cube and trade windows."},
    };

    // The game's own settings that its Options window leaves out live in its Settings.cfg: the controls for them
    // name this section, and save() writes them there.
    constexpr const wchar_t* kGameCfg = L"Settings.cfg";

    // A Settings.cfg number, the game's default when the file has none.
    int gameValue(const SettingsCfg::Values& game, const wchar_t* key, int fallback)
    {
        const auto found = game.find(key);
        return found != game.end() && !found->second.empty() ? _wtoi(found->second.c_str()) : fallback;
    }

    std::wstring code(const LanguageFiles::Installed& language)
    {
        return {language.code.begin(), language.code.end()};
    }

    // What the game can speak and write: the files of LanguageFiles and what is built in.
    struct Languages
    {
        std::vector<Choice> texts, voices;
        std::wstring own;       // the code that gives the exe's own texts
    };

    // The code LANGUAGE has now: with it the exe's own texts have a code too if no file has them.
    Languages languages(const std::wstring& gameDir, const std::wstring& current)
    {
        static const std::string ownLanguage = LanguageFiles::detect(LanguageFiles::textsOfExe(GetModuleHandleW(nullptr)));
        const std::wstring ownName = LanguageFiles::name(ownLanguage.empty() ? "US" : ownLanguage);
        const std::vector<LanguageFiles::Installed> installed = LanguageFiles::installed(gameDir);
        Languages out;
        // GOG installs have a copy of the exe's texts as "us": the same language, so the game's own.
        const auto file = [&](const std::wstring& c)
        {
            return std::ranges::find_if(installed, [&](const auto& i) { return i.texts && code(i) == c; });
        };
        for (const LanguageFiles::Installed& i : installed)
        {
            if (i.texts && i.language == ownLanguage && out.own.empty())
            {
                out.own = code(i);
            }
        }
        for (const LanguageFiles::Language& l : LanguageFiles::kLanguages)
        {
            const std::wstring c(l.code, l.code + 2);
            if (out.own.empty() && file(c) == installed.end() && (c == current || l.code == ownLanguage))
            {
                out.own = c;
            }
        }
        out.texts.push_back({trf(L"{} (the game's own)", std::wstring(tr(ownName))), out.own});
        out.voices.push_back({tr(L"As the texts"), L""});
        out.voices.push_back({tr(L"The game's own"), L"own"});
        for (const LanguageFiles::Installed& i : installed)
        {
            const std::wstring name = tr(LanguageFiles::name(i.language.empty() ? i.code : i.language));
            if (i.texts && code(i) != out.own)
            {
                out.texts.push_back({name, code(i)});
            }
            if (i.speech)
            {
                out.voices.push_back({i.texts ? name : LanguageFiles::name(i.code), code(i)});
            }
        }
        return out;
    }

    // Takes a language from another install, a folder, an archive or a file.
    void addLanguage(Form& form, const std::wstring& gameDir, const std::wstring& path)
    {
        std::wstring error;
        LanguageFiles::Pack pack;
        const auto say = [&](const std::wstring& text, UINT icon)
        {
            return MessageBoxW(form.window(), text.c_str(), L"SacredBild", icon);
        };
        std::error_code failed;
        if (std::filesystem::equivalent(path, gameDir, failed))
        {
            say(tr(L"That is this game's own folder. Pick another install of Sacred, or the files of a translation."), MB_OK | MB_ICONINFORMATION);
            return;
        }
        {
            const HCURSOR old = SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_WAIT)));
            const bool found = LanguageFiles::find(path, pack, error);
            SetCursor(old);
            if (!found)
            {
                say(error, MB_OK | MB_ICONWARNING);
                return;
            }
        }
        // Voices alone say nothing about their language: they go with the texts chosen now.
        const bool guessed = pack.code.empty();
        if (guessed)
        {
            pack.code = ascii(form.value(kGameCfg, L"LANGUAGE"));
        }
        const std::wstring name = tr(LanguageFiles::name(pack.code));
        const std::wstring question = trf(pack.speech.empty() ? L"Add the texts found in\n{}\nas {}?"
                : pack.texts.empty()                                  ? L"Add the voices found in\n{}\nas {}?"
                                                                      : L"Add the texts and voices found in\n{}\nas {}?",
                path, name) +
            (guessed ? std::wstring(L"\n\n") + tr(L"The files don't say which language they are: they are taken for the one chosen in "
                                                 L"the list.") : std::wstring()) +
            (pack.speech.empty() ? std::wstring() : std::wstring(L"\n\n") + tr(L"The voices take up to 500 MB and a minute."));
        if (say(question, MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
        {
            if (LanguageFiles::install(pack, gameDir, pack.code, form.window(), error))
            {
                const std::wstring added(pack.code.begin(), pack.code.end());
                const std::wstring voices = form.value(L"Language", L"Speech");
                const Languages now = languages(gameDir, added);
                form.choices(kGameCfg, L"LANGUAGE", now.texts, pack.texts.empty() ? form.value(kGameCfg, L"LANGUAGE") : added);
                form.choices(L"Language", L"Speech", now.voices, pack.speech.empty() ? voices : L"");
            }
            else if (!error.empty())
            {
                say(error, MB_OK | MB_ICONWARNING);
            }
        }
        LanguageFiles::discard(pack);
    }

    // Windows' dialog for a folder, or for a file of a language; empty if the user closed it.
    std::wstring pick(HWND owner, bool folder)
    {
        std::wstring path;
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        IFileOpenDialog* dialog = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        {
            if (folder)
            {
                dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
                dialog->SetTitle(tr(L"The folder of another install of Sacred, or of a translation"));
            }
            else
            {
                const COMDLG_FILTERSPEC types[] = {{tr(L"Files of a language"), L"*.zip;*.7z;*.rar;*.res;*.pak"}, {tr(L"All files"), L"*.*"}};
                dialog->SetFileTypes(static_cast<UINT>(std::size(types)), types);
            }
            IShellItem* item = nullptr;
            if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)))
            {
                PWSTR name = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)))
                {
                    path = name;
                    CoTaskMemFree(name);
                }
                item->Release();
            }
            dialog->Release();
        }
        if (com)
        {
            CoUninitialize();
        }
        return path;
    }

    std::wstring g_newVersion;      // the release UpdateCheck found

    bool d3d9(const Form& f)
    {
        return f.value(L"DDraw", L"Backend") == L"d3d9";
    }

    bool batching(const Form& f)
    {
        return f.on(L"Render", L"Batch");
    }

    // What Windows' firewall says to the programs others have to reach, in one message.
    void tellFirewall(Form& form, const std::wstring& gameDir)
    {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring text;
        bool wrong = false;
        const HCURSOR old = SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_WAIT)));
        for (const std::wstring& program : {gameDir + L"\\gameserver.exe", std::wstring(exe)})
        {
            const std::wstring name = program.substr(program.find_last_of(L"\\/") + 1);
            using Firewall::Verdict;
            const Verdict verdict = Firewall::check(program);
            wrong |= verdict == Verdict::Blocked;
            text += trf(verdict == Verdict::Off     ? L"{}: Windows' firewall is off, it blocks nothing."
                    : verdict == Verdict::Allowed ? L"{}: Windows' firewall lets others reach it."
                    : verdict == Verdict::Blocked ? L"{}: Windows' firewall BLOCKS it. Others can't join the games you host."
                    : verdict == Verdict::NoRule  ? L"{}: Windows' firewall has no rule for it yet. Windows asks when you host the first "
                                                    L"time: allow it."
                                                  : L"{}: Windows doesn't say what its firewall does.", name) + L"\n\n";
        }
        SetCursor(old);
        text += tr(wrong ? L"To allow a program: Windows Security, Firewall, Allow an app through the firewall, and check it for "
                           L"private and public networks."
                         : L"Another firewall, a router or your provider can still be in the way: those can't be asked.");
        MessageBoxW(form.window(), text.c_str(), L"SacredBild", MB_OK | (wrong ? MB_ICONWARNING : MB_ICONINFORMATION));
    }

    void packReport(Form& form, const std::wstring& gameDir, bool known)
    {
        // The report is for others: in English.
        const std::string language(Ui::language());
        Ui::language("EN");
        std::vector<std::wstring> findings;
        for (const InstallCheck::Finding& f : InstallCheck::run(gameDir, known))
        {
            findings.push_back(f.text);
        }
        Ui::language(language);
        std::wstring error;
        const std::wstring path = Report::write(gameDir, findings, error);
        if (path.empty())
        {
            MessageBoxW(form.window(), trf(L"The report couldn't be written to {}.", error).c_str(), L"SacredBild", MB_OK | MB_ICONWARNING);
            return;
        }
        LOG("Settings window: a report was packed");
        Report::show(path);
        MessageBoxW(form.window(), trf(L"The report is on your desktop:\n{}\n\nIt was sent to nobody. Have a look into it before you give it to "
                                       L"anyone: the account, passwords, CD keys, names and addresses are taken out of the texts, but a crash "
                                       L"dump holds a piece of the game's memory.", path).c_str(),
            L"SacredBild", MB_OK | MB_ICONINFORMATION);
    }

    void helpPage(Form& ui, const std::wstring& gameDir, bool known)
    {
        ui.page(L"Help");
        ui.group(L"This install");
        const std::vector<InstallCheck::Finding> findings = InstallCheck::run(gameDir, known);
        for (const InstallCheck::Finding& f : findings)
        {
            Ui::Control& line = ui.text(f.text.c_str());
            if (f.level == InstallCheck::Level::Problem)
            {
                line.strong();
            }
        }
        ui.group(L"Something is wrong");
        ui.text(L"A report packs the logs, your settings and the newest crash dumps into one file on your desktop, for a bug report. "
                L"Your account, passwords, CD keys, names and addresses are taken out, and nothing is sent.");
        ui.button(L"Pack a report...", [gameDir, known](Form& f) { packReport(f, gameDir, known); });
        ui.sameLine();
        ui.button(L"Known problems...", [](Form&) {
            ShellExecuteW(nullptr, L"open", L"https://github.com/Tomattex/sacred-bild-plus/issues", nullptr, nullptr, SW_SHOWNORMAL);
        }).tip(L"Opens the page of SacredBild+ in the browser, where you can also report a new one.");
        ui.group(L"New versions");
        ui.combo(L"Look for a new version when this window opens:", {L"Launcher", L"CheckUpdates"},
              {{L"No", L"0"}, {L"Yes", L"1"}, {L"Yes, test versions too", L"2"}}, std::to_wstring(Config::launcher.checkUpdates))
            .tip(L"Asks GitHub for the latest release of SacredBild+. Nothing about you or the game is sent.");
        ui.text(trf(L"SacredBild+ {} is out, a test version. You have {}.", std::wstring(L"00.00.00"), std::wstring(L"00.00.00")).c_str()).named(L"news").strong().hidden();
        ui.button(L"What is new, and download...", [](Form& f) { UpdateCheck::open(f.window() ? g_newVersion : std::wstring()); })
            .named(L"news-button")
            .hidden();
    }

    // What a player notices first; the changelog has all of it. Written anew for each version.
    void newsPage(Form& ui)
    {
        ui.page(L"What is new");
        ui.group(L"Quests and maps");
        ui.text(L"The farmer Thomas gives you his lost quest in Underworld, and many voices the game never played can be heard.");
        ui.text(L"The maps name towns and caves, and the compass tells what it points at.");
        ui.group(L"Fights");
        ui.text(L"The numbers over your enemies have the color of the damage, and their panel shows their life and how often you hit them.");
        ui.text(L"Your hero finds the way around walls and through doors. With low health the view's edges turn red.");
        ui.text(L"The descriptions of the combat arts tell the truth, and their pictures show their level.");
        ui.column();
        ui.group(L"Items and savegames");
        ui.text(L"The stash can be sorted, new items are highlighted, and sets tell what their parts give.");
        ui.text(L"Each savegame shows its hero and a picture. A damaged one is not loaded.");
        ui.group(L"Picture");
        ui.text(L"Rain, snow and storms look new, spells color the ground, and water and lava flow evenly.");
        ui.button(L"Everything that changed...", [](Form&) { UpdateCheck::open(widen(SB_VER_STR)); });
    }

    // Another version ran before this one: true once. (Before there was the key, the ini alone tells of it.)
    bool updated(const std::wstring& ini)
    {
        const std::wstring own = widen(SB_VER_STR);
        wchar_t last[32] = {};
        GetPrivateProfileStringW(L"Launcher", L"LastVersion", L"", last, static_cast<DWORD>(std::size(last)), ini.c_str());
        const bool there = GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (last == own)
        {
            return false;
        }
        WritePrivateProfileStringW(L"Launcher", L"LastVersion", own.c_str(), ini.c_str());
        return there;
    }

    // The game's own keys ([Keys], see GameKeys) and SacredBild's cast key.
    void keysPage(Form& ui)
    {
        const auto key = [&](const wchar_t* label, const wchar_t* action) -> Ui::Control& {
            return ui.key(label, {L"Keys", action}, KeyNames::name(GameKeys::chosen(action)), GameKeys::original(action));
        };
        // Five slots in a row, the first with the label.
        const auto slots = [&](const wchar_t* label, std::initializer_list<const wchar_t*> actions) {
            for (const wchar_t* action : actions)
            {
                if (action != *actions.begin())
                {
                    ui.sameLine();
                }
                key(action == *actions.begin() ? label : nullptr, action).width(28);
            }
        };
        ui.page(L"Keys");
        ui.text(L"Click a key and press the one you want in its place, or a side button of the mouse. If something else has "
                L"that key, the two swap. Esc changes nothing, Backspace brings the game's own key back, Delete takes the key away.");
        ui.group(L"Fighting");
        ui.key(L"Use the combat art:", {L"Game", L"CastKey"}, KeyNames::name(KeyNames::parse(Config::game.castKey)), 0)
            .tip(L"Uses the selected combat art or spell where the cursor is, as the right mouse button does: once for each press.");
        key(L"Attack without moving:", L"StandStill").tip(L"While it is held. Ctrl goes on doing this too.");
        slots(L"Combat arts:", {L"Art1", L"Art2", L"Art3", L"Art4", L"Art5"});
        slots(L"Weapons:", {L"Weapon1", L"Weapon2", L"Weapon3", L"Weapon4", L"Weapon5"});
        ui.group(L"Potions");
        key(L"Healing potion:", L"Heal");
        key(L"Undead Death:", L"UndeadDeath");
        key(L"Mentor:", L"Mentor");
        key(L"Viper's Antidote:", L"Antidote");
        key(L"Concentration:", L"Concentration");
        key(L"Heal hirelings:", L"HealHirelings");
        ui.button(L"The game's own keys", [](Form& f) { f.ownKeys(); }).tip(L"Every key back to the one it is in the original game.");
        ui.column();
        ui.group(L"Windows");
        key(L"Inventory:", L"Inventory");
        key(L"Combat arts, combos:", L"CombatArts");
        ui.sameLine();
        key(nullptr, L"Combos");
        key(L"Log book:", L"LogBook");
        key(L"World map:", L"WorldMap");
        key(L"Overview map:", L"Minimap").tip(L"Over the game, while the key is held.");
        key(L"Party information:", L"Network");
        key(L"Save, options:", L"SaveMenu");
        ui.sameLine();
        key(nullptr, L"Options");
        key(L"Help screen:", L"Help");
        ui.group(L"In the world");
        key(L"Names on the ground:", L"ShowItems").tip(L"While it is held. Alt goes on doing this too.");
        key(L"Collect everything:", L"PickUpAll");
        key(L"Pause:", L"Pause");
        key(L"Quick save, quick load:", L"QuickSave");
        ui.sameLine();
        key(nullptr, L"QuickLoad");
        key(L"Zoom in, zoom out:", L"ZoomIn");
        ui.sameLine();
        key(nullptr, L"ZoomOut");
    }

    // The window, page by page: what players change first on the first pages, the tuning and diagnostics last. Each
    // control names the ini key (or Settings.cfg key) it edits and its current value.
    void declare(Form& ui, const std::wstring& gameDir, const std::wstring& ini, const SettingsCfg::Values& game, bool known)
    {
        ui.page(L"Display");
        ui.group(L"Screen");
        ui.combo(L"Resolution:", {L"Display", L"Width,Height"}, resolutions(), resolution())
            .tip(L"The resolution the game renders at. Desktop = the screen's resolution. 1024 x 768 runs the original "
                 L"game without patches.");
        ui.combo(L"Display mode:", {L"Display", L"Mode"},
              {{L"Fullscreen windowed", L"Borderless"}, {L"Fullscreen", L"Fullscreen"}, {L"Windowed", L"Windowed"}},
              Config::display.mode == Config::Display::Mode::Fullscreen ? L"Fullscreen"
                  : Config::display.mode == Config::Display::Mode::Windowed ? L"Windowed" : L"Borderless")
            .tip(L"Fullscreen windowed: a window without a frame over the whole screen; another resolution than the "
                 L"screen's is stretched to it.\nFullscreen: the screen switches to the chosen resolution (needs the "
                 L"SacredBild (Direct3D 9) renderer).\nWindowed: a window with a title bar, its inside at the chosen "
                 L"resolution.");
        ui.check(L"Resizable window", {L"Display", L"Resizable"}, Config::display.resizable)
            .enabledIf([](const Form& f) { return f.value(L"Display", L"Mode") == L"Windowed"; })
            .tip(L"A window with a frame can be resized and maximized. The game keeps its resolution: the picture is "
                 L"stretched to the window, which keeps the picture's proportions.");
        ui.check(L"Crisp picture at a smaller resolution", {L"Display", L"SharpScaling"}, Config::display.sharpScaling)
            .enabledIf([](const Form& f) { return f.value(L"Display", L"Mode") == L"Borderless" && f.value(L"DDraw", L"Backend") != L"chain"; })
            .tip(L"Fullscreen windowed at a resolution below the screen's: the picture is enlarged with crisp pixels. Without this Windows does it and blurs them.");
        ui.check(L"Skip the logo movies at the start", {L"Display", L"SkipIntro"}, Config::display.skipIntro)
            .tip(L"Start without the Ascaron and publisher logo movies. The story movies (the intro of a new game, the "
                 L"acts) still play.");
        ui.group(L"Frame rate");
        const int refresh = displayRefresh();
        std::vector<int> limits{0, 30, 60, 75, 90, 120, 144, 165, 240};
        if (refresh)
        {
            limits.push_back(refresh);
        }
        ui.combo(L"Frame limit:", {L"Display", L"FpsLimit"}, limits, std::max(Config::display.fpsLimit, 0),
              [&](int n) {
                  return n == 60     ? std::wstring(n == refresh ? L"60 fps (original, display refresh)" : L"60 fps (original)")
                      : n == refresh ? trf(L"{} fps (display refresh)", n)
                                     : fps(n);
              })
            .tip(L"The frame limit in game and in the menus (the game uses 60), e.g. 144 for a 144 Hz display.");
        ui.combo(L"In the background:", {L"Display", L"FpsLimitInactive"}, {0, 10, 15, 20, 30, 60},
              std::max(Config::display.fpsLimitInactive, 0), fps)
            .tip(L"Frame limit while the game is in the background (another window has the focus), in game and in the menus.");
        ui.check(L"Wait for the display's refresh (VSync)", {L"Display", L"VSync"}, Config::display.vsync)
            .enabledIf(d3d9)
            .tip(L"Show each frame on the display's refresh (no tearing). Off: show frames right away. "
                 L"Needs the SacredBild (Direct3D 9) renderer.");

        ui.column();
        ui.group(L"Camera");
        ui.combo(L"Zoom:", {L"Camera", L"Zoom"},
              {{L"Smooth", L"Smooth"}, {L"Steps", L"Steps"}, {L"Original (3 steps)", L"Original"}},
              Config::camera.zoom == Config::Camera::Zoom::Smooth  ? L"Smooth"
                  : Config::camera.zoom == Config::Camera::Zoom::Steps ? L"Steps" : L"Original")
            .tip(L"Smooth: any zoom between the limits, with a slight easing; numpad + / -, the controller's zoom buttons "
                 L"and the mouse wheel (the right stick) zoom.\nSteps: one step per press, from the list in the ini "
                 L"([Camera] ZoomSteps).\nOriginal: the game's own three steps.");
        ui.combo(L"Closest zoom:", {L"Camera", L"ZoomMin"}, zoomChoices({0.25, 0.3, 0.35, 0.4, 0.5, 0.6, 0.75}, 0.5f),
              Fmt::format(L"{}", Config::camera.zoomMin))
            .enabledIf([](const Form& f) { return f.value(L"Camera", L"Zoom") != L"Original"; })
            .tip(L"How close the camera may come. The original game stops at 50 %; the hero is twice the size there at "
                 L"most. Closer shows fewer tiles at a larger size (it is sharpest at 100 %).");
        ui.combo(L"Farthest zoom:", {L"Camera", L"ZoomMax"}, zoomChoices({1.0, 1.25, 1.5, 2.0, 2.5}, 2.0f),
              Fmt::format(L"{}", Config::camera.zoomMax))
            .enabledIf([](const Form& f) { return f.value(L"Camera", L"Zoom") != L"Original"; })
            .tip(L"How far the camera may go back. The original game's limit is 200 %; far views draw many more tiles.");
        ui.check(L"Zoom with the mouse wheel", {L"Camera", L"ZoomWheel"}, Config::camera.zoomWheel)
            .enabledIf([](const Form& f) { return f.value(L"Camera", L"Zoom") != L"Original"; })
            .tip(L"The mouse wheel (the controller's right stick) zooms while the cursor is over the world, not over a "
                 L"window.");
        ui.group(L"Screenshots");
        ui.combo(L"Format:", {L"Screenshot", L"Format"}, {{L"PNG", L"png"}, {L"JPEG (smaller)", L"jpg"}},
              Config::screenshot.jpeg ? L"jpg" : L"png")
            .tip(L"Print Screen and Ctrl+B save the whole screen as Capture\\shotNNNN.png (or .jpg) in the game folder.");

        ui.page(L"Graphics");
        ui.group(L"Renderer");
        ui.combo(L"Renderer:", {L"DDraw", L"Backend"},
              {{L"SacredBild (Direct3D 9)", L"d3d9"}, {L"Another ddraw.dll (chain-loaded)", L"chain"}},
              Config::ddraw.d3d9 ? L"d3d9" : L"chain")
            .tip(L"SacredBild (Direct3D 9): SacredBild runs the game's DirectDraw / Direct3D 7 on Direct3D 9 itself.\n"
                 L"Another ddraw.dll: the one set under DirectDraw (DDrawCompat or another wrapper), else Windows' own.");
        ui.text(L"Most of what follows needs the SacredBild renderer; with another one it is grayed out.");
        ui.group(L"Picture");
        ui.combo(L"Antialiasing (SMAA):", {L"Render", L"SMAA"},
              {{L"Off", L"Off"}, {L"Low", L"Low"}, {L"Medium", L"Medium"}, {L"High", L"High"}},
              std::array{L"Off", L"Low", L"Medium", L"High"}[std::clamp(Config::render.smaa, 0, 3)])
            .enabledIf(d3d9)
            .tip(L"Smooths jagged edges in the game world with SMAA (the interface stays sharp). Higher presets find more "
                 L"edges and cost a little more GPU time. Needs the SacredBild (Direct3D 9) renderer.");
        ui.check(L"Smooth textures on characters", {L"Render", L"ModelTextures"}, Config::render.modelTextures)
            .enabledIf(d3d9)
            .tip(L"Skin and cloth without the bands of the game's 16 shades a color, and no flickering of their details from far away.");
        ui.check(L"Spells and weapons light the ground", {L"Render", L"SpellLights"}, Config::render.spellLights)
            .tip(L"Fire makes the ground around it orange, poison green; glowing weapons and torches light it too. By day it is faint, "
                L"at night and in dungeons strong.");
        ui.combo(L"Texture filtering:", {L"Render", L"TextureFilter"},
              {{L"Point (original, sharp)", L"Point"}, {L"Sharp (crisp texels, soft edges)", L"Sharp"},
               {L"Bilinear (smoother when zoomed in)", L"Bilinear"}},
              std::array{L"Point", L"Sharp", L"Bilinear"}[std::clamp(Config::render.textureFilter, 0, 2)])
            .tip(L"How the game world's textures are sampled. Point is the original look: sharp, blocky when zoomed in. "
                 L"Sharp keeps the texels crisp and softens only the edges between them (SacredBild Direct3D 9 renderer; "
                 L"draws it can't do that way stay point sampled). Bilinear smooths the ground and sprites when zoomed in, "
                 L"but can show faint seams or dark fringes where a texture sheet's neighbouring images or colour-keyed "
                 L"edges blend in. The interface follows 'Smooth UI scaling'.");
        ui.column();
        ui.group(L"Speed");
        ui.check(L"Animate characters on the GPU", {L"Render", L"GpuSkinning"}, Config::render.gpuSkinning)
            .enabledIf(d3d9)
            .tip(L"Animate (skin) characters and their shadows in a vertex shader instead of on the CPU. "
                 L"Needs the SacredBild (Direct3D 9) renderer.");
        ui.check(L"Keep the ground on the GPU", {L"Render", L"GroundMesh"}, Config::render.groundMesh)
            .enabledIf(d3d9)
            .tip(L"Keep the ground's tiles and their blend layers in vertex buffers, built once as they come into view, "
                 L"and draw them in a few calls per frame instead of rebuilding every tile each frame. "
                 L"Needs the SacredBild (Direct3D 9) renderer.");

        ui.group(L"DirectDraw");
        ui.edit(L"Chain ddraw:", {L"DDraw", L"Chain"}, Config::ddraw.chain)
            .enabledIf([](const Form& f) { return !d3d9(f); })
            .tip(L"Another ddraw.dll renderer: the ddraw.dll to load behind SacredBild, relative to the game folder "
                 L"(DDrawCompat or another wrapper). Empty = Windows' own ddraw.dll.");
        ui.edit(L"d3d9.dll:", {L"DDraw", L"D3D9"}, Config::ddraw.d3d9Path)
            .enabledIf(d3d9)
            .tip(L"SacredBild (Direct3D 9) renderer: the d3d9.dll to use, e.g. DXVK's (relative to the game folder or "
                 L"absolute). Empty: a d3d9.dll next to the game exe if there is one, else Windows' own.");
        ui.check(L"Movies through Media Foundation", {L"DDraw", L"MediaFoundation"}, iniMediaFoundation(ini))
            .enabledIf([](const Form& f) { return !d3d9(f); })
            .tip(L"Play the intro and cutscene movies through Media Foundation instead of the game's DirectShow path "
                 L"(the window stays responsive). Always on with the SacredBild (Direct3D 9) renderer.");

        ui.page(L"Interface");
        ui.group(L"Size");
        ui.combo(L"UI size:", {L"UI", L"Scale"}, uiScales(), Config::ui.scale > 0.0f ? Fmt::format(L"{}", Config::ui.scale) : L"0")
            .tip(L"The game's 1024 x 768 interface is drawn centered and scaled. Fit = as large as fits the screen "
                 L"height; a percentage = a fixed size (100 % = native pixels), capped at what fits.");
        ui.check(L"Use the UI size in the menus too", {L"UI", L"ScaleMode"}, Config::ui.scaleMenus)
            .values(L"Full", L"InGame")
            .enabledIf([](const Form& f) { return f.value(L"UI", L"Scale") != L"0"; })
            .tip(L"Use the UI size for the menus, the full-screen windows in game (options, save/load, map) and the "
                 L"loading screen too. Off: those are stretched over the whole screen.");
        ui.check(L"Smooth UI scaling (bilinear filtering)", {L"UI", L"LinearFilter"}, Config::ui.linearFilter)
            .tip(L"Bilinear filtering for the scaled interface. Off: the game's sharp point sampling.");
        ui.group(L"Mouse and controller");
        ui.check(L"Keep the mouse inside the game window", {L"Display", L"ClipCursor"}, Config::display.clipCursor)
            .tip(L"Keep the mouse inside the game window while it is in the foreground (multiple monitors, a smaller "
                 L"window on a wide screen). Hold Alt to move the mouse out of the window.");
        ui.check(L"Play with a controller", {L"Controller", L"Enabled"}, Config::controller.enabled)
            .tip(L"Play with a controller (Xbox, PlayStation, Switch), as in Diablo 2 Resurrected: the left stick walks, the "
                 L"buttons attack the nearest enemy, cast combat arts, drink potions and open windows. Whatever you used "
                 L"last, controller or keyboard and mouse, is in charge. Its buttons and settings are in the game's "
                 L"Options when you open them with the controller (SacredBild (Direct3D 9) renderer).");
        ui.group(L"Look");
        ui.check(L"Classic interface (Sacred before Underworld)", {L"UI", L"Classic"}, Config::ui.classic)
            .tip(L"Sacred's own interface from before Underworld, which Sacred Gold still contains: the gold HUD with "
                 L"green vines, the windows' gold frames, the old main menu with its stone portal and the blue loading "
                 L"bar.");
        ui.check(L"Sacred 1.x main menu", {L"UI", L"ClassicMenu"}, Config::ui.classicMenu)
            .enabledIf([](const Form& f) { return f.on(L"UI", L"Classic"); })
            .tip(L"The main menu as Sacred 1.x had it: \"New Campaign\" instead of \"Ancaria Campaign\", and no "
                 L"\"Underworld Campaign\" (its campaign can't be started then).");
        ui.edit(L"Sacred 1.x folder:", {L"UI", L"ClassicFolder"}, Config::ui.classicFolder)
            .enabledIf([](const Form& f) { return f.on(L"UI", L"Classic"); })
            .tip(L"Optional: the folder of a Sacred 1.x install (e.g. C:\\Program Files (x86)\\Sacred). Sacred Gold keeps "
                 L"no copy of two of its interface textures (the frames of the portrait and the dialogs, the small "
                 L"icons) nor of the loading screen's picture; with it they look as in Sacred 1.x too.");

        ui.column();
        ui.group(L"HUD layout");
        ui.check(L"Show the regeneration time over the combat art slots", {L"UI", L"ArtTimers"}, Config::ui.artTimers)
            .tip(L"In game, the seconds a combat art, spell or combo on the taskbar still needs to regenerate, over its "
                 L"slot.");
        ui.check(L"Show how many potions are left over the potion buttons", {L"UI", L"PotionCounts"}, Config::ui.potionCounts)
            .tip(L"In game, the number of potions of each kind in the backpack, over the taskbar's potion buttons "
                 L"(shown with the game's option for them).");
        ui.check(L"Show the effects on the hero beside the portrait", {L"UI", L"EffectsBar"}, Config::ui.effectsBar)
            .tip(L"In game, a row of the game's icons left of the hero's portrait: the combat arts and spells working on "
                 L"the hero (its own, the party's, monsters' curses) and poison, each with the time it has left. The "
                 L"cursor over an icon shows what it gives. Also the effects on your companions and on the enemy you "
                 L"point at, and the last seconds of the creatures you summon.");
        ui.check(L"Show the caves you have found on the world map", {L"UI", L"MapCaves"}, Config::ui.mapCaves)
            .tip(L"On the world map, a mark for each cave whose mouth your hero has uncovered. The cursor over it shows what "
                 L"it is.");
        ui.check(L"Darken unexplored land on the world map", {L"UI", L"MapUnexplored"}, Config::ui.mapUnexplored)
            .tip(L"On the world map, the parts of the world where your hero has not been are darker.");
        ui.check(L"Place the HUD windows at the screen edges", {L"UI", L"Anchor"}, Config::ui.anchor)
            .tip(L"In game, place the taskbar, minimap, inventory and the other HUD windows at the screen edges, at the "
                 L"positions below. Off: the whole interface stays in the centered 1024 x 768 area.");
        ui.beginEnabledIf([](const Form& f) { return f.on(L"UI", L"Anchor"); });
        ui.text(L"Each window keeps its 1024 x 768 layout and moves to its place below; windows at the same place keep "
                L"their original arrangement.");
        ui.label(L"");
        ui.sameLine();
        ui.label(L"Horizontal").width(100);
        ui.sameLine();
        ui.label(L"Vertical").width(100);
        const auto position = [](const wchar_t* low, const wchar_t* high) {
            return [=](int v) {
                return v == 0 ? std::wstring(low) : v == 2048 ? std::wstring(tr(L"Center")) : v == 4096 ? std::wstring(high)
                                                                                                    : trf(L"Custom ({})", v);
            };
        };
        for (const HudWindow& window : kHudWindows)
        {
            const Config::Ui::Position& pos = Config::ui.*window.position;
            ui.label(window.label).tip(window.tip);
            ui.sameLine();
            ui.combo(nullptr, {L"UI.Layout", window.key, 0}, {0, 2048, 4096}, pos.x, position(L"Left", L"Right"))
                .width(100)
                .tip(L"Against the left edge, centered or against the right edge of the room the screen leaves around "
                     L"the 1024 x 768 layout at the current UI size.");
            ui.sameLine();
            ui.combo(nullptr, {L"UI.Layout", window.key, 1}, {0, 2048, 4096}, pos.y, position(L"Top", L"Bottom"))
                .width(100)
                .tip(L"Against the top edge, centered or against the bottom edge of the room the screen leaves around "
                     L"the 1024 x 768 layout at the current UI size.");
        }
        ui.button(L"Defaults", [](Form& f) {
              const Config::Ui defaults;
              for (const HudWindow& window : kHudWindows)
              {
                  const Config::Ui::Position& pos = defaults.*window.position;
                  f.set(L"UI.Layout", window.key, Fmt::format(L"{},{}", pos.x, pos.y));
              }
          })
            .tip(L"Back to SacredBild's default positions.");
        ui.endEnabledIf();

        // The defaults are the game's, which it writes into Settings.cfg for a key it misses.
        ui.page(L"Game");
        ui.group(L"Interface");
        ui.check(L"Show the potion buttons over the taskbar", {kGameCfg, L"SHOWPOTIONS"}, gameValue(game, L"SHOWPOTIONS", 1) != 0)
            .tip(L"The potion buttons (Space, Q, W, E, R) in an arc over the taskbar's center, greyed out for potions the "
                 L"hero has none of. Off: nothing shows when the potions run out.");
        ui.check(L"Weapon and combat art slots go together", {kGameCfg, L"COMBINE_SLOTS"}, gameValue(game, L"COMBINE_SLOTS", 0) != 0)
            .tip(L"One key selects the weapon slot and the combat art slot of the same number. Off: each is selected on "
                 L"its own.");
        ui.check(L"Item names in the color of their kind", {kGameCfg, L"UNIQUE_COLOR"}, gameValue(game, L"UNIQUE_COLOR", 1) != 0)
            .tip(L"The names of the items on the ground in the color of their kind (unique, set, ...). Off: all white, "
                 L"except items for the hero's class, in its color.");
        ui.check(L"Heroes' names without Alt", {kGameCfg, L"SHOW_HEROINFO"}, gameValue(game, L"SHOW_HEROINFO", 0) != 0)
            .tip(L"In network games, the other heroes' names over them all the time, not only while Alt is held.");
        ui.combo(L"Low life warning at:", {kGameCfg, L"WARNING_LEVEL"}, {10, 15, 20, 25, 30, 40, 50},
              gameValue(game, L"WARNING_LEVEL", 25), [](int n) { return n == 25 ? trf(L"{} % (original)", n) : Fmt::format(L"{} %", n); })
            .tip(L"The screen flashes red once as the hero's life falls below this share of its maximum.");
        ui.check(L"Damage icons on the weapon slots", {kGameCfg, L"TASKBAR_ICONS"}, gameValue(game, L"TASKBAR_ICONS", 1) != 0)
            .tip(L"Small icons under the weapon slots of the taskbar for the kinds of damage each does: physical, fire, magic, "
                 L"poison.");
        ui.check(L"Show who you point at", {kGameCfg, L"SHOW_ENEMYINFO"}, gameValue(game, L"SHOW_ENEMYINFO", 1) != 0)
            .tip(L"The panel with an enemy's name, level and life while the cursor is on it.");
        ui.check(L"Smooth letters", {kGameCfg, L"FONTAA"}, gameValue(game, L"FONTAA", 1) != 0)
            .tip(L"Draw the game's letters with smooth edges. Off: hard ones.");
        ui.group(L"World");
        ui.check(L"Shake the screen", {kGameCfg, L"SCREEN_QUAKE"}, gameValue(game, L"SCREEN_QUAKE", 1) != 0)
            .tip(L"Let the game shake the screen where it does. Off: it never shakes.");
        ui.combo(L"Nights:", {kGameCfg, L"NIGHT_DARKNESS"},
              {{L"Darkest", L"0"}, {L"Darker", L"25"}, {L"Original", L"50"}, {L"Brighter", L"75"}, {L"Brightest", L"100"}},
              std::to_wstring(gameValue(game, L"NIGHT_DARKNESS", 50)))
            .tip(L"How dark the world gets at night.");
        ui.group(L"Music (SacredBild)");
        ui.check(L"Music without pauses, at night too", {L"Game", L"SteadyMusic"}, Config::game.steadyMusic)
            .tip(L"The land's music plays on. Off: as the game does, three minutes of music, then three of the land's own sounds "
                 L"(wind, birds), and only those at night.");
        ui.column();
        ui.group(L"Message lines over the world");
        ui.combo(L"Lines at once:", {kGameCfg, L"CHAT_LINES"}, {4, 6, 8, 12, 16, 20}, gameValue(game, L"CHAT_LINES", 8),
              [](int n) { return n == 8 ? trf(L"{} (original)", n) : std::to_wstring(n); })
            .tip(L"How many chat and game message lines show over the world at once.");
        ui.combo(L"Each line for:", {kGameCfg, L"CHAT_DELAY"}, {4, 8, 15, 30, 60}, gameValue(game, L"CHAT_DELAY", 8),
              [](int n) { return n == 8 ? trf(L"{} s (original)", n) : Fmt::format(L"{} s", n); })
            .tip(L"How long a message line stays before it fades out.");
        ui.check(L"Half transparent", {kGameCfg, L"CHAT_ALPHA"}, gameValue(game, L"CHAT_ALPHA", 0) != 0)
            .values(L"127", L"0")
            .tip(L"Draw the message lines half transparent.");
        ui.group(L"New heroes");
        ui.check(L"Start with the class's two skills", {kGameCfg, L"DEFAULT_SKILLS"}, gameValue(game, L"DEFAULT_SKILLS", 1) != 0)
            .tip(L"A new hero starts with the two skills of its class chosen. Off: it starts with none, and you pick its "
                 L"first ones yourself.");
        ui.text(L"These are the game's own settings, which its Options window doesn't show. They are kept in its "
                L"Settings.cfg.");
        ui.group(L"Single player (SacredBild)");
        ui.check(L"Pause while another window is in front", {L"Game", L"PauseInBackground"}, Config::game.pauseInBackground)
            .tip(L"A single player game waits while you use another program, as the original game did. Off: it goes on in "
                 L"the background. Network games always go on.");

        ui.page(L"Fights");
        ui.group(L"Texts floating over the world");
        ui.check(L"The damage", {L"UI", L"FloatingDamage"}, Config::ui.floatingDamage)
            .tip(L"The number over whoever is struck.");
        ui.check(L"The color of each kind of damage", {L"UI", L"DamageColors"}, Config::ui.damageColors)
            .enabledIf([](const Form& f) { return f.on(L"UI", L"FloatingDamage"); })
            .tip(L"The damage you do is yellow if physical, orange if fire, blue if magic and green if poison. A blow of several "
                 L"kinds shows each one's part, like 120+38. Your companions' is paler. Off: all yellow, as in the game.");
        ui.check(L"Red edges when your health is low", {L"UI", L"LowHealthEdges"}, Config::ui.lowHealthEdges)
            .tip(L"Below a quarter of your health the edges of the view turn red, the more the less you have left. They don't blink.");
        ui.check(L"The blows that miss", {L"UI", L"FloatingMisses"}, Config::ui.floatingMisses)
            .tip(L"The word \"Miss\" over whoever a blow of yours, or a blow at you, does not hit. The game shows nothing.");
        ui.check(L"The life you win back", {L"UI", L"FloatingHealing"}, Config::ui.floatingHealing)
            .tip(L"In green, what a potion, a spell or a weapon that steals life gives you. Not what comes back by itself.");
        ui.check(L"The gold", {L"UI", L"FloatingGold"}, Config::ui.floatingGold)
            .tip(L"The gold you pick up.");
        ui.check(L"The experience", {L"UI", L"FloatingExperience"}, Config::ui.floatingExperience)
            .tip(L"The experience you earn.");
        ui.combo(L"Their size:", {L"UI", L"FloatingSize"}, {{L"Small", L"Small"}, {L"Original", L"Normal"}, {L"Large", L"Large"}},
              std::array{L"Small", L"Normal", L"Large"}[std::clamp(Config::ui.floatingSize, 0, 2)])
            .tip(L"The size of all these texts, in the game's own letters.");
        ui.column();
        ui.group(L"The enemy you point at");
        ui.check(L"Its life and resistances in numbers", {L"UI", L"EnemyDetails"}, Config::ui.enemyDetails)
            .enabledIf([](const Form& f) { return f.on(kGameCfg, L"SHOW_ENEMYINFO"); })
            .tip(L"The panel with its name also shows its life and its resistances in numbers, and two chances, like 83% / 35%: how "
                 L"often you hit it and how often it hits you. Off: the game's own panel. Needs \"Show who you point at\" on the "
                 L"Game page.");
        ui.group(L"Your combat arts");
        ui.check(L"Show their levels in the inventory", {L"UI", L"ArtLevels"}, Config::ui.artLevels)
            .tip(L"On the Combat Arts page of the inventory, each art shows its level on its picture.");
        ui.check(L"Show on the ground where they go", {L"UI", L"AimMarks"}, Config::ui.aimMarks)
            .tip(L"While a spell or combat art that goes to a place is ready on the right mouse button, a ring under the cursor "
                 L"shows how far it reaches, or where your hero ends with Phase Shift, Mongoose and Time Control. It is red where "
                 L"it can't be made.");
        ui.group(L"Your steps");
        ui.check(L"Walk all the way to where you clicked", {L"Game", L"WalkOn"}, Config::game.walkOn)
            .tip(L"The hero finds the whole way to where you clicked, around walls and through closed doors, which he opens, "
                 L"also to an enemy he attacks. Off: as in the game, he runs straight at the place and stops at the first "
                 L"wall.");
        ui.group(L"The game's rules");
        ui.check(L"Area attacks reach into the next sector", {L"Game", L"AreaSectors"}, Config::game.areaSectors)
            .tip(L"The game's area collector (Multi-Hit, area attacks) searches a neighbouring sector only when the spot "
                 L"is within 80 units of it, so a bigger area missed the creatures next door. On: the eight neighbouring "
                 L"sectors are always searched (each creature is still tested against the area). Off: as the game does.");
        ui.check(L"Items' chance of open wounds wounds the foe", {L"Game", L"OpenWounds"}, Config::game.openWounds)
            .tip(L"An item's \"Chance of open wounds\" wounds the foe its wearer strikes. The game counted the struck "
                 L"creature's own items instead (a monster wears none), so the hero's items never wounded anything; "
                 L"the sets' chance always worked. Changes the balance. Off: as the game does.");

        ui.page(L"Items");
        ui.group(L"In the backpack");
        ui.check(L"Color the cells by the items' quality", {L"UI", L"QualityCells"}, Config::ui.qualityCells)
            .tip(L"In the backpack, the stash and the shops, the cells under an item are gray, blue for magic items, yellow for rare "
                 L"ones, gold for unique ones and green for the parts of a set. Off: all blue, as in the game. Red still marks what "
                 L"your hero can't use.");
        ui.column();
        ui.group(L"On the ground");
        ui.check(L"Describe the item you point at", {L"UI", L"GroundItems"}, Config::ui.groundItems)
            .tip(L"The cursor over an item on the ground shows its whole description, so that you can leave what you don't need. Off: "
                 L"only its name, as in the game.");
        ui.check(L"Show unique items and sets on the area map", {L"UI", L"MapValuables"}, Config::ui.mapValuables)
            .tip(L"On the map that Tab opens, a dot for each unique item (orange) and each part of a set (green) that lies on the ground "
                 L"where your hero has been.");
        ui.check(L"A sound when one drops", {L"Game", L"ValuableDrops"}, Config::game.valuableDrops)
            .tip(L"A chime when an enemy drops a unique item or a part of a set, like the one the game has for runes.");

        keysPage(ui);

        ui.page(L"Language");
        ui.group(L"The game's language");
        const auto setting = game.find(L"LANGUAGE");
        const std::wstring current = setting != game.end() ? setting->second : L"US";
        const Languages there = languages(gameDir, current);
        ui.combo(L"Texts:", {kGameCfg, L"LANGUAGE"}, there.texts, current)
            .width(200)
            .tip(L"The language of everything you read in the game. What a language has no text for stays in the game's own: a "
                 L"translation of the first Sacred has none of Underworld's texts.");
        ui.combo(L"Voices:", {L"Language", L"Speech"}, there.voices, Config::language.speech)
            .width(200)
            .tip(L"The language of everything you hear. It may be another one than the texts'.");
        ui.combo(L"This window:", {L"Launcher", L"Language"}, {{L"As Windows", L""}, {L"English", L"EN"}, {L"Espa\u00F1ol", L"ES"}},
              Config::launcher.language)
            .width(200)
            .tip(L"The language of this window.");
        ui.group(L"Add a language");
        ui.text(L"From another install of Sacred or Sacred Gold, or from a translation you downloaded. SacredBild takes its "
                L"texts, its voices and the letters it needs, and leaves the other install as it is.");
        ui.button(L"From a folder...", [gameDir](Form& f) {
            if (const std::wstring path = pick(f.window(), true); !path.empty())
            {
                addLanguage(f, gameDir, path);
            }
        }).tip(L"The folder of the other install, the one with Sacred.exe, or an unpacked translation.");
        ui.sameLine();
        ui.button(L"From a file...", [gameDir](Form& f) {
            if (const std::wstring path = pick(f.window(), false); !path.empty())
            {
                addLanguage(f, gameDir, path);
            }
        }).tip(L"A .zip, .7z or .rar with a translation, a global.res (texts) or a sound.pak (voices).");
        ui.text(L"You can also drop a folder or a file on this window.");
        ui.dropped([gameDir](Form& f, const std::wstring& path) { addLanguage(f, gameDir, path); });

        ui.page(L"Network");
        ui.group(L"LAN games");
        ui.check(L"Announce hosted games on every adapter", {L"Net", L"Relay"}, Config::net.relay)
            .tip(L"Hosting: the gameserver Sacred starts for your game announces it on every network adapter (VPN "
                 L"adapters included) with that adapter's address, and to players who list your PC under Hosts.");
        ui.check(L"Send game messages right away", {L"Net", L"NoDelay"}, Config::net.noDelay)
            .tip(L"Send each message to the server right away in both data flow modes. With MODEM/ISDN the game holds "
                 L"small messages back until the previous one is acknowledged (Nagle's algorithm), adding latency. "
                 L"Off = as the game does.");
        ui.edit(L"UDP port:", {L"Net", L"Port"}, std::to_wstring(Config::net.port))
            .digits()
            .width(32)
            .tip(L"Hosting: UDP port for players who list the host under Hosts, for the UDP game connection and for "
                 L"the matchmaker (allow it in the firewall on the host).");
        ui.sameLine();
        ui.edit(L"Join timeout (s):", {L"Net", L"JoinTimeout"}, std::to_wstring(Config::net.joinTimeout))
            .digits()
            .width(28)
            .tip(L"Hosting: seconds a joining player has to send its first message to the gameserver. The game allows "
                 L"5, which slow or distant connections can miss (\"connect timed out\"). Minimum 5.");
        ui.edit(L"Hosts:", {L"Net", L"Hosts"}, widen(Config::net.hosts))
            .tip(L"Joining: PCs whose LAN games should show up although their broadcasts don't reach you (VPNs like "
                 L"WireGuard or Tailscale). Comma-separated IP addresses or names, e.g. 10.8.0.2, 10.8.0.3:2105");
        ui.button(L"Check the firewall...", [gameDir](Form& f) { tellFirewall(f, gameDir); })
            .tip(L"Whether Windows' firewall lets others reach the games you host. Only looks, changes nothing.");
        ui.column();
        ui.group(L"Online games");
        ui.check(L"Game connection over UDP", {L"Net", L"Udp"}, Config::net.udp)
            .tip(L"Carry the game connection over UDP instead of TCP when the other side has this on too: lost "
                 L"packets are resent after about one round trip instead of after 300 ms and more, the connection "
                 L"recovers right away after an outage, and survives a change of your address (Wi-Fi to mobile). "
                 L"Joining a host without it connects over TCP as before. Hosting: allow the UDP port in the "
                 L"firewall.");
        ui.combo(L"Prefer:", {L"Net", L"Prefer"}, {{L"IPv6", L"IPv6"}, {L"IPv4", L"IPv4"}},
              Config::net.preferIpv6 ? L"IPv6" : L"IPv4")
            .enabledIf([](const Form& f) { return f.on(L"Net", L"Udp"); })
            .tip(L"Joining a host that has both IPv4 and IPv6 addresses: the UDP connection is tried over this one "
                 L"first, and over the other one as well if there is no answer within a second.");
        ui.edit(L"Matchmaker:", {L"Net", L"Matchmaker"}, widen(Config::net.matchmaker))
            .tip(L"A SacredBild matchmaking server (name or address, optionally :port, default 2107). Its games show "
                 L"up in the LAN list, and joining one gets you introduced to the host, so that hosts don't need "
                 L"port forwarding (needs the UDP game connection on both sides). Empty = none.");
        ui.check(L"Publish hosted games at the matchmaker", {L"Net", L"Publish"}, Config::net.publish)
            .enabledIf([](const Form& f) { return !f.value(L"Net", L"Matchmaker").empty(); })
            .tip(L"Hosting: list your games at the matchmaker. Its web page shows their name and players, not your "
                 L"address; the SacredBild players it lists them for get the address, as they need it to connect.");
        ui.group(L"Discord");
        ui.check(L"Show what you play in Discord", {L"Discord", L"RichPresence"}, Config::discord.richPresence)
            .tip(L"Discord shows under your name what you do in Sacred: the menus, single player or online, your "
                 L"hero (name, class, level, difficulty) and the region. Needs the Discord app running on this PC.");

        helpPage(ui, gameDir, known);
        newsPage(ui);

        ui.page(L"Advanced");
        ui.text(L"Leave these as they are unless something doesn't work or you are measuring.");
        ui.group(L"Rendering");
        ui.combo(L"Frames queued:", {L"Display", L"MaxFrameLatency"}, {1, 2, 3}, Config::display.maxFrameLatency,
              [](int n) { return n <= 0 ? std::wstring(L"Driver default") : n == 1 ? std::wstring(L"1 (lowest latency)") : std::to_wstring(n); })
            .enabledIf(d3d9)
            .tip(L"Frames the CPU may prepare ahead of the GPU. 1 = lowest input latency. "
                 L"Needs the SacredBild (Direct3D 9) renderer.");
        ui.combo(L"Texture memory:", {L"Render", L"TextureBudgetMB"}, {0, 256, 512, 1024, 2048}, Config::render.textureBudgetMB,
              [](int mb) { return mb ? Fmt::format(L"{} MB", mb) : std::wstring(L"Automatic"); })
            .tip(L"Texture memory the game may keep loaded. A zoomed-out view at a high resolution shows far more "
                 L"different ground textures than the original 1024 x 768. Automatic = the game's own value, at least 256 MB.");
        ui.combo(L"Off-screen poses:", {L"Render", L"OffscreenPoses"}, {1, 2, 4, 8}, Config::render.offscreenPoses,
              [](int n) { return n <= 1 ? std::wstring(L"Every frame") : n == 2 ? std::wstring(L"Every 2nd frame") : trf(L"Every {}th frame", n); })
            .enabledIf([](const Form& f) { return d3d9(f) && f.on(L"Render", L"GpuSkinning"); })
            .tip(L"Characters not drawn in the last frames get their skeleton posed this often instead of every frame "
                 L"(most animated characters are off screen). Every frame = as the game does. Needs GPU animation.");
        ui.check(L"Merge draw calls", {L"Render", L"Batch"}, Config::render.batch)
            .tip(L"Merge the world view's thousands of small draw calls into few large ones. Off = draw as the game does.");
        ui.indent();
        ui.beginEnabledIf(batching);
        ui.check(L"Let the GPU clip merged draws", {L"Render", L"BatchNoClip"}, Config::render.batchNoClip)
            .tip(L"Let the GPU clip merged draws instead of Direct3D 7 on the CPU.");
        ui.check(L"Vertex buffers for merged draws", {L"Render", L"BatchVertexBuffer"}, Config::render.batchVertexBuffer)
            .tip(L"Hand merged draws to Direct3D in vertex buffers instead of plain memory.");
        ui.check(L"Merge 3D models too", {L"Render", L"BatchModels"}, Config::render.batchModels)
            .tip(L"Send 3D models (characters and their shadows) through the same vertex buffers, merged where they can be.");
        ui.check(L"Merge the ground's quads directly", {L"Render", L"BatchGround"}, Config::render.batchGround)
            .tip(L"Hand the ground's quads to the merging directly instead of through three device calls per quad.");
        ui.check(L"Merge the sprites' quads directly", {L"Render", L"BatchSprites"}, Config::render.batchSprites)
            .tip(L"Hand the objects' and water's quads to the merging directly instead of through two device calls each time "
                 L"the texture changes, and the sparkles over items on the ground in one call per texture.");
        ui.check(L"Texture atlas:", {L"Render", L"Atlas"}, Config::render.atlas)
            .tip(L"Copy small textures into large shared pages so draws with different textures can be merged too.");
        ui.indent();
        ui.beginEnabledIf([](const Form& f) { return f.on(L"Render", L"Atlas"); });
        ui.combo(nullptr, {L"Render", L"AtlasPageSize"}, {2048, 4096, 8192, 16384}, Config::render.atlasPageSize,
              [](int px) { return Fmt::format(L"{} px", px); })
            .tip(L"Atlas page size in texels (clamped to what the GPU supports).");
        ui.sameLine();
        ui.combo(nullptr, {L"Render", L"AtlasPages"}, {1, 2, 3, 4}, Config::render.atlasPages,
              [](int n) { return n == 1 ? std::wstring(L"1 page") : trf(L"{} pages", n); })
            .tip(L"Atlas pages per texture format; the least recently used one is reused when full.");
        ui.sameLine();
        ui.combo(nullptr, {L"Render", L"AtlasMaxTextureSize"}, {128, 256, 512, 1024}, Config::render.atlasMaxTextureSize,
              [](int px) { return trf(L"up to {} px", px); })
            .tip(L"The largest texture copied into the atlas; larger ones are used directly.");
        ui.endEnabledIf();
        ui.endEnabledIf();
        ui.unindent();
        ui.unindent();
        ui.column();
        ui.group(L"Processor");
        ui.check(L"Animate on a second thread", {L"Render", L"AsyncAnimation"}, Config::render.asyncAnimation)
            .tip(L"Advance the 3D animations on a second thread while the frame starts drawing (needs a second CPU core).");
        ui.combo(L"Animation threads:", {L"Render", L"AnimationThreads"}, {0, 1, 2, 3, 4}, Config::render.animationThreads,
              [](int n) { return n == 1 ? std::wstring(L"1 (Granny's own)") : n == 0 ? std::wstring(L"Automatic") : std::to_wstring(n); })
            .tip(L"Threads that sample the characters' animations and pose their skeletons each frame, split by character. "
                 L"Automatic = CPU cores - 2, at most 4. 1 = as Granny does it, on one thread.");
        ui.check(L"Hash index for the map records", {L"Render", L"RecordIndex"}, Config::render.recordIndex)
            .tip(L"Hash index in front of the game's record caches (looked up for every ground tile and object).");
        ui.check(L"Light-weight sound lock", {L"Render", L"SoundLock"}, Config::render.soundLock)
            .tip(L"Guard the sound system with a user-mode lock instead of a kernel mutex: the frame takes it several "
                 L"times per object.");
        ui.check(L"Keep the game's files in memory", {L"Render", L"WarmFileCache"}, Config::render.warmFileCache)
            .tip(L"Read the game's pak files and music once in the background, so that the game's reads while playing "
                 L"come from Windows' file cache instead of the drive (each read from an idle drive was a hitch).");
        ui.check(L"Read small files from memory", {L"Render", L"MappedFiles"}, Config::render.mappedFiles)
            .tip(L"Read the game's smaller files (up to 64 MB, such as the ground's and the objects' paks) from memory "
                 L"instead of a system call per read: entering a world read them 512 bytes at a time, over a million calls.");
        ui.check(L"Faster math helpers", {L"Render", L"FastMath"}, Config::render.fastMath)
            .tip(L"Replace the game's slow x87 math (float to integer conversion, the teleporter ripple's sine and "
                 L"cosine) with faster code that gives the same results.");
        ui.check(L"Faster animation math", {L"Render", L"GrannySimd"}, Config::render.grannySimd)
            .tip(L"Replace the hottest x87 code of the animation library (bone name search, bone transforms and "
                 L"skinning matrices) with SSE2 that gives the same results.");

        ui.group(L"Diagnostics");
        ui.combo(L"Crash dumps:", {L"Debug", L"CrashDump"}, {{L"Off", L"0"}, {L"Small", L"1"}, {L"All memory (large)", L"2"}},
              std::to_wstring(Config::debug.crashDump))
            .tip(L"When the game crashes, write SacredBild-crash-<date>-<time>.dmp next to the game exe (please attach "
                 L"it to bug reports). Small = threads and the memory they point to; all memory = hundreds of MB.");
        ui.check(L"Frame statistics", {L"Debug", L"D3DStats"}, Config::debug.d3dStats)
            .width(86)
            .tip(L"Log draw-call statistics and frame timings once per second to SacredBild.log.");
        ui.sameLine();
        ui.check(L"UI trace", {L"Debug", L"UiTrace"}, Config::debug.uiTrace)
            .tip(L"Press Scroll Lock in game to log one frame of UI drawing (what is drawn where, and by which game "
                 L"code) and the tooltips shown during the next 5 seconds to SacredBild.log.");
        ui.check(L"Movie fallback", {L"Debug", L"MovieFallback"}, Config::debug.movieFallback)
            .width(86)
            .tip(L"Play the movies through the fallback (DirectShow into a system memory surface) even where Media "
                 L"Foundation works, as on systems without it (Windows 7, Windows N editions, Wine).");
        ui.sameLine();
        ui.check(L"Skinning check", {L"Debug", L"SkinCheck"}, Config::debug.skinCheck)
            .tip(L"Compare Granny's character skinning with SacredBild's own, logged every 10 seconds.");
        ui.check(L"Network trace", {L"Debug", L"NetTrace"}, Config::debug.netTrace)
            .tip(L"Log a timeline of connecting to the lobby or a gameserver: the connections' sends and receives and the "
                 L"game's waits for replies. With frame statistics every hitch is logged too.");
        ui.check(L"Animation threads check", {L"Debug", L"AnimationCheck"}, Config::debug.animationCheck)
            .enabledIf([](const Form& f) { return f.value(L"Render", L"AnimationThreads") != L"1"; })
            .tip(L"Every 2 seconds, sample the characters' animations and pose their skeletons on one thread and on the "
                 L"animation threads from the same state and compare the results (logged). A difference keeps them on one "
                 L"thread.");
        constexpr const wchar_t* kProfilerTip =
            L"Sample the presenting thread at this interval and write SacredBild-profile.txt every 15 seconds.";
        ui.check(L"Profiler, every", {L"Debug", L"Profiler"}, Config::debug.profiler).tip(kProfilerTip);
        ui.beginEnabledIf([](const Form& f) { return f.on(L"Debug", L"Profiler"); });
        ui.sameLine();
        ui.edit(nullptr, {L"Debug", L"ProfilerIntervalUs"}, std::to_wstring(Config::debug.profilerIntervalUs))
            .digits()
            .width(28)
            .tip(kProfilerTip);
        ui.sameLine();
        ui.label(L"\u00B5s");
        ui.endEnabledIf();

        ui.footer();
        ui.check(L"Don't show this window again", {L"Launcher", L"HideSettingsWindow"}, !Config::launcher.settingsWindow)
            .tip(L"Start the game right away from now on. To see this window again, hold Shift while the game starts "
                 L"or set HideSettingsWindow=0 in SacredBild.ini.");
        ui.buttons(L"Play", L"Exit");
    }

    BOOL CALLBACK firstResourceName(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR param)
    {
        auto& out = *reinterpret_cast<std::wstring*>(param);
        out = IS_INTRESOURCE(name) ? Fmt::format(L"#{}", reinterpret_cast<uintptr_t>(name)) : name;
        return FALSE;
    }

    // The exe's first icon group (the one Explorer shows) at the large and small icon sizes.
    class ExeIcons
    {
    public:
        ExeIcons()
        {
            const HMODULE exe = GetModuleHandleW(nullptr);
            std::wstring name;
            EnumResourceNamesW(exe, reinterpret_cast<LPCWSTR>(RT_GROUP_ICON), firstResourceName, reinterpret_cast<LONG_PTR>(&name));
            if (!name.empty())
            {
                big = load(exe, name, SM_CXICON, SM_CYICON);
                small = load(exe, name, SM_CXSMICON, SM_CYSMICON);
            }
        }

        ~ExeIcons()
        {
            for (HICON icon : {big, small})
            {
                if (icon)
                {
                    DestroyIcon(icon);
                }
            }
        }

        ExeIcons(const ExeIcons&) = delete;
        ExeIcons& operator=(const ExeIcons&) = delete;

        HICON big = nullptr;
        HICON small = nullptr;

    private:
        static HICON load(HMODULE exe, const std::wstring& name, int cx, int cy)
        {
            return static_cast<HICON>(LoadImageW(exe, name.c_str(), IMAGE_ICON, GetSystemMetrics(cx), GetSystemMetrics(cy), LR_DEFAULTCOLOR));
        }
    };

    // The game's own typefaces for the window, added for this process only while it shows: the uncial of its menus
    // (font\CAROLING.TTF, "Carolingia") and its Antiqua (font\ANTQS__.TTF or AntiquaSSK.TTF, "AntiquaSSK"). Where
    // the install has neither, Palatino Linotype. No font ships with SacredBild.
    class GameFonts
    {
    public:
        struct File
        {
            std::wstring path;
            const wchar_t* family;
        };

        // `titles`: the accented letters the display face has to have.
        GameFonts(const std::wstring& gameDir, const std::wstring& titles)
        {
            // Gold's Carolingia lacks some accents. Then: the one of a language that was added (LanguageFiles), or the
            // face of the texts. CyrillicChancellor is no help, it draws Cyrillic letters in the accents' places.
            const std::wstring own = gameDir + L"\\font\\";
            const File antiqua[] = {{own + L"ANTQS__.TTF", L"AntiquaSSK"}, {own + L"AntiquaSSK.TTF", L"AntiquaSSK"}};
            body = first({antiqua[0], antiqua[1]}, Ui::letters());
            display = first({{own + L"CAROLING.TTF", L"Carolingia"},
                                {gameDir + L"\\scripts\\sp\\font\\CAROLING.TTF", L"Carolingia"}, antiqua[0], antiqua[1]}, titles);
        }

        ~GameFonts()
        {
            for (const std::wstring& path : m_added)
            {
                RemoveFontResourceExW(path.c_str(), FR_PRIVATE, nullptr);
            }
        }

        GameFonts(const GameFonts&) = delete;
        GameFonts& operator=(const GameFonts&) = delete;

        std::wstring display, body;

    private:
        static constexpr const wchar_t* kFallback = L"Palatino Linotype";

        // The first of the files that is there and has the letters.
        std::wstring first(const std::vector<File>& files, const std::wstring& letters)
        {
            for (const File& file : files)
            {
                if (GetFileAttributesW(file.path.c_str()) == INVALID_FILE_ATTRIBUTES ||
                    AddFontResourceExW(file.path.c_str(), FR_PRIVATE, nullptr) <= 0)
                {
                    continue;
                }
                const HDC dc = CreateCompatibleDC(nullptr);
                const HFONT font = CreateFontW(-24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                    CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, file.family);
                const HGDIOBJ old = SelectObject(dc, font);
                const std::wstring missing = missingLetters(dc, letters);
                SelectObject(dc, old);
                DeleteObject(font);
                DeleteDC(dc);
                if (missing.empty())
                {
                    m_added.push_back(file.path);
                    return file.family;
                }
                RemoveFontResourceExW(file.path.c_str(), FR_PRIVATE, nullptr);
            }
            LOG("Settings window: no font of the game for its letters, Palatino Linotype instead");
            return kFallback;
        }

        std::vector<std::wstring> m_added;
    };

    // Writes the changed settings to the ini and to Settings.cfg; true if any were written to the ini.
    bool save(const std::vector<Ui::Change>& changes, const std::wstring& ini, const std::wstring& cfg)
    {
        std::vector<std::pair<std::wstring, std::wstring>> game;
        std::wstring written;
        for (const Ui::Change& change : changes)
        {
            if (change.section == kGameCfg)
            {
                game.emplace_back(change.name, change.value);
                continue;
            }
            if (!WritePrivateProfileStringW(change.section.c_str(), change.name.c_str(), change.value.c_str(), ini.c_str()))
            {
                const DWORD error = GetLastError();
                LOG("Settings window: writing [{}] {} failed: {}", ascii(change.section), ascii(change.name), error);
                MessageBoxW(nullptr,
                    trf(L"SacredBild couldn't save the settings to {} (error {}).\n\n"
                                L"The game starts with the settings saved there before.", ini, error).c_str(),
                    L"SacredBild", MB_OK | MB_ICONWARNING);
                break;
            }
            written += Fmt::format(L" [{}] {}={}", change.section, change.name, change.value);
        }
        std::wstring gameWritten;
        for (const auto& [name, value] : game)
        {
            gameWritten += Fmt::format(L" {}={}", name, value);
        }
        if (!game.empty() && !SettingsCfg::write(cfg, game))
        {
            LOG("Settings window: writing{} to Settings.cfg failed", ascii(gameWritten));
            MessageBoxW(nullptr, trf(L"SacredBild couldn't save the game's settings to {}.", cfg).c_str(),
                L"SacredBild", MB_OK | MB_ICONWARNING);
            gameWritten.clear();
        }
        LOG("Settings window: Play;{}{}", written.empty() && gameWritten.empty() ? " nothing changed" : ascii(written),
            gameWritten.empty() ? "" : " Settings.cfg:" + ascii(gameWritten));
        return !written.empty();
    }
}

// The window's own language counts at once: it is saved without waiting for Play, and the window is made anew in it.
static void followLanguage(Form& form, const std::wstring& ini)
{
    const std::wstring chosen = form.value(L"Launcher", L"Language");
    if (chosen == Config::launcher.language || form.choosing())
    {
        return;
    }
    Config::launcher.language = chosen;
    if (!WritePrivateProfileStringW(L"Launcher", L"Language", chosen.c_str(), ini.c_str()))
    {
        LOG("Settings window: writing its language failed: {}", GetLastError());
    }
    if (Ui::languageFor(ascii(chosen)) != Ui::language())
    {
        form.restart();
    }
}

bool SettingsWindow::wanted()
{
    // Sacred Gear's automation runs (-gear-auto, SACREDGEAR_AUTO=1) never wait for a window nobody can click.
    if (wcsstr(GetCommandLineW(), L"-gear-auto") || GetEnvironmentVariableW(L"SACREDGEAR_AUTO", nullptr, 0) > 0)
    {
        return false;
    }
    return Config::launcher.settingsWindow || (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
}

namespace
{
    std::wstring programOf(DWORD process)
    {
        wchar_t path[MAX_PATH] = {};
        DWORD length = MAX_PATH;
        const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
        const bool got = handle && QueryFullProcessImageNameW(handle, 0, path, &length);
        if (handle)
        {
            CloseHandle(handle);
        }
        const std::wstring all = got ? path : L"";
        return all.substr(all.find_last_of(L'\\') + 1);
    }

    // The window of a game that runs already: another process of a program named like this one's.
    HWND runningGame()
    {
        // The game's mark that it runs (multi_instance.cpp).
        const HANDLE mark = OpenMutexW(SYNCHRONIZE, FALSE, L"SACRED_INSTANCE");
        if (!mark)
        {
            return nullptr;
        }
        CloseHandle(mark);
        HWND found = nullptr;
        EnumWindows([](HWND window, LPARAM out) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            RECT client{};
            constexpr LONG kLeast = 600;        // no message box and no tool window
            wchar_t kind[16] = {};
            GetClassNameW(window, kind, static_cast<int>(std::size(kind)));
            // "#32770" is a dialog: this window of another start.
            if (process == GetCurrentProcessId() || !IsWindowVisible(window) || std::wcscmp(kind, L"#32770") == 0 || !GetClientRect(window, &client) ||
                (client.right < kLeast && !IsIconic(window)) || _wcsnicmp(programOf(process).c_str(), L"sacred", 6) != 0)
            {
                return TRUE;
            }
            *reinterpret_cast<HWND*>(out) = window;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&found));
        return found;
    }

    // Whether to go on to the settings although a game runs.
    bool startAnother()
    {
        const HWND game = runningGame();
        if (!game)
        {
            return true;
        }
        const int answer = MessageBoxW(nullptr, tr(L"Sacred is already running.\n\nDo you want to start it a second time? If not, the game that runs comes to the front."),
            L"SacredBild", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_SETFOREGROUND);
        LOG("Settings window: a game runs already, {}", answer == IDYES ? "another one starts" : "back to it");
        if (answer == IDYES)
        {
            return true;
        }
        if (IsIconic(game))
        {
            ShowWindowAsync(game, SW_RESTORE);
        }
        SetForegroundWindow(game);
        return false;
    }
}

bool SettingsWindow::show(HMODULE module, const std::wstring& gameDir, bool known)
{
    Ui::language(ascii(Config::launcher.language));
    if (!startAnother())
    {
        return false;
    }
    const std::wstring ini = gameDir + L"\\SacredBild.ini";
    const std::wstring cfg = gameDir + L"\\Settings.cfg";
    const ExeIcons icons;
    const std::shared_ptr<UpdateCheck::News> latest = Config::launcher.checkUpdates ? UpdateCheck::start(Config::launcher.checkUpdates == 2) : nullptr;
    std::unique_ptr<Form> form;
    Form::Result result;
    bool keep = false;
    const bool news = updated(ini);
    do
    {
        Ui::language(ascii(Config::launcher.language));
        const std::unique_ptr<Form> before = std::exchange(form, std::make_unique<Form>());
        declare(*form, gameDir, ini, SettingsCfg::read(cfg), known);
        if (before)
        {
            form->resume(*before);
        }
        else if (news)
        {
            form->startOn(L"What is new");
        }
        const GameFonts fonts(gameDir, form->displayLetters());
        form->typefaces(fonts.display, fonts.body);
        form->icons(icons.big, icons.small);
        Ui::Banner banner(gameDir, L"SacredBild+ " SB_VER_STR, fonts.display);
        form->banner(58, [&](HDC dc, const RECT& rect) { banner.paint(dc, rect); });
        form->whileShown([&banner, &ini, latest, told = false](Form& f) mutable {
            followLanguage(f, ini);
            if (told || !latest || !latest->ready)
            {
                return;
            }
            told = true;
            const std::wstring own = widen(SB_VER_STR);
            g_newVersion = latest->version;
            f.say(L"news", latest->test ? trf(L"SacredBild+ {} is out, a test version. You have {}.", latest->version, own)
                                      : trf(L"SacredBild+ {} is out. You have {}.", latest->version, own));
            f.reveal(L"news");
            f.reveal(L"news-button");
            banner.caption(trf(L"SacredBild+ {}, {} is out (Help)", own, latest->version));
            InvalidateRect(f.window(), nullptr, TRUE);
        });
        form->leaving([&keep](Form& f) {
            if (f.changes().empty())
            {
                return true;
            }
            const int answer = MessageBoxW(f.window(), tr(L"You have changed settings. Do you want to keep the changes?"), L"SacredBild", MB_YESNOCANCEL | MB_ICONQUESTION);
            keep = answer == IDYES;
            return answer != IDCANCEL;
        });
        result = form->run(module, tr(L"SacredBild settings"));
    } while (result == Form::Result::Again);
    switch (result)
    {
    case Form::Result::Failed:
        return true;
    case Form::Result::Cancel:
        LOG("Settings window: Exit{}", keep ? ", the changes are kept" : "");
        if (keep)
        {
            save(form->changes(), ini, cfg);
        }
        return false;
    default:
        break;
    }
    if (save(form->changes(), ini, cfg))
    {
        ConfigFile::load(gameDir);
    }
    return true;
}
