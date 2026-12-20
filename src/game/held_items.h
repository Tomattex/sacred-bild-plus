#pragma once

// The scripts' test whether the hero holds an item also said yes for an item lying anywhere in the world when an item of
// the same kind was among the log book's quest items. Once a whisky barrel was picked up for Pure Water, a whisky
// barrel lying elsewhere counted as the hero's: the barman of Whisky Supplier bought it at every talk (1000 gold each
// time) and never came to the quest's end (also in the original game). An item counts now only where the hero holds
// it: in the log book's quest items or among the things it carries.
namespace HeldItems
{
    void install();
}
