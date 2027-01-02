#include "Language.h"
#include "Dancing.h"
#include "NewVerbs.h"
#include "SkeletalCreature.h"
#include "creatures/Achievements.h"
#include "creatures/Dreams.h"

#include "Agent.h"
#include "Engine.h"
#include "World.h"
#include "PointerAgent.h"
#include "historyManager.h"
#include "common/Random.h"
#include "common/devenv.h"
#include "creatures/CreatureAgent.h"
#include "creatures/CreatureSpeech.h"
#include "creatures/oldCreature.h"

#include <algorithm>
#include <cmath>
#include <fmt/core.h>

namespace Language {

namespace {

int s_fading = -1; // -1: not read yet
int s_ownWords = -1;
std::set<std::string> s_madeUp; // the words creatures of this world made up
constexpr int NEARLY_KNOWN = 90; // 70% of WORD_STRENGTH_KNOWN

bool watching() {
	static const bool watch = devenv("OPENC2E_WATCH_SPEECH") != nullptr;
	return watch;
}

std::string listWord(int w) {
	if (w < 0 || (size_t)w >= engine.wordlist.size())
		return {};
	std::string s = engine.wordlist[w];
	size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool isNoun(int w) {
	return w >= 16 && w < 56;
}

unsigned int now() {
	return world.worldtickcount;
}

int stageOf(oldCreature* c) {
	return c ? (int)c->getStage() : 4;
}

oldCreature* creatureOf(Agent* a) {
	auto* ca = dynamic_cast<CreatureAgent*>(a);
	return ca ? dynamic_cast<oldCreature*>(ca->getCreature()) : nullptr;
}

// the kind of thing an agent is, as the names of things go (C2's categories
// 0-39), or -1
int kindOf(Agent* a) {
	if (!a || a->isDying() || a->category < 0 || a->category > 39)
		return -1;
	return a->category;
}

constexpr int WORD_STRENGTH_KNOWN = 128; // (CreatureSpeech.h's WORD_KNOWN)
constexpr unsigned int MASSED = 150; // heard again sooner than this (15 s): little more learned
constexpr unsigned int SPACED_LONG = 6000; // ten minutes or more: settles it more

} // namespace

bool fading() {
	if (s_fading < 0)
		s_fading = readPlayerSetting("language-fading") == "0" ? 0 : 1;
	return s_fading == 1;
}

void setFading(bool on) {
	s_fading = on ? 1 : 0;
	writePlayerSetting("language-fading", on ? "1" : "0");
}

// ---- words made up, and words taught ----

bool ownWords() {
	if (s_ownWords < 0)
		s_ownWords = readPlayerSetting("language-own-words") == "0" ? 0 : 1;
	return s_ownWords == 1;
}

void setOwnWords(bool on) {
	s_ownWords = on ? 1 : 0;
	writePlayerSetting("language-own-words", on ? "1" : "0");
}

void reset() {
	s_madeUp.clear();
}

bool madeUp(const std::string& word) {
	return s_madeUp.count(word) != 0;
}

void noteMadeUp(const std::string& word) {
	s_madeUp.insert(word);
}

void noteTaught(const std::string& word) {
	s_madeUp.erase(word);
}

bool twoSounds(const std::string& word, const std::set<std::string>& sounds) {
	for (size_t i = 1; i < word.size(); i++)
		if (sounds.count(word.substr(0, i)) && sounds.count(word.substr(i)))
			return true;
	return false;
}

bool knowsKind(oldCreature* c, int kind) {
	if (!c)
		return false;
	for (int w = 16; w < 56 && (size_t)w < c->vocab.size(); w++)
		if (c->vocab[w] >= NEARLY_KNOWN && (kindOfWord(w) == kind || meaningOf(c, w) == kind))
			return true;
	return false;
}

bool refuses(oldCreature* c, const std::string& word, int kind) {
	return kind != 1 && madeUp(word) && (!ownWords() || knowsKind(c, kind));
}

int fainterBy(Source from, bool atOnce) {
	const int once = from == FROM_HAND ? 48 : from == FROM_MACHINE ? 32 : from == FROM_CREATURE ? 24 : from == FROM_MACHINE_FAR ? 16 : 0;
	return atOnce ? once / 3 : once;
}

// the first sound of a word in a creature's own tongue
static std::string firstSound(Agent* creature, const std::string& word) {
	const std::string s = nativeWord(creature, word.empty() ? "ba" : word);
	return s.substr(0, s.find('-'));
}

// two sounds of its own voice, from two words of the list; empty if the word
// is taken: a name or word it has, or one the player taught (known to some
// creature, and not made up)
static std::string makeUpWord(Agent* creature, oldCreature* c) {
	auto sound = [&]() {
		return firstSound(creature, listWord((int)rand_size_t(0, engine.wordlist.size() ? engine.wordlist.size() - 1 : 0)));
	};
	const std::string word = sound() + sound();
	if (word.size() < 3 || ownNameMeans(c, word) >= 0 || c->itemNames.count(word))
		return {};
	for (size_t w = 0; w < engine.wordlist.size(); w++)
		if (listWord((int)w) == word)
			return {};
	if (!madeUp(word))
		for (auto& a : world.agents)
			if (oldCreature* o = a && !a->isDying() ? creatureOf(a.get()) : nullptr; o && (o->ownNames.count(word) || o->itemNames.count(word)))
				return {};
	noteMadeUp(word);
	return word;
}

// a creature from a save that did not note it: which of its names were made
// up, by their sounds
static void sortNames(Agent* creature, oldCreature* c) {
	c->lang.namesUnsorted = false;
	if (!creature || (c->ownNames.empty() && c->itemNames.empty()))
		return;
	std::set<std::string> sounds;
	for (auto& a : world.agents) // (names spread between kinds: every tongue here)
		if (a && !a->isDying() && creatureOf(a.get()))
			for (size_t w = 0; w < engine.wordlist.size(); w++)
				sounds.insert(firstSound(a.get(), listWord((int)w)));
	auto sort = [&](const std::string& word) {
		if (twoSounds(word, sounds)) {
			noteMadeUp(word);
			if (watching())
				fmt::print("* MADE UP, by its sounds: \"{}\"\n", word);
		}
	};
	for (auto& [word, for_] : c->ownNames)
		if (!for_.count(1)) // (none is made up for the hand)
			sort(word);
	for (auto& [word, for_] : c->itemNames)
		sort(word);
}

// the game's word for a thing heard: the names made up for it grow fainter
static void fadeMadeUp(oldCreature* c, int kind, int fainter) {
	if (kind < 2 || fainter <= 0)
		return;
	auto fade = [&](const std::string& word, int& v) {
		if (v <= 0 || !madeUp(word))
			return;
		const bool knew = v >= WORD_STRENGTH_KNOWN;
		v = std::max(0, v - fainter);
		if (knew && v < WORD_STRENGTH_KNOWN && watching())
			fmt::print("* DROPS \"{}\" for \"{}\": {}\n", word, listWord(wordOfKind(kind)), world.history->findMoniker(c->getGenome()));
	};
	for (auto& [word, for_] : c->ownNames)
		if (auto it = for_.find(kind); it != for_.end())
			fade(word, it->second);
	for (auto& [word, for_] : c->itemNames)
		for (auto& [type, v] : for_)
			if (v > 0 && kindOfType(type) == kind)
				fade(word, v);
}

// ---- rules ----

int phraseLimit(int stage, int wordsKnown) {
	// (Brown 1973: utterances lengthen as language grows, not by age alone;
	// age is a ceiling here)
	static const int byStage[7] = {1, 2, 3, 4, 4, 4, 3};
	int cap = stage >= 0 && stage < 7 ? byStage[stage] : 4;
	int byWords = wordsKnown < 12 ? 1 : wordsKnown < 25 ? 2 : wordsKnown < 40 ? 3 : 4;
	return std::max(1, std::min(cap, byWords));
}

bool qualifiersAllowed(int stage, int wordsKnown) {
	return stage >= 2 && wordsKnown >= 30;
}

float fadePerMinute(float stability) {
	// heard once (stability 1): about 2 points a minute, so a word just
	// known is half forgotten in about half an hour; each step of stability
	// slows it (Ebbinghaus; Vlach, Sandhofer & Kornell 2008: spacing)
	return 2.0f / std::max(1.0f, stability);
}

bool settled(float stability) {
	return stability >= 8.0f; // (Bahrick 1984: what survives the first years is kept)
}

int likeKind(int kind) {
	switch (kind) {
		case 3: // nature
		case 4: // plant
		case 15: // badplant
		case 22: // leaf
		case 23: // root
		case 24: // flower
			return 0;
		case 6: // food
		case 7: // drink
		case 21: // seed
		case 25: // fruit
			return 1;
		case 17: // badbug
		case 18: // bug
		case 19: // badcritter
		case 20: // critter
			return 2;
		case 2: // button
		case 9: // implement
		case 11: // detritus
		case 12: // medicine
		case 13: // toy
			return 3;
		case 8: // dispensor
		case 26: // mover
		case 27: // lift
		case 28: // computer
		case 29: // mediabox
		case 32: // incubator
		case 33: // teleporter
		case 35: // machine
			return 4;
		case 36: // Norn
		case 37: // Grendel
		case 38: // Ettin
		case 39: // Shee
			return 5;
		case 5: // egg
		case 16: // nest
			return 6;
		default:
			return -1;
	}
}

float weightFor(const Weighing& w) {
	float k = 1.0f;
	const bool baby = w.listenerStage <= 0, adolescent = w.listenerStage == 2 || w.listenerStage == 3;
	switch (w.source) {
		case FROM_HAND:
			// (Shneidman et al. 2013; Weisleder & Fernald 2013: speech to the
			// child teaches; overheard speech, a little: Akhtar 2005)
			k = w.directed ? 1.0f : 0.5f;
			if (baby)
				k *= 1.5f; // (Kuhl, Tsao & Liu 2003: live speech tunes infants)
			break;
		case FROM_CREATURE:
			k = w.directed ? 1.5f : 0.6f;
			if (w.kin)
				k *= adolescent ? 1.0f : baby ? 2.5f : 2.0f; // family most, until adolescence
			else if (adolescent && std::abs(w.speakerStage - w.listenerStage) <= 1)
				k *= 1.5f; // (Kerswill & Williams 2000: peers shape the young)
			if (w.speakerStage >= 5)
				k *= 1.3f; // the old: rich vocabularies (Verhaeghen 2003)
			break;
		case FROM_MACHINE:
		case FROM_MACHINE_FAR:
			k = w.source == FROM_MACHINE ? 1.0f : 0.5f;
			// (Kuhl, Tsao & Liu 2003: recordings taught infants nothing):
			// machines are for the older
			k *= baby ? 0.3f : w.listenerStage >= 2 ? 1.25f : 1.0f;
			break;
		case FROM_SELF:
			k = 1.0f;
			break;
	}
	return k;
}

void updateGuess(int& guess, int& sure, int kindInView) {
	// propose, then verify (Trueswell, Medina, Hafri & Gleitman 2013): one
	// guess kept; seen again with it, surer; with something else, less sure,
	// and switched when no longer sure at all
	if (kindInView < 0)
		return;
	if (guess < 0) {
		guess = kindInView;
		sure = 70;
	} else if (guess == kindInView)
		sure = std::min(255, sure + 45);
	else {
		sure -= 60;
		if (sure <= 0) {
			guess = kindInView;
			sure = 50;
		}
	}
}

// ---- the creature's side ----

// its temperament's effect on a kind of learning (Temperament.h,
// LearningChannel; 1 for an average creature)
static float byTemperament(oldCreature* c, int channel) {
	return c ? Temperaments::learningFactor(c->temperament, channel) : 1.0f;
}

// how much a hearing (or saying) after a while settles a word: the steady
// more, and a word it already knows more for the incurious
static float settling(oldCreature* c, const ::WordMemory& m) {
	float f = byTemperament(c, Temperaments::LEARN_SETTLING);
	if (m.best >= WORD_STRENGTH_KNOWN)
		f *= byTemperament(c, Temperaments::LEARN_SETTLING_FAMILIAR);
	return f;
}

::WordMemory& memoryOf(oldCreature* c, int word) {
	auto& words = c->lang.words;
	if (words.size() <= (size_t)word)
		words.resize(std::max((size_t)word + 1, engine.wordlist.size()));
	::WordMemory& m = words[word];
	if (!m.set) {
		// filled in from what it knew before the system was on: a word known
		// already keeps its meaning and is kept for life (a colony turning the
		// system on loses nothing); one part learned starts afresh
		m.set = true;
		int v = (size_t)word < c->vocab.size() ? c->vocab[word] : 0;
		m.best = (unsigned char)v;
		if (v > 0) {
			m.lastHeard = now();
			m.stability = v >= WORD_STRENGTH_KNOWN ? 8.0f : 1.0f;
			if (isNoun(word)) {
				m.guess = (signed char)Language::kindOfWord(word);
				m.sure = (unsigned char)std::min(255, v);
				m.things = 3;
				m.types = 3;
			}
		}
	}
	return m;
}

int heard(Agent* listener, oldCreature* c, int word, int amount, const Hearing& h) {
	if (!c || word < 0)
		return amount;
	::WordMemory& m = memoryOf(c, word);
	const int stage = stageOf(c);
	oldCreature* sc = creatureOf(h.speaker);
	Weighing wt;
	wt.source = h.source;
	wt.listenerStage = stage;
	wt.speakerStage = sc ? stageOf(sc) : 4;
	wt.directed = h.directed;
	wt.kin = h.kin;
	float k = weightFor(wt);
	// its temperament: whom it learns from best (the sociable from other
	// creatures, the aloof from machines; the bold from strangers, the shy
	// from family), and a word still new to it (the curious)
	if (h.source == FROM_CREATURE)
		k *= byTemperament(c, Temperaments::LEARN_WORDS_CREATURES) *
			 byTemperament(c, h.kin ? Temperaments::LEARN_FROM_FAMILY : Temperaments::LEARN_FROM_STRANGERS);
	else if (h.source == FROM_MACHINE || h.source == FROM_MACHINE_FAR)
		k *= byTemperament(c, Temperaments::LEARN_WORDS_MACHINES);
	if ((int)m.best < WORD_STRENGTH_KNOWN)
		k *= byTemperament(c, Temperaments::LEARN_WORDS_NEW);

	// grounding: what this word is heard about
	const char* how = "";
	if (isNoun(word) && word != 16) { // ("me": whoever speaks)
		Agent* focus = c->getAttentionFocus().get();
		// waved at (HandWave.h): its eyes are on the hand, or what the hand
		// holds, whatever it is doing, so the hand's words are about that
		const bool eyesOnHand = c->wavedAt && h.source == FROM_HAND;
		if (eyesOnHand)
			focus = c->waveFocus();
		if (focus == listener)
			focus = nullptr;
		// looking at the hand only because the hand spoke to it (or touched
		// it): the word is about what it was looking at before, if that is
		// recent and still near (oldCreature::beforeHand)
		// (developer aid: OPENC2E_NO_BEFORE_HAND turns this off, for comparison)
		static const bool beforeHandOff = devenv("OPENC2E_NO_BEFORE_HAND") != nullptr;
		if (focus && h.source == FROM_HAND && focus == h.speaker && !beforeHandOff && !eyesOnHand) {
			Agent* was = c->beforeHand.get();
			const unsigned int t0 = c->beforeHandTick, t1 = now();
			if (was && !was->isDying() && t0 && t1 >= t0 && t1 - t0 < 1200 &&
				std::hypot(was->x + was->getWidth() / 2.0f - (listener->x + listener->getWidth() / 2.0f), was->y + was->getHeight() / 2.0f - (listener->y + listener->getHeight() / 2.0f)) < 500)
				focus = was;
		}
		Agent* thing = nullptr;
		if (h.source == FROM_MACHINE || h.source == FROM_MACHINE_FAR) {
			// a teaching machine shows the thing with the word
			int guess = m.guess, sure = m.sure;
			updateGuess(guess, sure, Language::kindOfWord(word));
			m.guess = (signed char)guess, m.sure = (unsigned char)sure;
			how = " (shown by a machine)";
		} else {
			// babies take a word for what they are looking at; from childhood
			// they follow what the speaker shows (Baldwin 1993; Tomasello &
			// Farrar 1986: naming what it already looks at teaches most)
			Agent* about = h.about && h.about != listener ? h.about : nullptr;
			// another creature names what it is looking at only when it means
			// that kind by the word; else ("me hungry", "yes food") it is
			// talking of something not in view, and teaches the sound only
			if (about && h.source == FROM_CREATURE)
				if (oldCreature* sc = creatureOf(h.speaker); sc && meaningOf(sc, word) != kindOf(about))
					about = nullptr;
			const bool aboutNothing = h.source == FROM_CREATURE && !about;
			if (aboutNothing)
				thing = nullptr;
			// (a thing it holds itself, shown it by the hand: that, for a
			// baby too, whose eyes are on it; Caitlin, 2026-12-16)
			else if (!about || (stage <= 0 && about->carriedby.get() != listener))
				thing = focus;
			else
				thing = about;
			// (the hand is a thing like any other: the word is about it only
			// when it is looking at the hand; until 2026-12-04, from
			// childhood, a word said with nothing in view or shown was
			// taken for the hand)
			int kind = kindOf(thing);
			if (kind < 0) {
				k *= 0.3f; // heard about nothing in view: its sound, not its sense
				how = " (nothing in view)";
			} else {
				k *= thing == focus ? 2.5f : 1.5f;
				how = thing == focus ? " (what it looks at)" : " (what is shown)";
				// mutual exclusivity (Markman & Wachtel 1988; Lewis et al. 2020):
				// a new word for a thing it already has a word for is taken to
				// be for something else, more so the more words it knows
				bool named = false;
				if (m.guess < 0)
					for (size_t w = 16; w < 56 && w < c->lang.words.size(); w++)
						if ((int)w != word && c->lang.words[w].set && c->lang.words[w].guess == kind && c->lang.words[w].sure >= 128 && knowsWord(c, (int)w))
							named = true;
				if (named && rand_float(0, 1) < std::min(0.85f, 0.25f + wordsKnown(c) / 60.0f)) {
					k *= 0.5f;
					how = " (it has a word for that already)";
				} else {
					int guess = m.guess, sure = m.sure;
					updateGuess(guess, sure, kind);
					m.guess = (signed char)guess, m.sure = (unsigned char)sure;
					// the things heard for: one only, and it means only that
					unsigned int unid = thing->getUNID();
					if (m.things == 0)
						m.firstThing = unid, m.things = 1;
					else if (unid != m.firstThing && m.things < 3)
						m.things++;
					// and the types: a baby keeps a kind's word as the name
					// of the first type it heard it for; from childhood,
					// heard for another type, it broadens to the kind
					if (unsigned int type = typeOf(thing)) {
						if (m.types == 0 || !m.firstType)
							m.firstType = type, m.types = 1;
						else if (type != m.firstType && m.types < 3 && broadensAt(stage)) {
							m.types++;
							if (watching() && m.types == 2)
								fmt::print("* BROADENS \"{}\" to all {}: {}\n", listWord(word), listWord(m.guess >= 0 ? Language::wordOfKind(m.guess) : word),
									world.history->findMoniker(c->getGenome()));
						}
					}
				}
			}
		}
	} else if (word == NewVerbs::DANCE) {
		k *= (Dancing::isDancing(listener) ? 2.5f : 0.7f) * byTemperament(c, Temperaments::LEARN_WORDS_VERBS);
	} else if (word == NewVerbs::FLY || word == NewVerbs::SWIM) {
		auto* body = dynamic_cast<SkeletalCreature*>(listener);
		const bool doing = body && (word == NewVerbs::FLY ? body->flying() : body->swimming());
		k *= (doing ? 2.0f : 0.7f) * byTemperament(c, Temperaments::LEARN_WORDS_VERBS);
	} else if (word >= 0 && word <= 13 && word != 8) {
		// a verb: heard while doing it (the energetic learn by doing)
		k *= (c->getDecisionId() == word ? 2.0f : 0.7f) * byTemperament(c, Temperaments::LEARN_WORDS_VERBS);
	} else if (word >= 56 && word <= 72) {
		// a feeling: heard while feeling it
		k *= c->getDrive((unsigned int)(word - 56)) > 140 ? 2.0f : 0.6f;
	}

	// spacing (Vlach, Sandhofer & Kornell 2008; Childers & Tomasello 2002)
	const unsigned int t = now();
	const unsigned int since = m.lastHeard && t >= m.lastHeard ? t - m.lastHeard : 0;
	if (m.lastHeard == 0 || (int)m.best == 0)
		m.stability = std::max(m.stability, 1.0f);
	else if (since < MASSED)
		k *= std::min(1.0f, 0.35f * byTemperament(c, Temperaments::LEARN_WORDS_BURSTS)); // again at once: hardly more (a little more for the placid)
	else
		m.stability = std::min(10.0f, m.stability + (since >= SPACED_LONG ? 1.0f : 0.5f) * settling(c, m));
	// once known, quickly known again (savings: Bowers et al. 2009)
	int v = (size_t)word < c->vocab.size() ? c->vocab[word] : 0;
	if (m.best >= WORD_STRENGTH_KNOWN && v < WORD_STRENGTH_KNOWN)
		k *= 2.5f;
	// (the hand's "food" works against "domah": Caitlin, 2027-01-01)
	if (isNoun(word))
		fadeMadeUp(c, kindOfWord(word), fainterBy(h.source, m.lastHeard != 0 && since < MASSED));
	m.lastHeard = std::max(1u, t);
	m.sinceSleep = true;
	// a verb heard (or said) in use comes to join other words (verb islands)
	if (((word >= 0 && word <= NewVerbs::LAST_VERB) || word == 75 || word == NewVerbs::DANCE) && m.uses < 255)
		m.uses++;
	int got = std::max(0, (int)std::lround(amount * k));
	// (the most it reaches is kept once the learning curve has had its say:
	// reached)
	if (watching() && got > 0)
		fmt::print("* HEARS {} \"{}\" x{:.2f}{}{}\n", c->getGenome() ? world.history->findMoniker(c->getGenome()) : std::string(), listWord(word), k, how,
			isNoun(word) && word != 16 && m.guess >= 0 ? fmt::format(", takes it for {} ({})", listWord(Language::wordOfKind(m.guess)), (int)m.sure) : std::string());
	return got;
}

bool knewOnce(oldCreature* c, int word) {
	if (!c || word < 0 || (size_t)word >= engine.wordlist.size())
		return false;
	return memoryOf(c, word).best >= WORD_STRENGTH_KNOWN;
}

void reached(oldCreature* c, int word, int strength) {
	if (!c || word < 0 || (size_t)word >= engine.wordlist.size())
		return;
	::WordMemory& m = memoryOf(c, word);
	m.best = (unsigned char)std::clamp(std::max((int)m.best, strength), 0, 255);
}

void said(oldCreature* c, int word) {
	if (!c || word < 0 || (size_t)word >= engine.wordlist.size())
		return;
	::WordMemory& m = memoryOf(c, word);
	const unsigned int t = now();
	const unsigned int since = m.lastHeard && t >= m.lastHeard ? t - m.lastHeard : 0;
	// saying it is the best practice (retrieval: Karpicke & Roediger 2008)
	if (since >= MASSED)
		m.stability = std::min(10.0f, m.stability + 0.3f * settling(c, m));
	if (c->vocab.size() > (size_t)word)
		c->vocab[word] = (unsigned char)std::min(255, c->vocab[word] + 6);
	m.lastHeard = std::max(1u, t);
	m.sinceSleep = true;
	if (m.uses < 255)
		m.uses++;
}

int settleInSleep(oldCreature* c, int word) {
	if (!c)
		return 0;
	LanguageMemory& L = c->lang;
	const float slept = byTemperament(c, Temperaments::LEARN_SLEEP_SETTLING);
	int n = 0, pending = 0;
	auto settle = [&](::WordMemory& m) {
		m.stability = std::min(10.0f, m.stability + slept);
		m.sinceSleep = false;
		n++;
	};
	if (word >= 0 && (size_t)word < L.words.size() && L.words[word].set && L.words[word].sinceSleep)
		settle(L.words[word]);
	for (auto& m : L.words)
		if (m.set && m.sinceSleep)
			pending++;
	int others = (pending + 1) / 2;
	for (auto& m : L.words)
		if (others > 0 && m.set && m.sinceSleep) {
			settle(m);
			others--;
		}
	return n;
}

int unsettled(oldCreature* c) {
	if (!c)
		return 0;
	int n = 0;
	for (auto& m : c->lang.words)
		if (m.set && m.sinceSleep)
			n++;
	return n;
}

void tick(Agent* creature, oldCreature* c) {
	if (!c || !c->isAlive())
		return;
	LanguageMemory& L = c->lang;
	if (L.namesUnsorted)
		sortNames(creature, c);
	// sleep settles what was heard that day (Williams & Horst 2014)
	bool asleep = c->isAsleep();
	const unsigned int t0 = now();
	if (asleep && !L.wasAsleep)
		L.sleptAt = t0;
	// (with dreams, their replay settles the words instead: Dreams.h)
	if (Dreams::off() && L.wasAsleep && !asleep && L.sleptAt && t0 >= L.sleptAt && t0 - L.sleptAt >= 600) {
		int n = 0;
		// (the placid settle more in their sleep: Temperament.h,
		// LEARN_SLEEP_SETTLING)
		const float slept = byTemperament(c, Temperaments::LEARN_SLEEP_SETTLING);
		for (auto& m : L.words)
			if (m.set && m.sinceSleep) {
				m.stability = std::min(10.0f, m.stability + slept);
				m.sinceSleep = false;
				n++;
			}
		if (watching() && n)
			fmt::print("* SLEPT ON {} words: {}\n", n, world.history->findMoniker(c->getGenome()));
	}
	L.wasAsleep = asleep;
	if (!fading())
		return;
	// fading, once a minute (each creature at its own moment)
	const unsigned int t = now();
	if (L.lastFade == 0 || t < L.lastFade) {
		L.lastFade = t - (creature ? creature->getUNID() % 600 : 0);
		return;
	}
	if (t - L.lastFade < 600)
		return;
	L.lastFade = t;
	for (size_t w = 0; w < c->vocab.size(); w++) {
		if (c->vocab[w] == 0)
			continue;
		::WordMemory& m = memoryOf(c, (int)w);
		if (settled(m.stability) || (m.lastHeard && t - m.lastHeard < 1200))
			continue;
		float loss = fadePerMinute(m.stability) + m.fadeCarry;
		int whole = (int)loss;
		m.fadeCarry = loss - whole;
		if (whole <= 0)
			continue;
		bool knew = c->vocab[w] >= WORD_STRENGTH_KNOWN;
		c->vocab[w] = (unsigned char)std::max(0, (int)c->vocab[w] - whole);
		if (knew && c->vocab[w] < WORD_STRENGTH_KNOWN && watching())
			fmt::print("* FORGETS \"{}\": {}\n", listWord((int)w), world.history->findMoniker(c->getGenome()));
	}
}

bool understands(oldCreature* c, int word) {
	if (c && word == 16)
		return true; // "me", known from birth (Caitlin, 2026-12-04)
	// (Fenson et al. 1994: words understood run ahead of words said)
	return c && word >= 0 && (size_t)word < c->vocab.size() && c->vocab[word] >= WORD_STRENGTH_KNOWN / 2;
}

int meaningOf(oldCreature* c, int word) {
	if (!isNoun(word))
		return -1;
	if (word == 16)
		return 0; // "me"
	::WordMemory& m = memoryOf(c, word);
	return m.guess;
}

bool tooNarrow(oldCreature* c, int word, Agent* thing) {
	if (!isNoun(word) || !thing)
		return false;
	::WordMemory& m = memoryOf(c, word);
	// (Rescorla 1980; underextension: a word heard for one thing is that thing's)
	if (m.things == 1 && m.firstThing != 0 && thing->getUNID() != m.firstThing)
		return true;
	// (and heard for one type of thing only, it is that type's name: "food"
	// for the cheese, not for the carrot; Rosch et al. 1976)
	const unsigned int type = typeOf(thing);
	return m.types == 1 && m.firstType != 0 && type != 0 && type != m.firstType;
}

Naming nameFor(Agent* creature, oldCreature* c, int kind, bool mayCoin) {
	Naming n;
	if (!c || kind < 0 || kind > 39)
		return n;
	// a thing of this kind it is looking at: its type's own name, if it
	// knows one ("mushroom" for the mushroom, still a fruit to it)
	Agent* focus = c->getAttentionFocus().get();
	if (focus && (focus == creature || kindOf(focus) != kind))
		focus = nullptr;
	// (or the thing the hand just asked it to look at, before its eyes are
	// there: "look", with the hand at the tomato)
	if (!focus)
		if (Agent* asked = c->lookAt.get(); asked && !asked->isDying() && kindOf(asked) == kind)
			focus = asked;
	const unsigned int focusType = typeOf(focus);
	if (focusType) {
		if (std::string item = itemNameFor(c, focusType); !item.empty()) {
			n.own = item;
			n.type = focusType;
			return n;
		}
		// one it speaks of a lot and has no name for: in time it makes one
		// up (as for kinds, below), unless it knows the kind's word (until
		// 2027-01-01 even then: "mahyau" for a button it could name)
		int& talked = c->lang.talkedOf[focusType];
		talked = std::min(talked + 1, 1000);
		if (mayCoin && ownWords() && stageOf(c) >= 2 && talked >= 8 && c->itemNames.size() < 40 && rand_float(0, 1) < 0.15f && !knowsKind(c, kind)) {
			if (const std::string word = makeUpWord(creature, c); !word.empty()) {
				c->itemNames[word][focusType] = 150;
				n.own = word;
				n.type = focusType;
				n.coined = true;
				if (watching())
					fmt::print("* COINS \"{}\" for one kind of {}: {}\n", word, listWord(Language::wordOfKind(kind)), world.history->findMoniker(c->getGenome()));
				return n;
			}
		}
	}
	if (kind >= 1 && kind <= 35)
		if (std::string own = ownNameFor(c, kind); !own.empty()) {
			n.own = own;
			return n;
		}
	// the game's word it takes to mean this kind (the surest), among the
	// words it is ready to say (CreatureSpeech.h, canSay)
	int best = -1, sure = -1;
	for (int w = 16; w < 56; w++) {
		if (!canSay(c, w) || (focus && tooNarrow(c, w, focus)))
			continue;
		int means = meaningOf(c, w);
		::WordMemory& m = memoryOf(c, w);
		if (means == kind && (int)m.sure > sure)
			best = w, sure = m.sure;
	}
	if (best >= 0) {
		n.word = best;
		n.unsure = sure < 120;
		return n;
	}
	const int stage = stageOf(c);
	// the young borrow the word for a like kind (Clark 1973; Rescorla 1980:
	// about a third of early words are stretched)
	if (stage >= 1 && stage <= 2 && likeKind(kind) >= 0 && rand_float(0, 1) < 0.33f)
		for (int w = 16; w < 56; w++) {
			int means = knowsWord(c, w) ? meaningOf(c, w) : -1;
			if (means >= 0 && means != kind && likeKind(means) == likeKind(kind)) {
				n.word = w;
				n.borrowed = true;
				if (watching())
					fmt::print("* STRETCHES \"{}\" to {}: {}\n", listWord(w), listWord(Language::wordOfKind(kind)), world.history->findMoniker(c->getGenome()));
				return n;
			}
		}
	// a name for it it has heard but not yet learned: it tries that (the
	// naming game: a speaker uses its best name, Steels 1995)
	if (kind >= 1 && kind <= 35) {
		std::string best;
		int most = 23;
		for (auto& [w, for_] : c->ownNames)
			if (auto it = for_.find(kind); it != for_.end() && it->second > most && !refuses(c, w, kind))
				most = it->second, best = w;
		if (!best.empty()) {
			n.own = best;
			n.unsure = true;
			return n;
		}
	}
	// no word for it at all: make one up in its own tongue (Steels 2003;
	// Baronchelli et al. 2006: a population settles on invented names)
	if (mayCoin && ownWords() && stage >= 2 && kind >= 2 && kind <= 35 && c->ownNames.size() < 40 && rand_float(0, 1) < 0.15f && !knowsKind(c, kind)) {
		if (const std::string word = makeUpWord(creature, c); !word.empty()) {
			c->ownNames[word][kind] = 150;
			n.own = word;
			n.coined = true;
			if (watching())
				fmt::print("* COINS \"{}\" for {}: {}\n", word, listWord(Language::wordOfKind(kind)), world.history->findMoniker(c->getGenome()));
		}
	}
	return n;
}

void agreed(oldCreature* c, const std::string& word, int kind) {
	// the naming game's rule (Baronchelli et al. 2006): understood, both drop
	// their other names for the thing
	if (!c)
		return;
	for (auto& [w, for_] : c->ownNames)
		if (w != word)
			if (auto it = for_.find(kind); it != for_.end())
				it->second = std::max(0, it->second - (int)std::lround(80 * byTemperament(c, Temperaments::LEARN_COLONY_WORDS))); // (the sociable let go sooner)
}

void heardInOrder(oldCreature* c, const std::vector<int>& words) {
	if (!c || stageOf(c) > 1 || words.empty())
		return;
	auto& pairs = c->lang.pairs;
	if (words.size() == 1) {
		::WordMemory& m = memoryOf(c, words[0]);
		if (m.alone < 255)
			m.alone++;
		return;
	}
	for (size_t i = 0; i + 1 < words.size(); i++) {
		if (words[i] == words[i + 1])
			continue;
		pairs[{words[i], words[i + 1]}]++;
		// heard apart from each other elsewhere: not one word
	}
	if (pairs.size() > 24) {
		auto least = pairs.begin();
		for (auto it = pairs.begin(); it != pairs.end(); ++it)
			if (it->second < least->second)
				least = it;
		pairs.erase(least);
	}
}

std::string runTogether(oldCreature* c, int word, int& partner) {
	partner = -1;
	if (!c || stageOf(c) != 1)
		return {};
	// (Saffran, Aslin & Newport 1996: words are found as sounds that keep
	// together; the young run often-heard neighbours into one until heard apart)
	for (auto& [p, n] : c->lang.pairs)
		if (p.first == word && n >= 3 && knowsWord(c, p.second) && n > 2 * memoryOf(c, word).alone && n > 2 * memoryOf(c, p.second).alone) {
			partner = p.second;
			return listWord(word) + listWord(p.second);
		}
	return {};
}

std::string babble(Agent* creature, oldCreature* c) {
	// how much it has been spoken to (Oller et al. 1999; Cychosz et al. 2021:
	// canonical babbling comes in the first year; late babbling is a warning)
	int heardSum = 0;
	for (auto v : c->vocab)
		heardSum += v;
	if (heardSum < 60 && rand_float(0, 1) < 0.5f)
		return "mm";
	// a syllable of its tongue, doubled ("ba-ba"); later, two different
	auto syllable = [&]() {
		int w = (int)rand_size_t(0, engine.wordlist.size() ? engine.wordlist.size() - 1 : 0);
		std::string s = nativeWord(creature, listWord(w).empty() ? "ba" : listWord(w));
		size_t dash = s.find('-');
		return dash == std::string::npos ? s : s.substr(0, dash);
	};
	std::string a = syllable();
	if (heardSum < 400)
		return a + "-" + a;
	return a + "-" + syllable();
}

bool searchingForWord(oldCreature* c) {
	// (Burke et al. 1991: the old keep their words but more often reach for one)
	int stage = stageOf(c);
	return (stage == 5 && rand_float(0, 1) < 0.04f) || (stage >= 6 && rand_float(0, 1) < 0.1f);
}

// ---- names for particular things ----

unsigned int typeOf(Agent* a) {
	if (!a || a->isDying() || (a->family != 2 && a->family != 3) || a->category < 2 || a->category > 35)
		return 0;
	return typeKey(a->family, a->genus, a->species);
}

int kindOfType(unsigned int type) {
	if (!type)
		return -1;
	return world.findCategory((unsigned char)(type >> 24), (unsigned char)((type >> 16) & 0xff), (unsigned short)(type & 0xffff));
}

unsigned int typeKey(int family, int genus, int species) {
	return ((unsigned int)(family & 0xff) << 24) | ((unsigned int)(genus & 0xff) << 16) | (unsigned int)(species & 0xffff);
}

float itemNamePace(int stage) {
	// the young learn the names of things fastest (Rosch et al. 1976: the
	// names of everyday things come first), on top of each stage's own pace
	static const float pace[7] = {0.75f * 1.5f, 1.25f * 1.3f, 1.1f, 1.0f, 0.9f, 0.7f, 0.4f};
	return pace[std::clamp(stage, 0, 6)];
}

bool broadensAt(int stage) {
	return stage >= 1;
}

void strengthenItemName(ItemNames& names, const std::string& word, unsigned int type, int more, int fainter, size_t most) {
	int& v = names[word][type];
	v = std::min(255, v + more);
	// one name for a thing, one thing for a name (Markman 1990)
	for (auto& [w, for_] : names)
		for (auto& [t, other] : for_)
			if ((w == word) != (t == type))
				other = std::max(0, other - fainter);
	if (names.size() > most) {
		auto least = names.end();
		int fewest = 1 << 30;
		for (auto it = names.begin(); it != names.end(); ++it) {
			int best = 0;
			for (auto& [t, n] : it->second)
				best = std::max(best, n);
			if (it->first != word && best < fewest)
				fewest = best, least = it;
		}
		if (least != names.end())
			names.erase(least);
	}
}

unsigned int itemNameIn(const ItemNames& names, const std::string& word, int known) {
	auto it = names.find(word);
	if (it == names.end())
		return 0;
	unsigned int best = 0;
	int most = known - 1;
	for (auto& [type, v] : it->second)
		if (v > most)
			most = v, best = type;
	return best;
}

unsigned int itemNameMeans(oldCreature* c, const std::string& word) {
	return c ? itemNameIn(c->itemNames, word, WORD_KNOWN) : 0;
}

std::string itemNameFor(oldCreature* c, unsigned int type) {
	std::string best;
	int most = WORD_KNOWN - 1;
	if (c && type)
		for (auto& [word, for_] : c->itemNames)
			if (auto it = for_.find(type); (ownWords() || !madeUp(word)) && it != for_.end() && it->second > most && itemNameMeans(c, word) == type)
				most = it->second, best = word;
	return best;
}

int itemNamesKnown(oldCreature* c) {
	int n = 0;
	if (c)
		for (auto& [word, for_] : c->itemNames)
			n += itemNameMeans(c, word) != 0;
	return n;
}

void hearItemName(oldCreature* c, const std::string& word, unsigned int type, int amount) {
	const size_t mostNames = 40;
	if (!c || word.empty() || !type || !c->isAlive() || c->isAsleep() || c->isUnconscious())
		return;
	const int stage = stageOf(c);
	const bool knew = itemNameMeans(c, word) == type;
	const int more = (int)std::lround(amount * itemNamePace(stage));
	// what the word meant before, and the thing's other names, grow fainter
	// (the young keep to one name, as with names of their own)
	strengthenItemName(c->itemNames, word, type, more, stage <= 2 ? more : more / 2, mostNames);
	if (!knew && itemNameMeans(c, word) == type && amount == HEAR_HAND) // (a name you taught it: What's My Name?)
		Achievements::note("whats_my_name", world.history->findMoniker(c->getGenome()), word);
	if (!knew && itemNameMeans(c, word) == type && watching())
		fmt::print("* LEARNS \"{}\" for one kind of {}: {}\n", word, listWord(Language::wordOfKind(std::max(0, kindOfType(type)))), world.history->findMoniker(c->getGenome()));
}

std::string callsThing(oldCreature* c, Agent* thing, bool* itemName) {
	if (itemName)
		*itemName = false;
	if (!c || !thing)
		return {};
	if (std::string item = itemNameFor(c, typeOf(thing)); !item.empty()) {
		if (itemName)
			*itemName = true;
		return item;
	}
	const int kind = kindOf(thing);
	if (kind < 0)
		return {};
	if (kind >= 1 && kind <= 35)
		if (std::string own = ownNameFor(c, kind); !own.empty())
			return own;
	for (int w = 16; w < 56; w++)
		if (knowsWord(c, w) && meaningOf(c, w) == kind && !tooNarrow(c, w, thing))
			return listWord(w);
	return {};
}

} // namespace Language
