#pragma once

#include <imgui.h>
#include <string>

class Agent;

// Flight in the kits (creatures/Flight.h; owner, 2026-12-22): the same list
// wherever flight is set ("Cannot fly", "Wingless", "Wings on the body",
// "Wings for arms"; for a breed, "Not set" as well), and a badge for each
// way of flying, the same three for every breed.

// a round badge of this middle and radius: Flight::Style 1-3 (others: nothing)
// (dim: faint, as nobody flies in this world yet)
void DrawFlightBadge(ImDrawList* dl, ImVec2 middle, float radius, int style, bool dim = false);
// the badge a breed's eggs wear, or 0
int BreedFlightBadge(int species, int slot);
// a breed's setting (a row this wide), and the question whether to change
// those living
void BreedFlightSetting(int species, int slot, const std::string& name, float width);
// the Health Kit's section for one creature
void CreatureFlightSection(Agent* creature);

// Hopping the same (creatures/Hopping.h; owner, 2026-12-24: "options that we
// can apply in the same ways that we can apply flight"): Hopping::Style 1-4
void DrawHopBadge(ImDrawList* dl, ImVec2 middle, float radius, int style, bool dim = false);
int BreedHopBadge(int species, int slot);
// a breed's badges, side by side, hopping first: `middle` is the pair's
void DrawBreedBadges(ImDrawList* dl, ImVec2 middle, float radius, int species, int slot);
void BreedHopSetting(int species, int slot, const std::string& name, float width);
void CreatureHopSection(Agent* creature);

/* vim: set noet: */
