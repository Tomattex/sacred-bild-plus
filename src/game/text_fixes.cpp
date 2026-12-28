#include "game/text_fixes.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

namespace
{
    struct Fix
    {
        uint32_t id;            // the text's
        const wchar_t* wrong;   // each time it stands there
        const wchar_t* right;
    };
    constexpr Fix kFixes[] = {
        // Names, as most of the texts write them.
        {0x04DB5B21, L"Normad-Nur", L"Nomad-Nur"},
        {0x4E8F764C, L"Normad-Nur", L"Nomad-Nur"},
        {0x04DB5B21, L"Kashari", L"Kahari"},
        {0x04DB5B21, L"Orcenburh", L"Urkenburgh"},
        {0x04DB5B90, L"Orcenburh", L"Urkenburgh"},
        {0x31989786, L"Orkenburg", L"Urkenburgh"},
        {0x76A52076, L"Khorad-Nar", L"Khorad-Nur"},
        {0x07E6A293, L"Zhurag-Nur", L"Zhurag-Nar"},
        {0x35DBEAAE, L"Zhurag-Nur", L"Zhurag-Nar"},
        {0x3607F34F, L"Zhurag-Nur", L"Zhurag-Nar"},
        {0x274E7A6D, L"Zuhrag-Nar", L"Zhurag-Nar"},
        {0x37CC0B60, L"Valarian", L"Valorian"},
        {0x4F77CED7, L"Willbur", L"Wilbur"},
        {0x610F1AD7, L"Hatuni", L"Hatu-Ni"},
        {0x21319F5C, L"Shaddar Nur", L"Shaddar-Nur"},
        {0x2D48A2FB, L"Shaddar Nur", L"Shaddar-Nur"},
        {0x655ACEC0, L"Shaddar Nur", L"Shaddar-Nur"},
        {0x07CD23A6, L"Uirkuk", L"Urkuk"},
        // Words.
        {0x58F084D4, L"Inscreases", L"Increases"},
        {0x4914D637, L"Additonal", L"Additional"},
        {0x1351818D, L"Baineful", L"Baneful"},
        {0x5E8D2CFC, L"Engoring", L"Engorging"},
        {0x24CB0399, L"about this this", L"about this"},
        {0x17536664, L"with with", L"with"},
        {0x7EEC2FFD, L"consience", L"conscience"},
        {0x04C5565F, L"Natrual", L"Natural"},
        {0x04C4F69B, L"Chysopras", L"Chrysopras"},
        {0x04F190E6, L"softy flowing", L"softly flowing"},
        {0x04F0CA46, L"bolt of lighting", L"bolt of lightning"},
        {0x60F8B5DA, L"Resistence", L"Resistance"},
        // Names of items: a word too few, those of another weapon, spaces too many.
        {0x793461BA, L"Glorious Battle of", L"Glorious Battle Axe of"},
        {0x7586EF28, L"Mace", L"Axe"},
        {0x16CED244, L"Club", L"Axe"},
        {0x7CD912C3, L"Cannon", L"Musket"},
        {0x6EF7BBC4, L"Cannon", L"Musket"},
        {0x6EF7BBC5, L"Cannon", L"Musket"},
        {0x12725044, L"Musket", L"Pistol"},
        {0x12725045, L"Musket", L"Pistol"},
        {0x12725046, L"Musket", L"Pistol"},
        {0x12725047, L"Musket", L"Pistol"},
        {0x0135BDE6, L"Respect  ", L"Respect"},
        {0x01CADA69, L"Deflagration ", L"Deflagration"},
        {0x0441D2FF, L"of  the", L"of the"},
        {0x046C8041, L"Sword ", L"Sword"},
        {0x04837C9D, L"Haduk   ", L"Haduk"},
        {0x0483DF7D, L"Amulet ", L"Amulet"},
        {0x04C491F3, L"Catcher ", L"Catcher"},
        {0x04C526B2, L"Pinguit ", L"Pinguit"},
        {0x04C55A56, L"Armor ", L"Armor"},
        {0x04C5BB71, L"Cannon ", L"Cannon"},
        {0x07E51857, L"Redemption ", L"Redemption"},
        {0x0872E63C, L"Crossbow ", L"Crossbow"},
        {0x18793F4A, L"Malice ", L"Malice"},
        {0x24361FD5, L"Commoner ", L"Commoner"},
        {0x44EC8A54, L"Crossbow ", L"Crossbow"},
        {0x50F24D27, L"Shield   ", L"Shield"},
        {0x5226EA31, L"Respect ", L"Respect"},
        {0x6538B9FA, L"Battle Axe ", L"Battle Axe"},
        {0x6D5FF77B, L"Staff ", L"Staff"},
        {0x6E122FDC, L"Crossbow ", L"Crossbow"},
        {0x719210D4, L"of  Irrelevance", L"of Irrelevance"},
        {0x71C973DE, L"Glowing Axe ", L"Glowing Axe"},
        {0x7B9E9D7E, L"of  the", L"of the"},
        {0x7CD1825E, L"Bow ", L"Bow"},
        {0x7E062F27, L"Servants ", L"Servants"},
        // What an item takes from the speed of the attacks.
        {0x044077A1, L"As", L"Attack Speed"},
        // The smith's help: his arts are on the right, and they go into sockets.
        {0x04F2284A, L"This causes the weapon to be made by the Blacksmith.", L"The Blacksmith does the work that you have chosen."},
        {0x04F2284B, L"Place the weapon on the", L"Place the weapon or armor on the"},
        {0x04F2284B, L"Switches on the left show <colorw=FFFFFF80>Blacksmith's art, which can be used on the object.",
            L"The buttons on the right show the <colorw=FFFFFF80>Blacksmith's arts that can be used on it."},
        {0x04F2284C, L"Make or remove rings, amulets and special objects with the  <colorw=FFFFFF80>Mounts.",
            L"Put rings, amulets and special objects into the <colorw=FFFFFF80>sockets, or take them out."},
        {0x04F2284D, L"<colorw=FFFFFF80>Mounts of the object", L"<colorw=FFFFFF80>sockets of the object"},
        // Arts that do something else: Pak-Dain, Thorn Bush, Whirlwind and Gust of Wind (which Flameskin and Purgatory don't change).
        {0x04F1C48C, L"Deflection of a magic attack by a foe into one's own weapon.",
            L"Deflects arrows and other missiles, back at the foe."},
        {0x04F1F7BB, L"A sphere of thorns encloses human-sized opponents. Destruction of the sphere causes additional damage to opponents.",
            L"A rolling thorn bush hurts each opponent it hits."},
        {0x04F0CB97, L"<n>If the magician has previously used the 'Flameskin' spell, the tornado damage is further enhanced by the intense fire.",
            L""},
        {0x04F0CC03, L", but this spell reinforces a previously cast 'Purgatory' spell",
            L""},
    };
}

