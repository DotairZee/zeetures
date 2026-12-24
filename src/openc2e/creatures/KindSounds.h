#pragma once

// Each kind's own voice (owner, 2026-12-19: "Make an ettin sound set so they
// are no longer silent ... from scratch, inspired by what already exists"; then
// "build them"). Our own sounds, made by art/creature_voice.py and shipped in
// zeetures-art: an ettin tongue of 21 syllables, the cries ettins borrowed from
// norns (pain, flinch, sneeze, giggle, kiss), the grendels' gaps (pain, where
// they laughed; sneeze and cough, where they shivered; kiss), and a nursing
// sound for each kind. A sound every kind played counts as the norns' (owner),
// so norns keep theirs. The world's own scripts are not edited: the sounds
// they ask for are swapped here, by kind and event, as they play. Each falls
// back to the game's sound when ours is missing.

#include <memory>
#include <string>

class Agent;
class VoiceData;
class caosVM;

namespace KindSounds {

// the sound a world script's SNDE or SNDC plays for this agent: ours in place
// of the norns' or a shared one, for a grendel or ettin, by the running
// script's event; otherwise the name as asked
int eventOf(caosVM* vm); // (the running script's event, when it is the target's own)
std::string forScript(Agent* targ, const std::string& name, int event);

// the yelp when told "no" (CreatureSpeech), 0-2
std::string yelp(int genus, int pick);
// a nursing baby's suckle (Nursing)
const char* suckle(int genus);

// The ettin tongue: the default; the world's "classic-ettin-voice" setting
// (Preferences, off) keeps the game's ettin.vce
bool classicEttinVoice();
void setClassicEttinVoice(bool on); // and gives every ettin in the world that voice now
// our ettin voice, or null when our syllables are missing
std::shared_ptr<VoiceData> ettinVoice();
// sets an ettin's voice by the setting (CreatureAgent::setCreature); false if
// it is not an ettin or should keep the game's voice
bool setEttinVoice(Agent* a);
bool speaksOurTongue(Agent* a); // (for the achievement)

} // namespace KindSounds
