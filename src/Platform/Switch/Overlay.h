// Tells an overlay how the game runs: the pictures it shows in a second and
// the memory it has allocated.
//
// SaltyNX counts the pictures of the console's own games from within them,
// and shares the count with overlays such as Status Monitor. It leaves
// homebrew alone, so this program fills in the same record itself:
//
//     homm3.nro --writes--> memory shared by SaltyNX --reads--> overlay
//                           | FpsRecord | HeapRecord |
//
// HeapRecord is ours; a Status Monitor that knows it shows it as HEAP.
// Without SaltyNX nothing happens.
#ifndef HOMM3_PLATFORM_SWITCH_OVERLAY_H
#define HOMM3_PLATFORM_SWITCH_OVERLAY_H

namespace platform::console {

// Finds SaltyNX. To be called first, while no other thread opens services.
void openOverlay();

// A picture of the game's was shown.
void countPicture();

// Brings the records up to date. Cheap, for frequent calls.
void tellOverlay();

}

#endif
