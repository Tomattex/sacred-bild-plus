# SacredBild+

An "improved" and my own version of SacredBild with the objective of minimizing the "slop" and inserting QoL features.

And as expected, this is obviously AI assisted.

## New features
- Support for >60FPS in the menu.
- Stretched fullscreen mode at native resolution.
- DiscordRPC support.
- Menus and loading screens fill the whole screen (so no 4:3 bars).
- Skip intro & logo movies.
- Lobby server switcher in the multiplayer menu.
- Active effects next to the portrait, with time left and the name on hover.
- Right click the character name field to add colors and icons.
- Selection, copy and paste support for text boxes.
- Reworked launcher.
- Optional classic interface of Sacred before Underworld (gold HUD with green vines, the old main menu).
- Portals make their sound again when used.

## Optimizations
- Worlds load about 2 seconds faster.
- More FPS in big fights: spell effects and item sparkles drawn in batches, faster animation math.

## Fixes
- SMAA no longer washes out the image.
- Screenshots no longer make the animations jump.
- The game window no longer hangs as "not responding" at start.
- Damage numbers, gold and picked up item names no longer go missing in big fights.
- Sound effects no longer drop out with many monsters around.
- Multi-Hit and other area attacks also hit the creatures in the next sector.
- Cancel while connecting to the lobby really cancels.
- Network games no longer hang loading big worlds, and Sort Items no longer freezes them.
- The FPS limit no longer slows the game down below the limit.
- The mouse wheel zooms smoothly again after loading or saving.

## Credits
Big thanks to [kirides](https://github.com/kirides) for the original repo, otherwise this wouldn't have been possible.
