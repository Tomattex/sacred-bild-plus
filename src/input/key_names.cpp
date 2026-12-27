#include "input/key_names.h"

#include "fmt.h"

#include <cwchar>
#include <cwctype>

namespace
{
    struct Name
    {
        const wchar_t* name;
        int vk;
    };
    constexpr Name kNames[] = {
        {L"MouseMiddle", VK_MBUTTON}, {L"Mouse4", VK_XBUTTON1}, {L"Mouse5", VK_XBUTTON2},
        {L"Space", VK_SPACE}, {L"Tab", VK_TAB}, {L"Ctrl", VK_CONTROL}, {L"Alt", VK_MENU}, {L"Shift", VK_SHIFT},
        {L"Insert", VK_INSERT}, {L"Delete", VK_DELETE}, {L"Home", VK_HOME}, {L"End", VK_END}, {L"PageUp", VK_PRIOR},
        {L"PageDown", VK_NEXT}, {L"Left", VK_LEFT}, {L"Right", VK_RIGHT}, {L"Up", VK_UP}, {L"Down", VK_DOWN},
        {L"CapsLock", VK_CAPITAL}, {L"NumLock", VK_NUMLOCK}, {L"ScrollLock", VK_SCROLL}, {L"Pause", VK_PAUSE},
        {L"NumAdd", VK_ADD}, {L"NumSubtract", VK_SUBTRACT}, {L"NumMultiply", VK_MULTIPLY}, {L"NumDivide", VK_DIVIDE},
        {L"NumDecimal", VK_DECIMAL},
    };

    bool extended(int vk)
    {
        return (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE || vk == VK_DIVIDE || vk == VK_NUMLOCK;
    }

    bool letterOrDigit(int vk)
    {
        return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9');
    }
}

int KeyNames::parse(const std::wstring& name)
{
    if (name.size() == 1)
    {
        const int c = static_cast<int>(std::towupper(name[0]));
        return letterOrDigit(c) ? c : 0;
    }
    for (const Name& n : kNames)
    {
        if (_wcsicmp(name.c_str(), n.name) == 0)
        {
            return n.vk;
        }
    }
    const auto number = [&](size_t from, int base, int first, int last) {
        wchar_t* end = nullptr;
        const long n = name.size() > from && std::iswxdigit(name[from]) ? std::wcstol(name.c_str() + from, &end, base) : -1;
        return end && !*end && n >= first && n <= last ? static_cast<int>(n) : -1;
    };
    if (_wcsnicmp(name.c_str(), L"0x", 2) == 0)
    {
        const int vk = number(2, 16, VK_BACK, 0xFE);
        return vk > 0 ? vk : 0;
    }
    if (_wcsnicmp(name.c_str(), L"Num", 3) == 0)
    {
        const int digit = number(3, 10, 0, 9);
        return digit >= 0 ? VK_NUMPAD0 + digit : 0;
    }
    if (!name.empty() && (name[0] == L'F' || name[0] == L'f'))
    {
        const int n = number(1, 10, 1, 24);
        return n > 0 ? VK_F1 + n - 1 : 0;
    }
    return 0;
}

std::wstring KeyNames::name(int vk)
{
    if (vk <= 0 || vk > 0xFE)
    {
        return L"None";
    }
    if (letterOrDigit(vk))
    {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    for (const Name& n : kNames)
    {
        if (n.vk == vk)
        {
            return n.name;
        }
    }
    if (vk >= VK_F1 && vk <= VK_F24)
    {
        return Fmt::format(L"F{}", vk - VK_F1 + 1);
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        return Fmt::format(L"Num{}", vk - VK_NUMPAD0);
    }
    return Fmt::format(L"0x{:02X}", vk);
}

std::wstring KeyNames::shown(int vk)
{
    if (letterOrDigit(vk) || vk <= VK_XBUTTON2 || (vk >= VK_F1 && vk <= VK_F24))
    {
        return name(vk);
    }
    // Windows' names of these are long ("TECLA DE ADICION").
    switch (vk)
    {
    case VK_TAB: case VK_CONTROL: case VK_MENU:
        return name(vk);
    case VK_ADD:
        return L"Num +";
    case VK_SUBTRACT:
        return L"Num -";
    case VK_MULTIPLY:
        return L"Num *";
    case VK_DIVIDE:
        return L"Num /";
    case VK_DECIMAL:
        return L"Num .";
    default:
        break;
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        return Fmt::format(L"Num {}", vk - VK_NUMPAD0);
    }
    // The keys of punctuation by what they type; a dead key has the high bit set.
    if (vk >= VK_OEM_1)
    {
        const wchar_t c = static_cast<wchar_t>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_CHAR) & 0xFFFF);
        if (c > L' ')
        {
            return std::wstring(1, static_cast<wchar_t>(std::towupper(c)));
        }
    }
    wchar_t text[64] = {};
    const UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
    if (scan && GetKeyNameTextW(static_cast<LONG>((scan & 0xFF) << 16 | (extended(vk) ? 1u << 24 : 0u)), text,
                    static_cast<int>(std::size(text))) > 0)
    {
        return text;
    }
    return name(vk);
}

int KeyNames::input(UINT message, WPARAM wParam, bool& down)
{
    down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_MBUTTONDOWN || message == WM_MBUTTONDBLCLK ||
           message == WM_XBUTTONDOWN || message == WM_XBUTTONDBLCLK;
    switch (message)
    {
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP:
        return static_cast<int>(wParam & 0xFF);
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: case WM_MBUTTONUP:
        return VK_MBUTTON;
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: case WM_XBUTTONUP:
        return GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
    default:
        return 0;
    }
}

bool KeyNames::typesChar(int vk)
{
    return vk > VK_XBUTTON2 && MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_CHAR) != 0;
}
