#include "game/effects_bar.h"
#include "config/ui.h"
#include "game/own_text.h"
#include "game/sacred_addr.h"
#include "game/ui_draw.h"
#include "game/ui_anchor.h"
#include "game/ui_canvas.h"
#include "game/ui_state.h"
#include "log.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/render.h"
#include "sacred/text.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>
#include <ddraw.h>
#include <d3d.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace
{
    using namespace Sacred;
    using W = cUI_Manager::Window;

    // The game's tooltip for a text id (ENG 0075B430, thiscall on the UI manager (x, y, text id, object, flags, show)):
    // its tooltip popup at x, y with that text, shown. Flags: 1 only in the frame it is asked for (the popup hides
    // once the frame counter g_recordStamp moved on), 2 at x, y as its top left (else centered there), 8 kept on the
    // screen; the taskbar's slots ask so (0xB).
    Thiscall<uint32_t(cUI_Manager* self, int x, int y, uint32_t text, uint32_t object, uint32_t flags, uint32_t show)>
        g_showTooltip{};
    constexpr uint32_t kTooltipFlags = 0xB;
    // Its twin for a text of our own.
    struct String
    {
        const wchar_t* begin;
        const wchar_t* end;
        const wchar_t* storage;
    };
    Thiscall<uint32_t(cUI_Manager* self, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show)>
        g_showOwnTooltip{};
    const Sig::Entry kSigs[] = {
        // `mov edx, [ecx+128h]; mov ax, [ecx+54h]; ...; test edi, 8000h; pop edi; jz; push 3; jmp; push 1`: its twin
        // for a string (0075B390) pushes 7.
        {"showTooltipText", "8B 91 28 01 00 00 66 8B 41 54 56 8B B1 24 01 00 00 2B D6 25 FF FF 00 00 C1 FA 02 3B C2 73 ?? "
                            "8B CE 8B 34 81 85 F6 74 ?? 57 6A FF 8B CE E8 ?? ?? ?? ?? 8B 7C 24 1C 8B CE 57 E8 ?? ?? ?? ?? "
                            "F7 C7 00 80 00 00 5F 74 04 6A 03 EB 02 6A 01",
            0, Sig::Take::Match, &g_showTooltip},
        {"showTooltipString", "8B 91 28 01 00 00 66 8B 41 54 56 8B B1 24 01 00 00 2B D6 25 FF FF 00 00 C1 FA 02 3B C2 73 ?? "
                              "8B CE 8B 34 81 85 F6 74 ?? 57 6A FF 8B CE E8 ?? ?? ?? ?? 8B 7C 24 1C 8B CE 57 E8 ?? ?? ?? ?? "
                              "F7 C7 00 80 00 00 5F 74 04 6A 07 EB 02 6A 01",
            0, Sig::Take::Match, &g_showOwnTooltip},
    };

    // A creature's timed effects (cStats +0x11A, creature +0x4C2): a vector of these, added by the engine's effect
    // function (ENG 00582D50, thiscall on the stats: kind, amount, value, seconds, source, ...), counted down by its
    // tick and dropped at 0. An art or spell adds one per value it changes, all with the same time and source; a
    // spell that hits (a monster's curse, ...) gives its own id as the source too.
    struct Effect
    {
        uint32_t kind;          // what it changes (0x17 and 0x1E: poisoned, the creature's poisoned flag)
        uint32_t amount;
        uint32_t ids[3];        // a vector of object ids (the caster), mostly empty
        float value;
        float left;             // seconds; the lasting ones 1e6
        uint32_t source;        // the art or spell (id in the low word), else 0 or the engine's 0x4321
    };
    static_assert(sizeof(Effect) == 0x20);
    constexpr uintptr_t kEffectList = 0x3A8 + 0x11A;    // creature: the vector's begin and end
    constexpr size_t kMaxEffects = 64;
    constexpr float kLasting = 100000.0f;               // seconds left from which an effect counts as lasting

    constexpr uint32_t kPoisonKinds[] = {0x17, 0x1E};
    constexpr uint32_t kPoisonKey = 0x10000;            // poison without an art or spell behind it
    constexpr char kPoisonTexture[] = "SIM_POISON.TGA"; // the poison sign the game shows over its people
    constexpr uint32_t kPoisonText = 0x439;             // "Poison"
    // The sign has no frame of its own: it goes on a dark ball in a ring (GUI_main_10's UI images), as the potion
    // buttons frame their bottles.
    constexpr uint32_t kBallImage = 0xFA, kRingImage = 0xF9;
    constexpr uint32_t kBallTint = 0xFF666666;
    constexpr float kSignInset = 5.0f;

    // The potions of Undead Death and of the Mentor (the black and the blue ones, TYPE_OBJECT_POTION_*_BLACK / _BLUE):
    // the potion sends its drinker message code 6 or 7 (ENG 005CAA60), which adds kind 0x21 with amount 4 or 5 for the
    // potion's time and gives that time as the effect's source (0052ED58). Shown with the icons of the taskbar's
    // potion buttons and the names of the medium potions (a potion's type is its name's text id).
    struct Potion
    {
        uint32_t amount;
        uint32_t key;
        int button;             // cUI_Taskbar2::potionButtons (Space Q W E R)
        uint32_t text;
    };
    constexpr uint32_t kPotionKind = 0x21;
    constexpr Potion kPotions[] = {
        {4, 0x10001, 1, 0x1416},        // Q, "Potion of Undead Death"
        {5, 0x10002, 2, 0x1417},        // W, "Potion of the Mentor"
    };
    // A potion button's icon: the taskbar's setup (ENG 006E6246) copies the UI image's texture into the button's +0x80
    // and its rectangle into +0x54 (left), +0x58 (right), +0x5C (top), +0x60 (bottom).
    constexpr size_t kButtonTexture = 0x80, kButtonRect = 0x54;

    // What the hero himself is in, which the game tells nowhere; signs in the same frame:
    //   - On guard: Shift held in a fight (ENG 00546422) has him in one of the clips 35h to 41h (+64h), in which a blow meets twice
    //     his defense (0056B96A) and twice his resistances (0056C6CF).
    //   - Struck down: a deadly blow of an enemy some levels above him only throws him to the ground, twice (0056E3D5: the bits 80h
    //     and 100h of +2B7h), until he is unhurt in a settlement (00548071).
    constexpr size_t kClip = 0x64, kStruckDown = 0x2B7;
    constexpr uint32_t kGuardKey = 0x10003, kStruckKey = 0x10004;
    constexpr uint32_t kShieldImage = 0xD1, kSkullImage = 0xD9, kRedSkullImage = 0xDA;

    // The bar in the minimap window's 1024x768 layout: a row left of the hero's portrait (the window's column,
    // 932..1024), growing to the left, a new row below after kPerRow; moved left of (or below) the windows that open
    // there and the taskbar's level-up button. The icons are drawn as the taskbar's slots draw them: round, on nothing.
    constexpr int kIcon = 30;
    constexpr int kStep = 33;
    constexpr int kPerRow = 8;
    constexpr int kRight = 932 - 6;
    constexpr int kTops[] = {4, 68};                    // under the network game's portrait strip (0,0 896x64)
    constexpr uint16_t kFont = 7;                       // the game's small font (the menus' version)
    constexpr uint32_t kTimeColor = 0xFFF0E6C8;         // as the taskbar's art timers
    constexpr uint32_t kOutline = 0xE0000000;
    // The windows the bar keeps out of.
    constexpr W kObstacles[] = {W::stats, W::equipment, W::inventory, W::blacksmith, W::merchant, W::master, W::chest,
        W::cube, W::trade, W::netPortraits, W::purchase, W::horse, W::questbook, W::networkInfo};
    constexpr size_t kMaxObstacles = std::size(kObstacles) + 1;     // and the level-up button

    struct Group
    {
        uint32_t key;           // the art's or spell's id, kPoisonKey or a potion's key
        float left;             // the longest time of its effects
        uint32_t image;         // UI image of the icon, 0: texture instead
        uint32_t texture;       // the poison sign's texture handle
        uint32_t text;          // the name
        int button = -1;        // a potion: the taskbar button whose icon it shows
        uint32_t sign = 0;      // the UI image that goes in the frame in the poison sign's place
        const wchar_t* own = nullptr;   // the name where the game has no text for it
    };

    bool readEffects(const cCreature* hero, Effect* out, size_t& count)
    {
        __try
        {
            const auto* range = reinterpret_cast<const uintptr_t*>(reinterpret_cast<const uint8_t*>(hero) + kEffectList);
            const uintptr_t begin = range[0], end = range[1];
            count = 0;
            if (!begin || end <= begin || (end - begin) % sizeof(Effect))
            {
                return true;
            }
            count = std::min((end - begin) / sizeof(Effect), kMaxEffects);
            std::memcpy(out, reinterpret_cast<const void*>(begin), count * sizeof(Effect));
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            // The game thread changed the vector under us: next frame.
            return false;
        }
    }

    // The art (id from 1000) or spell record with this id: its name and the coloured icon (the one the skill slot
    // shows while the ability is ready, the third of its three UI images).
    bool ability(uint32_t id, uint32_t& image, uint32_t& text)
    {
        const bool art = id >= 1000;
        const uint8_t* first = art ? Addr::abilityArts.get() : Addr::abilitySpells.get();
        const uint8_t* end = art ? Addr::abilityArtsEnd.get() : Addr::abilitySpellsEnd.get();
        const size_t stride = art ? 0x78 : 0x94;
        if (!id || id > 0xFFFF || !first || end <= first)
        {
            return false;
        }
        for (const uint8_t* r = first; r + stride <= end; r += stride)
        {
            if (*reinterpret_cast<const uint16_t*>(r) == id)
            {
                const int32_t icon = *reinterpret_cast<const int32_t*>(r + 0x38);
                image = icon > 0 ? static_cast<uint32_t>(icon) : 0;
                text = *reinterpret_cast<const uint32_t*>(r + 4);
                return true;
            }
        }
        return false;
    }

    uint32_t poisonTexture()
    {
        static uint32_t handle = 0;
        static bool looked = false;
        if (!looked && Addr::g_pTextureNames && *Addr::g_pTextureNames && Addr::cTextureNames_find)
        {
            looked = true;
            handle = Addr::cTextureNames_find(*Addr::g_pTextureNames, kPoisonTexture);
        }
        return handle;
    }

    const Potion* potion(const Effect& e)
    {
        const auto* found = std::find_if(std::begin(kPotions), std::end(kPotions),
            [&](const Potion& p) { return e.kind == kPotionKind && e.amount == p.amount; });
        return found != std::end(kPotions) ? found : nullptr;
    }

    // The effects by what gave them, in the order they came.
    size_t collect(const Effect* effects, size_t count, Group* groups)
    {
        size_t n = 0;
        for (size_t i = 0; i < count; ++i)
        {
            const Effect& e = effects[i];
            Group g{};
            const uint32_t source = e.source & 0xFFFF;
            if (const Potion* p = potion(e))
            {
                // Before the abilities: its source is a time, which could be a spell's id.
                g.key = p->key;
                g.button = p->button;
                g.text = p->text;
            }
            else if (ability(source, g.image, g.text))
            {
                g.key = source;
            }
            else if (std::find(std::begin(kPoisonKinds), std::end(kPoisonKinds), e.kind) != std::end(kPoisonKinds))
            {
                g.key = kPoisonKey;
                g.texture = poisonTexture();
                g.text = kPoisonText;
            }
            else
            {
                continue;   // the engine's own parts of an effect (the rest of an art's, hit reactions)
            }
            const float left = e.left < 0.0f ? kLasting : e.left;
            Group* found = std::find_if(groups, groups + n, [&](const Group& o) { return o.key == g.key; });
            if (found != groups + n)
            {
                found->left = std::max(found->left, left);
                continue;
            }
            g.left = left;
            groups[n++] = g;
        }
        return n;
    }

    // The hero's own states, after the effects.
    void addStates(const cCreature* hero, Group* groups, size_t& count)
    {
        const auto* fields = reinterpret_cast<const uint8_t*>(hero);
        int32_t clip = 0;
        uint16_t struck = 0;
        std::memcpy(&clip, fields + kClip, sizeof(clip));
        std::memcpy(&struck, fields + kStruckDown, sizeof(struck));
        const auto add = [&](uint32_t key, uint32_t sign, OwnText::Id text)
        {
            if (count < kMaxEffects)
            {
                Group g{};
                g.key = key;
                g.left = kLasting;
                g.sign = sign;
                g.own = OwnText::get(text);
                groups[count++] = g;
            }
        };
        // Between two of those clips there is an instant without one.
        static ULONGLONG s_guarded = 0;
        const ULONGLONG now = GetTickCount64();
        if (clip >= 0x35 && clip <= 0x41)
        {
            s_guarded = now;
        }
        if (now - s_guarded < 400)
        {
            add(kGuardKey, kShieldImage, OwnText::Id::guard);
        }
        if (struck & 0x80)
        {
            const bool both = (struck & 0x100) != 0;
            add(kStruckKey, both ? kRedSkullImage : kSkullImage, both ? OwnText::Id::secondChanceGone : OwnText::Id::secondChanceLeft);
        }
    }

    // A part of a 256x256 sheet as texture coordinates: they are the sheet's pixels until the UI has started
    // (0x761580). Pulled in by half a texel so the neighbouring images of the sheet don't bleed in.
    void sheetUv(float (&uv)[4])
    {
        const float scale = uv[2] > 1.5f || uv[3] > 1.5f ? 1.0f / 256.0f : 1.0f;
        const float inset = 0.5f / 256.0f;
        uv[0] = uv[0] * scale + inset;
        uv[1] = uv[1] * scale + inset;
        uv[2] = uv[2] * scale - inset;
        uv[3] = uv[3] * scale - inset;
    }

    IDirectDrawSurface7* surface(uint32_t handle)
    {
        cTextureManager* textures = cTextureManager::instance();
        cTexture* texture = textures && handle ? textures->get(handle) : nullptr;
        return texture ? texture->surface : nullptr;
    }

    // A UI image: its sheet and its part of it.
    IDirectDrawSurface7* uiImage(uint32_t image, float (&uv)[4])
    {
        if (!Addr::uiImageTextures)
        {
            return nullptr;
        }
        const uint8_t* record = reinterpret_cast<const uint8_t*>(Addr::uiImageTextures.get()) - 0x28 + image * 0x54;
        std::memcpy(uv, record + 0x2C, sizeof(uv));
        sheetUv(uv);
        return surface(*reinterpret_cast<const uint32_t*>(record + 0x28));
    }

    // A potion button's icon, the bottle in its frame.
    IDirectDrawSurface7* potionIcon(int index, float (&uv)[4])
    {
        const auto* taskbar = static_cast<const cUI_Taskbar2*>(UiState::window(W::taskbar));
        if (!taskbar)
        {
            return nullptr;
        }
        const auto* button = reinterpret_cast<const uint8_t*>(&taskbar->potionButtons[index]);
        uint32_t handle;
        float rect[4];      // left, right, top, bottom
        std::memcpy(&handle, button + kButtonTexture, sizeof(handle));
        std::memcpy(rect, button + kButtonRect, sizeof(rect));
        uv[0] = rect[0];
        uv[1] = rect[2];
        uv[2] = rect[1];
        uv[3] = rect[3];
        sheetUv(uv);
        return surface(handle);
    }

    // An icon fades in and out once a second in the last seconds of its effect, by the effect's own time: it stands with
    // the game's pause.
    uint32_t iconAlpha(float left)
    {
        constexpr float kLastSeconds = 5.0f, kLowest = 0.25f;
        if (left >= kLastSeconds)
        {
            return 0xFF;
        }
        const float wave = 0.5f + 0.5f * std::cos((kLastSeconds - std::max(left, 0.0f)) * 2.0f * 3.14159265f);
        return static_cast<uint32_t>(255.0f * (kLowest + (1.0f - kLowest) * wave) + 0.5f);
    }

    // The group's icon: its UI image or its potion button's, or the poison sign in a frame.
    void drawIcon(IDirect3DDevice7* device, const Group& g, float x, float y)
    {
        const uint32_t alpha = iconAlpha(g.left);
        const uint32_t tint = (alpha << 24) | 0xFFFFFF;
        float uv[4];
        if (g.button >= 0 || g.image)
        {
            if (IDirectDrawSurface7* icon = g.button >= 0 ? potionIcon(g.button, uv) : uiImage(g.image, uv))
            {
                UiDraw::quad(device, icon, x, y, x + kIcon, y + kIcon, uv, tint);
            }
            return;
        }
        float ringUv[4];
        IDirectDrawSurface7* ball = uiImage(kBallImage, uv);
        IDirectDrawSurface7* ring = uiImage(kRingImage, ringUv);
        if (ball && ring)
        {
            UiDraw::quad(device, ball, x, y, x + kIcon, y + kIcon, uv, (alpha << 24) | (kBallTint & 0xFFFFFF));
            UiDraw::quad(device, ring, x, y, x + kIcon, y + kIcon, ringUv, tint);
        }
        if (g.sign)
        {
            if (IDirectDrawSurface7* sign = uiImage(g.sign, uv))
            {
                UiDraw::quad(device, sign, x + kSignInset, y + kSignInset, x + kIcon - kSignInset, y + kIcon - kSignInset, uv, tint);
            }
        }
        else if (IDirectDrawSurface7* sign = surface(g.texture))
        {
            const float whole[4] = {0.0f, 0.0f, 1.0f, 1.0f};
            UiDraw::quad(device, sign, x + kSignInset, y + kSignInset, x + kIcon - kSignInset, y + kIcon - kSignInset,
                whole, tint);
        }
    }

    // "12s", "1:05"; nothing for a lasting effect.
    bool timeText(float left, wchar_t (&out)[16])
    {
        if (left >= kLasting)
        {
            return false;
        }
        const int seconds = static_cast<int>(std::ceil(std::max(left, 0.0f)));
        if (seconds >= 60)
        {
            std::swprintf(out, std::size(out), L"%d:%02d", seconds / 60, seconds % 60);
        }
        else
        {
            std::swprintf(out, std::size(out), L"%ds", seconds);
        }
        return true;
    }

    struct Rect
    {
        float left, top, right, bottom;
        bool overlaps(const Rect& o) const { return left < o.right && o.left < right && top < o.bottom && o.top < bottom; }
    };

    // The shown windows the bar keeps out of and the taskbar's level-up button (shown while points are unspent), in
    // the bar's frame.
    size_t obstacles(const UiCanvas::Frame& frame, Rect* out)
    {
        size_t n = 0;
        const auto add = [&](cUI_Window2* window, const UiRect& r)
        {
            UiCanvas::Frame at{};
            UiAnchor::frame(window, at);
            const float dx = at.x - frame.x, dy = at.y - frame.y;
            out[n++] = {r.x + dx, r.y + dy, r.x + r.width + dx, r.y + r.height + dy};
        };
        for (W w : kObstacles)
        {
            if (cUI_Window2* window = UiState::shown(w) ? UiState::window(w) : nullptr)
            {
                add(window, UiRect{window->x, window->y, window->width, window->height});
            }
        }
        auto* taskbar = static_cast<cUI_Taskbar2*>(UiState::window(W::taskbar));
        if (taskbar && taskbar->levelUpButton.visible())
        {
            add(taskbar, taskbar->levelUpButton.absoluteRect());
        }
        return n;
    }

    // Where the bar's right edge and top go: next to the portrait, else left of the windows open there, at the
    // first height that has room; false if none does.
    bool place(const UiCanvas::Frame& frame, int width, int height, float& right, float& top)
    {
        Rect blocked[kMaxObstacles];
        const size_t count = obstacles(frame, blocked);
        for (int y : kTops)
        {
            right = static_cast<float>(kRight);
            top = static_cast<float>(y);
            for (size_t guard = 0; guard <= count; ++guard)
            {
                const Rect bar{right - width, top, right, top + height};
                const Rect* hit = std::find_if(blocked, blocked + count, [&](const Rect& r) { return r.overlaps(bar); });
                if (hit == blocked + count)
                {
                    return bar.left >= 0.0f;
                }
                right = hit->left - 4.0f;
                if (right - width < 0.0f)
                {
                    break;
                }
            }
        }
        return false;
    }

    // What the bar shows this frame and where, in the minimap window's frame.
    struct Bar
    {
        Group groups[kMaxEffects];
        size_t count = 0;
        UiCanvas::Frame frame{};
        cFont* font = nullptr;
        int rows = 0, rowHeight = 0;
        float right = 0.0f, top = 0.0f;

        float x(size_t i) const { return right - kIcon - static_cast<float>(i % kPerRow) * kStep; }
        float y(size_t i) const { return top + static_cast<float>(i / kPerRow) * rowHeight; }
        float bottom() const { return top + static_cast<float>(rows * rowHeight); }

        // The icon under the cursor, -1 if none.
        int hovered() const
        {
            const cMouse* mouse = cMouse::instance();
            if (!mouse)
            {
                return -1;
            }
            const float mx = mouse->x - frame.x, my = mouse->y - frame.y;
            for (size_t i = 0; i < count; ++i)
            {
                if (mx >= x(i) && mx < x(i) + kIcon && my >= y(i) && my < y(i) + kIcon)
                {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }
    };

    bool build(cUI_Manager* manager, Bar& bar)
    {
        if (!Config::ui.effectsBar || !manager || !(manager->flags & cUI_Manager::inGame) ||
            UiState::mode() != UiState::Mode::Game || UiState::exclusiveWindow() || UiState::escapeMenu())
        {
            return false;
        }
        cObjectManager* objects = cObjectManager::instance();
        cCreature* hero = objects ? objects->hero() : nullptr;
        cUI_Window2* minimap = UiState::window(W::minimap);
        cFontManager* fonts = cFontManager::instance();
        if (!hero || !minimap || !fonts || fonts->fonts.size() <= kFont || !fonts->fonts[kFont])
        {
            return false;
        }
        Effect effects[kMaxEffects];
        size_t count = 0;
        if (!readEffects(hero, effects, count))
        {
            return false;
        }
        bar.count = collect(effects, count, bar.groups);
        addStates(hero, bar.groups, bar.count);
        if (!bar.count)
        {
            return false;
        }
        bar.font = fonts->fonts[kFont];
        bar.rows = static_cast<int>((bar.count + kPerRow - 1) / kPerRow);
        bar.rowHeight = kIcon + bar.font->lineHeight(L'0') + 3;
        const int width = static_cast<int>(std::min<size_t>(bar.count, kPerRow)) * kStep - (kStep - kIcon);
        UiAnchor::frame(minimap, bar.frame);
        return place(bar.frame, width, bar.rows * bar.rowHeight, bar.right, bar.top);
    }
}

void EffectsBar::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Effects bar: the game's tooltip function was not found, no names under the cursor");
    }
}

