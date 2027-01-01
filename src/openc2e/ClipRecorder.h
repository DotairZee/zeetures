#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>

// Help > Record a Clip (owner, 2026-12-29: "a clip recording feature for bug
// testing"): a few seconds of play as an animated GIF on the Desktop, which
// plays anywhere and shows in a GitHub issue or on Discord, and a text file
// beside it that says what the picture cannot (the version, the world tick,
// what was clicked, the log's lines).
//
// The backend hands over the game window's picture ten times a second while
// one is wanted (Backend.h FrameSink); a thread of its own makes each smaller
// and packs it (ClipFrames.h), and another makes the GIF, so the game does not
// wait for either. Either the player starts and stops a recording, or, if they
// have asked for it, the last thirty seconds are always kept, to be saved once
// something has happened.
//
// Everything here is called on the main thread.
namespace ClipRecorder {

constexpr int kLongestSeconds = 120; // a recording stops by itself
constexpr int kKeptSeconds = 30;

void tick(); // each frame drawn, the interface's (Openc2eImGui::Update)

void start();
void stop(); // and makes its GIF
bool recording();
double recordedSeconds();

bool keeping(); // the last thirty seconds, always (a setting: "clip-keep")
void setKeeping(bool on);
double keptSeconds(); // how much there is so far
void saveLast(); // makes a GIF of them

bool making(); // a GIF is being made
float madeSoFar(); // 0 to 1
// how the last one went; empty before any
const std::filesystem::path& madeGif();
const std::filesystem::path& madeText();
const std::string& error();
void forgetMade();
unsigned int finished(); // how many have ended, well or not (the window opens at a new one)

size_t memoryUsed(); // by the pictures kept, bytes

// the hand pressed a button on the world, before anything comes of it
void noteWorldPress(unsigned int button, int x, int y);

// The program is ending: a recording is stopped and its GIF begun while the
// world is still there; then, once the world is saved, what is being made is
// waited for (at most twenty seconds, then given up, leaving no file behind).
// beat is called while it waits.
void beforeQuit();
void finishAtQuit(const std::function<void()>& beat = nullptr);

// text for others to read, without the player's account name and home folder
std::string withoutNames(const std::string& text);

} // namespace ClipRecorder
