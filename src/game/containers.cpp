#include "game/containers.h"

#include "game/language.h"
#include "log.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

namespace
{
    using namespace Sacred;

    // The pointer to the 32 of them (ENG 00AD4448, made by 005DEBC0), and the item types with their category (00426220).
    Global<cContainer*> g_all{};
    Global<void*> g_types{};
    Thiscall<uint32_t(void* types, uint32_t type)> g_category{};
    constexpr uint32_t kContainers = 32;
    constexpr size_t kSize = 0x1180;

    // The item tooltip's hint line: `mov ecx, [ebx+10h]; push ecx; mov ecx, [types]; call category; cmp eax, 9; jne`.
    constexpr const char* kCategory = "8B 4B 10 51 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 F8 09 75 66";
    const Sig::Entry kSigs[] = {
        {"containers", "A1 ?? ?? ?? ?? 85 C0 75 ?? 56 68 08 30 02 00 E8", 1, Sig::Take::Abs32, &g_all},
        {"itemCategoryTypes", kCategory, 6, Sig::Take::Abs32, &g_types},
        {"itemCategory", kCategory, 11, Sig::Take::Rel32, &g_category},
    };
}

void Containers::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_all.address = 0;
        g_types.address = 0;
        LOG("Containers: not found, what needs the backpack stays off");
    }
}

cContainer* Containers::get(uint32_t index)
{
    cContainer* all = g_all ? *g_all : nullptr;
    return all && index < kContainers ? reinterpret_cast<cContainer*>(reinterpret_cast<uint8_t*>(all) + index * kSize) : nullptr;
}

cContainer* Containers::backpack()
{
    cObjectManager* objects = cObjectManager::instance();
    const cCreature* hero = objects ? objects->hero() : nullptr;
    return hero ? get(hero->id) : nullptr;
}

namespace
{
    // The types' table: 80h bytes each, the name's text at +20h, a number of the texts' or an id.
    constexpr size_t kType = 0x80, kName = 0x20;
    constexpr uint32_t kTypesEnd = 0x7E60;

    uint32_t* nameOf(uint32_t type)
    {
        auto* types = g_types ? static_cast<uint8_t*>(*g_types) : nullptr;
        return types && type && type < kTypesEnd ? reinterpret_cast<uint32_t*>(types + type * kType + kName) : nullptr;
    }
}

std::wstring Containers::typeName(uint32_t type)
{
    constexpr uint32_t kNumbers = 100000;
    const uint32_t* name = nameOf(type);
    if (!name || !*name)
    {
        return {};
    }
    return *name < kNumbers ? Language::text(std::to_string(*name).c_str()) : Language::text(*name);
}

void Containers::nameUpgrades()
{
    constexpr uint32_t kFirst = 8000, kLast = 8047, kUpgrade = 26;
    static const void* s_done = nullptr;
    const void* types = g_types ? *g_types : nullptr;
    if (!types || types == s_done)
    {
        return;
    }
    s_done = types;
    for (uint32_t type = kFirst; type <= kLast; ++type)
    {
        uint32_t* name = nameOf(type);
        if (name && !*name && category(type) == kUpgrade)
        {
            *name = type;
        }
    }
    // The Dwarf's unique cannon has no text for its name in any language: "Glorious Cannon of the Elite".
    constexpr uint32_t kCannon = 1700, kCannonName = 0x044F51BE;
    if (uint32_t* name = nameOf(kCannon); name && *name == kCannon && Language::text(std::to_string(kCannon).c_str()).empty())
    {
        *name = kCannonName;
    }
}

uint32_t Containers::category(uint32_t type)
{
    void* types = g_types ? *g_types : nullptr;
    return types ? g_category(types, type) : 0;
}