void EffectsBar::requestTooltip(cUI_Manager* manager)
{
    Bar bar;
    if (!g_showTooltip || !g_showOwnTooltip || !build(manager, bar))
    {
        return;
    }
    const int i = bar.hovered();
    if (i < 0 || (!bar.groups[i].text && !bar.groups[i].own))
    {
        return;
    }
    // Under the bar, in its frame: the popup is drawn in the frame its text was set in (UiAnchor).
    UiCanvas::FrameScope scope{bar.frame};
    if (const wchar_t* own = bar.groups[i].own)
    {
        const String text{own, own + std::wcslen(own), own + std::wcslen(own)};
        g_showOwnTooltip(manager, static_cast<int>(bar.x(i)), static_cast<int>(bar.bottom()) + 2, &text, 0, kTooltipFlags, 1);
        return;
    }
    g_showTooltip(manager, static_cast<int>(bar.x(i)), static_cast<int>(bar.bottom()) + 2, bar.groups[i].text, 0,
        kTooltipFlags, 1);
}

void EffectsBar::draw(cUI_Manager* manager, IDirect3DDevice7* device)
{
    Bar bar;
    if (!device || !build(manager, bar))
    {
        return;
    }
    UiCanvas::FrameScope scope{bar.frame};
    for (size_t i = 0; i < bar.count; ++i)
    {
        const Group& g = bar.groups[i];
        const float x = bar.x(i), y = bar.y(i);
        drawIcon(device, g, x, y);
        wchar_t time[16];
        if (!timeText(g.left, time))
        {
            continue;
        }
        // Outlined, as the taskbar's art timers.
        const int x0 = static_cast<int>(x) + (kIcon - bar.font->textWidth(time)) / 2;
        const int y0 = static_cast<int>(y) + kIcon + 1;
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (dx || dy)
                {
                    bar.font->draw(device, UiRect{x0 + dx, y0 + dy, 64, 32}, time, kOutline, 0);
                }
            }
        }
        bar.font->draw(device, UiRect{x0, y0, 64, 32}, time, kTimeColor, 0);
    }
}
