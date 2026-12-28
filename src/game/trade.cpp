#include "game/trade.h"

#include "game/language.h"
#include "game/own_text.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace
{
    using namespace Sacred;
    using W = cUI_Manager::Window;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    // The purchase window writes its question by a format (ENG 006DD0B6: format(text, "%s\n%s: %d %s", the question, "Price", the price,
    // "Gold")) or the one that there isn't enough gold (006DCFEE), and is as wide as its text. +154h what it asks (1 to buy, 2 or another
    // the rest), +158h for whom (1 the merchant), +15Ch the price. Its answers (006DD4A0 and 006DD700, thiscall) post it to who asked.
    using FormatFn = int(__cdecl*)(void* text, const wchar_t* format, ...);
    uintptr_t g_askCall = 0, g_poorCall = 0, g_format = 0;
    Thiscall<uint8_t(cUI_Window2* window)> g_yes{}, g_no{};
    // The merchant's goods (cUI_Merchandise, each page of his window; ENG 006DAD90 its events): the item that he is asked for and the one
    // that he is offered. The page that has changed either last is noted, in the class's table: Sacred Gear hooks the function itself.
    using EventFn = uint32_t(__fastcall*)(cUI_Control2* goods, void* edx, cEvent* event);
    uintptr_t g_goodsEvent = 0;
    EventFn g_origGoodsEvent = nullptr;
    const cUI_Control2* g_goods = nullptr;
    constexpr size_t kAsker = 0x158, kPrice = 0x15C, kWanted = 0x3DC, kOffered = 0x3E0, kStats = 0x3A8, kGold = 0x3EE;
    constexpr uint32_t kMerchant = 1;
    // An item's name (ENG 0044A250, thiscall).
    Thiscall<const wchar_t*(const cObject* item)> g_name{};

    constexpr const char* kAsk = "51 50 8D 54 24 58 68 ?? ?? ?? ?? 52 E8 ?? ?? ?? ?? 83 C4 18 68 0A 04 00 00";
    constexpr const char* kPoor = "68 EA 03 00 00 8B CD E8 ?? ?? ?? ?? 8B 00 50 8D 44 24 4C 68 ?? ?? ?? ?? 50 E8";
    const Sig::Entry kSigs[] = {
        {"purchaseAskCall", kAsk, 12, Sig::Take::Match, &g_askCall},
        {"purchaseFormat", kAsk, 13, Sig::Take::Rel32, &g_format},
        {"purchasePoorCall", kPoor, 25, Sig::Take::Match, &g_poorCall},
        {"purchaseYes", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 83 EC 74 53 56 57 8B F1 6A 05", 0, Sig::Take::Match, &g_yes},
        {"purchaseNo", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 83 EC 74 56 57 8B F1 6A 05", 0, Sig::Take::Match, &g_no},
        {"goodsEvent", "64 A1 00 00 00 00 6A FF 68 ?? ?? ?? ?? 50 64 89 25 00 00 00 00 81 EC FC 00 00 00 53 55 56 57 8B BC 24 1C 01 00 00 8B F1 57 E8", 0,
            Sig::Take::Match, &g_goodsEvent},
        {"itemName", "56 8B F1 8B 46 3C 85 C0 75 33 8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 85 C0 74 20 8B 4E 10 51", 0, Sig::Take::Match, &g_name},
    };

    const cCreature* hero()
    {
        cObjectManager* objects = cObjectManager::instance();
        return objects ? objects->hero() : nullptr;
    }

    std::wstring nameOf(uint32_t id)
    {
        cObjectManager* objects = cObjectManager::instance();
        const cObject* item = objects && id ? objects->object(id) : nullptr;
        const wchar_t* name = item ? g_name(item) : nullptr;
        return name ? name : L"";
    }

    template <class... Args>
    std::wstring filled(OwnText::Id id, Args... args)
    {
        wchar_t text[320];
        std::swprintf(text, std::size(text), OwnText::get(id), args...);
        return text;
    }

    uint32_t __fastcall goodsEvent(cUI_Control2* goods, void* edx, cEvent* event)
    {
        const uint32_t wanted = at<uint32_t>(goods, kWanted), offered = at<uint32_t>(goods, kOffered);
        const uint32_t result = g_origGoodsEvent(goods, edx, event);
        const uint32_t nowWanted = at<uint32_t>(goods, kWanted), nowOffered = at<uint32_t>(goods, kOffered);
        if ((nowWanted && nowWanted != wanted) || (nowOffered && nowOffered != offered))
        {
            g_goods = goods;
        }
        return result;
    }

    bool byMerchant(const cUI_Window2* window) { return window && g_goods && at<uint32_t>(window, kAsker) == kMerchant && UiState::shown(W::merchant); }

    int __cdecl ask(void* text, const wchar_t* format, const wchar_t* question, const wchar_t* priceWord, int price, const wchar_t* goldWord)
    {
        const auto write = reinterpret_cast<FormatFn>(g_format);
        const cUI_Window2* window = UiState::window(W::purchase);
        const cCreature* who = hero();
        const std::wstring buys = Language::text("1000"), sells = Language::text("1001");
        const bool buy = buys != sells && question == buys, sell = buys != sells && question == sells;
        std::wstring asked = question, after = goldWord;
        if (window && who && (buy || sell || at<uint32_t>(window, kAsker) != kMerchant))
        {
            const int gold = at<int32_t>(who, kGold) + (sell ? price : -price);
            if (gold >= 0)
            {
                after += L" (" + filled(sell ? OwnText::Id::goldAfterSale : OwnText::Id::goldAfter, gold) + L")";
            }
        }
        if (byMerchant(window) && (buy || sell))
        {
            const std::wstring name = nameOf(at<uint32_t>(g_goods, sell ? kOffered : kWanted));
            if (!name.empty())
            {
                asked = filled(sell ? OwnText::Id::sellItem : OwnText::Id::buyItem, name.c_str());
            }
        }
        return write(text, format, asked.c_str(), priceWord, price, after.c_str());
    }

    int __cdecl poor(void* text, const wchar_t* format, const wchar_t* words)
    {
        const auto write = reinterpret_cast<FormatFn>(g_format);
        const cUI_Window2* window = UiState::window(W::purchase);
        const cCreature* who = hero();
        const int missing = window && who ? at<int32_t>(window, kPrice) - at<int32_t>(who, kGold) : 0;
        const std::wstring line = missing > 0 ? std::wstring(words) + L"\n" + filled(OwnText::Id::goldMissing, missing) : std::wstring(words);
        return write(text, format, line.c_str());
    }

    // The one place in the exe's data that holds a function's address: the slot of its class's table.
    uintptr_t slotOf(uintptr_t function)
    {
        const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const auto* section = IMAGE_FIRST_SECTION(nt);
        uintptr_t found = 0;
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        {
            if (std::strncmp(reinterpret_cast<const char*>(section->Name), ".rdata", 6) != 0)
            {
                continue;
            }
            const uintptr_t begin = base + section->VirtualAddress, end = begin + section->Misc.VirtualSize;
            for (uintptr_t slot = begin; slot + sizeof(uintptr_t) <= end; slot += sizeof(uintptr_t))
            {
                if (*reinterpret_cast<const uintptr_t*>(slot) == function)
                {
                    if (found)
                    {
                        return 0;
                    }
                    found = slot;
                }
            }
        }
        return found;
    }

    // --- The keys. ---

    std::atomic<int> g_answer{0};       // 1 yes, 2 no
    bool g_windowOn = false;

    // --- The skill's description. ---

    // The price of a thing (ENG 0043C350, thiscall on the item types (its worth, the hero's level, his Trading, what the place divides by, his
    // Charisma, whether he buys)).
    Global<void*> g_types{};
    Thiscall<uint32_t(void* types, uint32_t worth, uint32_t level, uint32_t trading, float place, uint32_t charisma, uint32_t buys)> g_price{};
    Thiscall<uint8_t(const void* stats, uint32_t skill, uint32_t a)> g_skill{};
    // The skill's own text goes into the panel (0056821B: swprintf(to, "%s", text)).
    uintptr_t g_panelCall = 0;
    constexpr uint32_t kTrading = 21;
    constexpr size_t kCharisma = 0x1A;
    constexpr const char* kPriceCall = "52 53 55 E8 ?? ?? ?? ?? 8B E8 8A 84 24 20 21 00 00 A8 80";
    const Sig::Entry kSkillSigs[] = {
        {"tradePrice", kPriceCall, 4, Sig::Take::Rel32, &g_price},
        {"tradeTypes", "8B 0D ?? ?? ?? ?? 66 33 D2 8A D0 52 53 55 E8", 2, Sig::Take::Abs32, &g_types},
        {"heroSkill", "56 8B 74 24 08 33 C0 33 D2 8A 54 01 24 3B D6 74 0C 40 83 F8 08 72 F0 32 C0 5E C2 08 00", 0, Sig::Take::Match, &g_skill},
        {"tradingPanelCall", "84 D2 0F 84 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B CF E8 ?? ?? ?? ?? 8B 00 50 8D 84 24 70 03 00 00 68 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? "
                             "33 C9 83 C4 0C 66 39 8C 24 6C 03 00 00 74 11 8D 84 24 6C 03 00 00 83 C0 02 41 66 83 38 00 75 F6 8A 54 24 1B",
            36, Sig::Take::Match, &g_panelCall},
    };

    // How much more than its worth a thing costs, in a hundred. A merchant pays as much less for it, before his limit.
    double share(uint32_t level, uint32_t trading, uint32_t charisma)
    {
        constexpr uint32_t kWorth = 1000000;
        return 100.0 * (static_cast<double>(g_price(*g_types, kWorth, level, trading, 1.0f, charisma, 1)) / kWorth - 1.0);
    }

    // The most that he pays: a worth far beyond the limit comes down to it.
    int mostAt(const cCreature* who, uint32_t trading)
    {
        constexpr uint32_t kFar = 2000000000;
        return static_cast<int>(g_price(*g_types, kFar, who->level, trading, 1.0f, at<uint16_t>(reinterpret_cast<const uint8_t*>(who) + kStats, kCharisma), 0));
    }

    int __cdecl panel(wchar_t* to, const wchar_t* text, uint32_t trading)
    {
        std::wstring all = text;
        if (const cCreature* who = hero())
        {
            const uint32_t charisma = at<uint16_t>(reinterpret_cast<const uint8_t*>(who) + kStats, kCharisma);
            const double part = share(who->level, trading, charisma);
            all += L"\n" + filled(OwnText::Id::tradeBuy, part) + L"\n" + filled(OwnText::Id::tradeSell, part);
            if (const int most = mostAt(who, trading))
            {
                all += L"\n" + filled(OwnText::Id::tradeMost, most);
            }
        }
        std::wmemcpy(to, all.c_str(), all.size() + 1);
        return static_cast<int>(all.size());
    }

    // The panel is made for the skill's level and for the next one, which is in esi.
    __declspec(naked) void panelStub()
    {
        __asm
        {
            mov eax, [esp + 4]
            mov edx, [esp + 0Ch]
            push esi
            push edx
            push eax
            call panel
            add esp, 0Ch
            ret
        }
    }
}

int Trade::most(const cCreature* who)
{
    const bool known = who && g_price && g_types && *g_types;
    return known ? mostAt(who, g_skill(reinterpret_cast<const uint8_t*>(who) + kStats, kTrading, 0)) : 0;
}

bool Trade::message(UINT message, WPARAM wParam)
{
    if (!g_windowOn || (message != WM_KEYDOWN && message != WM_CHAR && message != WM_KEYUP) || (wParam != VK_RETURN && wParam != VK_ESCAPE) ||
        !UiState::shown(W::purchase) || UiState::typing())
    {
        return false;
    }
    if (message == WM_KEYDOWN)
    {
        g_answer = wParam == VK_RETURN ? 1 : 2;
    }
    return true;
}

void Trade::frame()
{
    const int answer = g_answer.exchange(0);
    cUI_Window2* window = answer && UiState::shown(W::purchase) ? UiState::window(W::purchase) : nullptr;
    if (!window)
    {
        return;
    }
    // Those that only tell something (2 not enough gold, 4 no room) have one button, which is the second's.
    const uint32_t asks = at<uint32_t>(window, 0x154);
    const bool tells = asks == 2 || asks == 4;
    answer == 1 && !tells ? g_yes(window) : g_no(window);
}

void Trade::install()
{
    const uintptr_t slot = Sig::resolve(kSigs) == 0 ? slotOf(g_goodsEvent) : 0;
    g_origGoodsEvent = reinterpret_cast<EventFn>(g_goodsEvent);
    g_windowOn = slot && Patch::value(slot, reinterpret_cast<const void*>(&goodsEvent)) && Patch::redirectCall(g_askCall, reinterpret_cast<const void*>(&ask)) &&
        Patch::redirectCall(g_poorCall, reinterpret_cast<const void*>(&poor));
    bool skill = Sig::resolve(kSkillSigs) == 0;
    if (!skill)
    {
        g_price.address = 0;
    }
    skill = skill && Patch::redirectCall(g_panelCall, reinterpret_cast<const void*>(&panelStub));
    LOG("Trade: the purchase window's words and keys {}, Trading in numbers {}", g_windowOn ? "on" : "off", skill ? "on" : "off");
}
