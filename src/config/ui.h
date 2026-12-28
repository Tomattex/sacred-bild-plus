#pragma once
#include <string>

// [UI] and [UI.Layout] in SacredBild.ini (read by config.cpp).
namespace Config
{
    struct Ui
    {
        // UI canvas: the 1024x768 UI drawn centered. 0 = scale to fit the screen height.
        float scale = 0.0f;
        // ScaleMode=Full: a fixed `scale` applies to the menus (start menu, options, ...) too. InGame: in game only,
        // the menus are stretched over the whole screen.
        bool scaleMenus = false;
        // In game, the HUD windows (taskbar, minimap, inventory, ...) are placed on the screen by [UI.Layout] instead
        // of staying in the centered canvas.
        bool anchor = true;
        // [UI.Layout]: where each in-game window's 1024x768 layout goes, as X,Y in 0..4096 of the room the screen
        // leaves around it: 0 = against the left/top edge, 2048 = centered, 4096 = against the right/bottom edge.
        // Windows at the same position keep their 1024x768 arrangement.
        struct Position
        {
            int x, y;
        };
        Position taskbar{2048, 4096};
        Position chat{2048, 4096};
        Position inventory{0, 4096};
        Position equipment{4096, 0};
        Position stats{4096, 0};
        Position minimap{4096, 0};
        Position portraits{0, 0};
        Position shops{0, 0};       // blacksmith, merchant, combat art master, chest, cube, trade
        bool linearFilter = true;   // bilinear filtering for the scaled UI instead of the game's point sampling
        // In game, the effects on the hero (arts, spells, poison) as icons with their time left beside the portrait.
        bool effectsBar = true;
        // In game, the seconds a combat art, spell or combo still regenerates over its taskbar slot.
        bool artTimers = true;
        // The level of each art on its picture in the arts' page (game/art_page.h).
        bool artLevels = true;
        // Marks on the ground where the art or spell on the right mouse button strikes or takes the hero (game/art_aim.h).
        bool aimMarks = true;
        // In game, how many potions of each kind the hero carries, over the taskbar's potion buttons.
        bool potionCounts = true;
        // The world map shows the caves whose mouth the hero has found.
        bool mapCaves = true;
        // The world map darkens the parts of the world where the hero has not been.
        bool mapUnexplored = true;
        // Which texts float up over the world, and in which of the game's letters: 0 small, 1 the game's own, 2 large.
        bool floatingDamage = true;
        bool floatingMisses = true;
        bool floatingHealing = true;
        bool floatingGold = true;
        bool floatingExperience = true;
        int floatingSize = 1;
        // The damage numbers take the color of the damage's kind; those of blows that aren't the hero's are paler.
        bool damageColors = true;
        // The panel of the enemy under the cursor with its life, its resistances and the chances to hit in numbers.
        bool enemyDetails = true;
        // Sacred's own interface from before Underworld (gold and green HUD, the old menu backgrounds), which Sacred
        // Gold still contains.
        bool classic = false;
        // With classic: the main menu as Sacred 1.x had it ("New Campaign", no Underworld campaign).
        bool classicMenu = false;
        // A Sacred 1.x install (its folder) for the two interface textures Sacred Gold keeps no copy of.
        std::wstring classicFolder;
    };
    inline Ui ui;
}
