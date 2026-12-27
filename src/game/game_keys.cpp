#include "game/game_keys.h"

#include "config.h"
#include "game/ui_state.h"
#include "input/bindings.h"
#include "input/inject.h"
#include "input/key_names.h"
#include "log.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

namespace
{
    using Bindings::Action;

    constexpr uint8_t kNothing = 0xFF;      // in g_to and g_taken: the key does nothing
    uint8_t g_to[256] = {};                 // the player's key -> the game's; 0: itself. Written by install() only
    bool g_moved = false;

    // On the window's thread: what a key that is down was taken as, 0 if the game has it.
    uint8_t g_taken[256] = {};
    bool g_swallowChar = false;             // the WM_CHAR of a swallowed key down comes next

    // Actions whose key is a key of the game; Esc stays, and the party's keys belong to a mod.
    bool changeable(Action action)
    {
        return Bindings::info(action).vk != 0 && action != Action::Escape && action != Action::PartyNext &&
               action != Action::PartyPrevious;
    }

    std::wstring wide(const char* id)
    {
        return {id, id + std::strlen(id)};
    }

    template <class Fn>
    void forEach(Fn fn)
    {
        for (int i = 0; i < Bindings::actionCount; ++i)
        {
            if (const auto action = static_cast<Action>(i); changeable(action))
            {
                fn(Bindings::info(action));
            }
        }
    }

    bool modifier(int vk)
    {
        return vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT;
    }

