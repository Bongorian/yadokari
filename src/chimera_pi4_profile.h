#pragma once
namespace groove {
// Bit order follows chimera_model(): MALE, FEMALE, CHILD, SONGBIRD, SEAL,
// ALLIGATOR, ELEPHANT. Core 0 publishes the mask only at the qualified clock.
// SONGBIRD passed the initial 450 us solo admission screen on the 8 GiB
// revision 1.5 board. Every other body exceeded 500 us in at least one
// live fixture. Concurrent tracks and inserts also consume the block budget.
inline constexpr unsigned kPi4ChimeraModels=1u<<3;
}
