#pragma once

// Words: a creature knows a word once its familiarity (0-255) reaches
// WORD_KNOWN (CreatureSpeech.h).
const int WORD_KNOWN = 128;

// The learning curve (a player, 2026-11-30: babies learned their first words
// "pretty instantly"). Whatever the hearing, one hearing of a word not yet
// known moves it at most a share of the way to WORD_KNOWN: at best (looking
// at what it names, spoken to, a while since it last heard it) a baby needs
// 5 hearings, a child 4, an adolescent or youth 3, an adult 4, the old 5 and
// the senile 7. The share grows and shrinks with the creature's readiness
// (its brain, daze and stress, a polyglot, the Bony, and its temperament's
// quickness with new words). Heard again within MASSED_TICKS, a hearing's
// share is MASSED_SHARE of that: a few hearings spread out teach a word,
// hammering it does not (Horst & Samuelson 2008: words fast-mapped are not
// kept; Woodward, Markman & Fitzsimmons 1994: several labelings at about a
// year; Vlach, Sandhofer & Kornell 2008: spacing; Snow & Hoefnagel-Hoehle
// 1978: older learners quicker at first). A word it once knew is not held
// back (the experimental system's savings), nor is the Stone of Knowledge.
const unsigned int MASSED_TICKS = 150; // 15 s
const float MASSED_SHARE = 0.35f;
// the hearings a life stage needs at best (0 baby ... 6 senile)
int hearingsToLearn(int stage);
// the most one hearing may add (0-255) at a stage, for a readiness (1 for
// an ordinary creature), and whether it came again too soon
int hearingShare(int stage, float readiness, bool massed);
