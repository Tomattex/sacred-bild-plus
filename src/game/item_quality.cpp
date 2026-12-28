#include "game/item_quality.h"

#include "game/containers.h"
#include "log.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstring>

namespace
{
    using namespace Sacred;

    // The game's color of an item's name asks for its type's equipment record (ENG 00434030, thiscall (type), nullptr for what is none;
    // the byte +23h is the number of its set) and takes the bits 16 to 19 of the item's own record (+118h, its second dword).
    Global<void*> g_types{};
    Thiscall<const uint8_t*(void* types, uint32_t type)> g_equipment{};
    constexpr const char* kColor = "8B 0D ?? ?? ?? ?? 8A D8 8B 47 10 50 E8 ?? ?? ?? ?? 85 C0 74 15 8A 48 23";
    const Sig::Entry kSigs[] = {
        {"itemEquipmentTypes", kColor, 2, Sig::Take::Abs32, &g_types},
        {"itemEquipment", kColor, 13, Sig::Take::Rel32, &g_equipment},
    };
    constexpr size_t kBits = 0x11C, kSet = 0x23;

    // The categories with such a record: weapons, armor, jewels, shields, ...
    bool equipment(uint32_t category)
    {
        return (category >= 5 && category <= 8) || category == 13 || category == 15 || (category >= 17 && category <= 25) || category == 28 ||
            category == 33;
    }
}

void ItemQuality::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_types.address = 0;
        LOG("Item quality: not found, items count as common");
    }
}

ItemQuality::Kind ItemQuality::of(const cObject* item)
{
    void* types = item && g_types ? *g_types : nullptr;
    if (!types)
    {
        return Kind::none;
    }
    if (!equipment(Containers::category(item->type)))
    {
        return Kind::common;
    }
    const uint8_t* record = g_equipment(types, item->type);
    if (record && record[kSet])
    {
        return Kind::set;
    }
    uint32_t bits;
    std::memcpy(&bits, reinterpret_cast<const uint8_t*>(item) + kBits, sizeof(bits));
    const uint32_t level = (bits >> 16) & 0xF;
    return level <= 4 ? Kind::common : level < 0xC ? Kind::magic : level < 0xF ? Kind::rare : Kind::unique;
}
