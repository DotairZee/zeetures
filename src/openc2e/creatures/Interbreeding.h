/*
 *  Interbreeding.h
 *  openc2e (Zeetures)
 *
 *  Which kinds of creature may have young together (Bunni's request; owner,
 *  2026-12-24: a dropdown in Preferences > World, for each world). None, as
 *  in Creatures 2, unless the player says otherwise: the world's kiss script
 *  mates only two of one kind.
 *
 *  Kinds here are the genus gene's: 0 norn, 1 grendel, 2 ettin, 3 geat (C2's
 *  fourth species set, which few packs use; it goes with norns). A baby of
 *  two kinds has genes and body parts from both parents, and is of the kind
 *  of whichever parent its genus gene came from (Breeding.h crossGenomes).
 */

#pragma once

#include <string>

class Agent;

namespace Interbreeding {

enum Setting { NONE, ALL, NORNS_GRENDELS, NORNS_ETTINS, ETTINS_GRENDELS, SETTING_COUNT };

// as Preferences lists them, and as the world's settings keep them
const char* settingName(int setting);
const char* settingKey(int setting);
int settingFromKey(const std::string& key); // -1: none of them

// may these two kinds have young together under this setting? (always, two
// of one kind)
bool allowed(int setting, int genusA, int genusB);
// this world's setting (None unless the player chose another)
int current();
void setCurrent(int setting);
// may they, in this world?
bool mayPair(int genusA, int genusB);
bool mayPair(const Agent* a, const Agent* b);
// the kinds that one may have young with in this world, its own among them:
// bit g for genus g
unsigned int partners(int genus);
unsigned int partners(int genus, int setting); // (under that setting)

} // namespace Interbreeding
