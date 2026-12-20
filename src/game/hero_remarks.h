#pragma once

// The hero's remarks that named the wrong thing (also in the original game):
// - "my armour can't stand this" / "my weapon does nothing" (NOARMOR, NOWEAPON) named magic or poison by the share of
//   fire damage, so a magic or poison remark came where fire had hurt, and never where magic or poison came alone;
//   each kind is weighed by its own share now.
// - the Gladiator, entering a land too weak for him, said one time in six that it was too strong (his first "too weak"
//   line was never played).
// - "this land is at peace" (REGIONPACIFIED) at an area's border looked up whether the area, not its region, was
//   pacified, while the quests pacify regions: it spoke of another land's peace, or kept silent entering a pacified one.
namespace HeroRemarks
{
    void install();
}