uint32_t TextFixes::apply(std::vector<uint8_t>& texts)
{
    // {id, offset, flags, bytes} by ascending id, see cTextTable.
    struct Entry
    {
        uint32_t id, offset, flags, bytes;
    };
    uint32_t count = 0, corrected = 0;
    if (texts.size() < 4)
    {
        return 0;
    }
    std::memcpy(&count, texts.data(), 4);
    count = std::min(count, static_cast<uint32_t>((texts.size() - 4) / sizeof(Entry)));
    for (uint32_t i = 0; i < count; ++i)
    {
        const size_t at = 4 + static_cast<size_t>(i) * sizeof(Entry);
        Entry entry;
        std::memcpy(&entry, texts.data() + at, sizeof(entry));
        if (std::ranges::find(kFixes, entry.id, &Fix::id) == std::end(kFixes) || 4ull + entry.offset + entry.bytes > texts.size())
        {
            continue;
        }
        std::wstring s(entry.bytes / 2, L'\0');
        std::memcpy(s.data(), texts.data() + 4 + entry.offset, s.size() * 2);
        bool changed = false;
        for (const Fix& fix : kFixes)
        {
            if (fix.id != entry.id)
            {
                continue;
            }
            const std::wstring_view wrong = fix.wrong, right = fix.right;
            for (size_t p = s.find(wrong); p != std::wstring::npos; p = s.find(wrong, p + right.size()))
            {
                s.replace(p, wrong.size(), right);
                changed = true;
            }
        }
        if (!changed)
        {
            continue;
        }
        // The new text goes behind the others, on an even place.
        texts.resize((texts.size() + 1) & ~size_t{1});
        entry.offset = static_cast<uint32_t>(texts.size() - 4);
        entry.bytes = static_cast<uint32_t>(s.size() * 2);
        std::memcpy(texts.data() + at, &entry, sizeof(entry));
        const auto* bytes = reinterpret_cast<const uint8_t*>(s.data());
        texts.insert(texts.end(), bytes, bytes + s.size() * 2);
        ++corrected;
    }
    return corrected;
}
