#pragma once
namespace groove {
// Bit order follows chimera_model(): MALE, FEMALE, CHILD, SONGBIRD, SEAL,
// ALLIGATOR, ELEPHANT. Core 0 publishes the mask only at the qualified clock.
// The three human bodies are one admission group because BODY can
// change on a held note. TALK and unison are checked independently.
inline constexpr unsigned kPi4ChimeraModels=(1u<<7)-1;
}