    // Keys that can't stand for another one: the game or Windows needs them everywhere.
    bool reserved(int vk)
    {
        return modifier(vk) || (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_ESCAPE || vk == VK_RETURN || vk == VK_LWIN ||
               vk == VK_RWIN;
    }

    // "\x01": the ini has no such line.
    std::wstring setting(const wchar_t* action)
    {
        wchar_t value[64] = {};
        GetPrivateProfileStringW(L"Keys", action, L"\x01", value, static_cast<DWORD>(std::size(value)), ConfigFile::path().c_str());
        return value;
    }

    // The game reads its keys as such: in game, nobody types a text or answers a message box.
    bool applies()
    {
        return UiState::mode() == UiState::Mode::Game && !UiState::typing() && !UiState::messageBox() && !UiState::inputBlocked();
    }

    void press(uint8_t vk, bool down)
    {
        if (vk == VK_MENU)
        {
            Inject::hold(vk, down);     // its key message would open the window menu
        }
        else if (vk != kNothing)
        {
            Inject::key(vk, down);
        }
    }

    void release(int vk)
    {
        if (const uint8_t to = std::exchange(g_taken[vk], uint8_t{0}))
        {
            press(to, false);
        }
    }

    // The game's texts that name a key, by id (the same in every language), and the action it is for.
    struct Text
    {
        uint32_t id;
        Action action;
    };
    constexpr Text kTexts[] = {
        {0x04F22682, Action::Help}, {0x04F226F6, Action::Help}, {0x04F22689, Action::Inventory}, {0x04F2268B, Action::PickUpAll},
        {0x04F226F3, Action::WorldMap}, {0x04F228BB, Action::WorldMap}, {0x04F226F4, Action::LogBook},
        {0x04F226F7, Action::Minimap}, {0x04F226FB, Action::Network}, {0x16B91B29, Action::Heal}, {0x7F2AFD90, Action::UndeadDeath},
        {0x0D223896, Action::Mentor}, {0x7CA8BAAD, Action::Antidote}, {0x396FEEA3, Action::Concentration},
    };
}

int GameKeys::original(const wchar_t* action)
{
    int vk = 0;
    forEach([&](const Bindings::Info& info) { vk = wide(info.id) == action ? info.vk : vk; });
    return vk;
}

int GameKeys::chosen(const wchar_t* action)
{
    const std::wstring value = setting(action);
    if (value.empty() || value[0] == L'\x01')
    {
        return original(action);
    }
    const int vk = KeyNames::parse(value);
    // A name that is none leaves the game's key, "None" takes it away.
    return (vk && (!reserved(vk) || vk == original(action))) || _wcsicmp(value.c_str(), L"None") == 0 ? vk : original(action);
}

void GameKeys::install()
{
    std::string changes;
    const auto ascii = [](const std::wstring& s) {
        std::string out;
        for (const wchar_t c : s)
        {
            out += c < 0x80 ? static_cast<char>(c) : '?';
        }
        return out;
    };
    forEach([&](const Bindings::Info& info) {
        const std::wstring id = wide(info.id), value = setting(id.c_str());
        const int vk = chosen(id.c_str());
        if (vk == info.vk)
        {
            if (!value.empty() && value[0] != L'\x01' && KeyNames::parse(value) != vk)
            {
                LOG("Keys: [Keys] {}={} is no key it can have, the game's own stays", info.id, ascii(value));
            }
            return;
        }
        if (vk && g_to[vk])
        {
            LOG("Keys: [Keys] {}={}: another action has that key, this one gets none", info.id, ascii(value));
        }
        else if (vk)
        {
            g_to[vk] = static_cast<uint8_t>(info.vk);
        }
        changes += " " + std::string(info.id) + "=" + ascii(KeyNames::name(vk));
        g_moved = true;
    });
    if (!g_moved)
    {
        return;
    }
    // What moved leaves its old key without a meaning, unless another action took it.
    forEach([&](const Bindings::Info& info) {
        if (chosen(wide(info.id).c_str()) == info.vk)
        {
            if (g_to[info.vk])
            {
                LOG("Keys: {} has no key: [Keys] gives its own to another action", info.id);
            }
        }
        else if (!modifier(info.vk) && !g_to[info.vk])
        {
            g_to[info.vk] = kNothing;
        }
    });
    LOG("Keys: other ones than the game's:{}", changes);
}

bool GameKeys::moved()
{
    return g_moved;
}

bool GameKeys::hidden(int vk)
{
    return g_moved && vk > 0 && vk < 256 && g_to[vk] && applies();
}

bool GameKeys::message(UINT message, WPARAM wParam)
{
    if (!g_moved)
    {
        return false;
    }
    if ((message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) || (message == WM_ACTIVATEAPP && !wParam) || message == WM_KILLFOCUS)
    {
        for (int vk = 0; vk < 256; ++vk)
        {
            release(vk);
        }
        return false;
    }
    if (message == WM_CHAR || message == WM_SYSCHAR || message == WM_DEADCHAR || message == WM_SYSDEADCHAR)
    {
        return std::exchange(g_swallowChar, false);
    }
    bool down = false;
    const int vk = KeyNames::input(message, wParam, down);
    if (!vk)
    {
        return false;
    }
    if (!down)
    {
        const bool taken = g_taken[vk] != 0;
        release(vk);
        return taken;
    }
    g_swallowChar = false;
    if (!g_taken[vk])
    {
        // Ctrl+B takes a screenshot, whatever B is.
        if (!g_to[vk] || !applies() || (vk == 'B' && GetKeyState(VK_CONTROL) < 0))
        {
            return false;
        }
        g_taken[vk] = g_to[vk];
        press(g_taken[vk], true);
    }
    // A held key repeats its key down (and character): the game's key stays down.
    g_swallowChar = KeyNames::typesChar(vk);
    return true;
}

void GameKeys::relabel(std::vector<uint8_t>& texts)
{
    uint32_t count = 0;
    if (texts.size() < 4)
    {
        return;
    }
    std::memcpy(&count, texts.data(), 4);
    count = std::min(count, static_cast<uint32_t>((texts.size() - 4) / 16));
    for (uint32_t i = 0; i < count; ++i)
    {
        // {id, offset, flags, bytes}, see cTextTable.
        uint32_t entry[4];
        const size_t at = 4 + static_cast<size_t>(i) * 16;
        std::memcpy(entry, texts.data() + at, sizeof(entry));
        const auto text = std::ranges::find(kTexts, entry[0], &Text::id);
        if (text == std::end(kTexts) || 4ull + entry[1] + entry[3] > texts.size())
        {
            continue;
        }
        const Bindings::Info& info = Bindings::info(text->action);
        const int vk = chosen(wide(info.id).c_str());
        if (vk == info.vk)
        {
            continue;
        }
        std::wstring s(entry[3] / 2, L'\0');
        std::memcpy(s.data(), texts.data() + 4 + entry[1], s.size() * 2);
        const size_t open = s.find(L'['), close = s.find(L']', open);
        if (close == std::wstring::npos)
        {
            continue;
        }
        s.replace(open + 1, close - open - 1, vk ? KeyNames::shown(vk) : std::wstring(L"-"));
        // The new text goes behind the others, on an even place.
        texts.resize((texts.size() + 1) & ~size_t{1});
        entry[1] = static_cast<uint32_t>(texts.size() - 4);
        entry[3] = static_cast<uint32_t>(s.size() * 2);
        std::memcpy(texts.data() + at, entry, sizeof(entry));
        const auto* bytes = reinterpret_cast<const uint8_t*>(s.data());
        texts.insert(texts.end(), bytes, bytes + s.size() * 2);
    }
}
