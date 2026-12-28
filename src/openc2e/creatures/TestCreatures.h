#pragma once

// Test creatures (the Breed Builder's Test in Game; owner, 2026-12-23): a
// creature of a breed still being made, put in the hand to try out in the
// player's own world. It lives like any other, but only for now:
//  * it is never saved: not its body, its records, its death, its place in
//    the life log, or what others feel about it, so it is gone when the
//    world or the game is closed;
//  * its genes go nowhere: it cannot conceive, father, be a donor, be
//    spliced, or leave its genome in the world's folder when it dies.
// Its pictures are in a folder of their own, looked in last (PathResolver),
// under a breed slot no real breed uses, and removed as the game starts and
// ends. Creatures are known here by moniker.

#include <filesystem>
#include <string>

class Agent;
class Creature;

namespace TestCreatures {

void add(const std::string& moniker);
bool is(const std::string& moniker);
bool is(Creature* c);
bool is(Agent* a);
// A save's text without the lines that name one of them: others' bonds,
// stories, and memories of meeting them, illnesses, achievements. (Every such
// record is a line of its own; their own records, of several lines, are never
// written.)
std::string without(const std::string& text);
bool any(); // has there been one? (without them, a text is as it is)
bool takeOutOf(const std::filesystem::path& file); // the same for a file; false: couldn't

// the folder of their pictures (Images, Body Data); clearPictures empties it
std::filesystem::path pictures();
void clearPictures();

} // namespace TestCreatures
