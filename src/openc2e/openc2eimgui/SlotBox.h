#pragma once

#include <functional>
#include <set>
#include <string>

// A field for a breed slot (creatures/BreedSlots.h) that can be typed into and
// also has a list to choose from (owner, 2026-12-28: "make it so it's a
// dropdown AND a field that can be typed into"). There are 475,254 slots, so
// the list draws only the rows in view.
//
// slot: the one chosen (-1: none yet), which changes when one that is free is
// typed (Enter, or a click anywhere else) or picked from the list.
// used: the slots that may be in use; the list leaves out those `why` has
// something to say about. why: who is in a slot, "" if it is free.
// Returns whether what is in the field can be used; if not, `problem` says why
// once the player has finished typing. A slot that is in use stays in the
// field, in red, and `slot` stays as it was: what goes ahead with the slot
// should be greyed out meanwhile.
bool SlotBox(const char* id, int& slot, const std::set<int>& used, const std::function<std::string(int)>& why, std::string* problem = nullptr);
