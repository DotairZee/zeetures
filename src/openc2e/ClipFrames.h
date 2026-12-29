#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct ScreenFrame;

// The pictures of a clip while it is being recorded, and the GIF made of them
// (Help > Record a Clip: ClipRecorder.h). Nothing here knows of the game or
// the screen, so the tests can use it.
//
// Pictures are kept as RGB555, each as its difference from the one before,
// packed by zlib at its quickest; one in every twenty is whole, so the oldest
// can be let go without unpacking the rest. A window that changes size starts
// afresh with a whole picture of its new size.

struct ClipPicture {
	int width = 0, height = 0;
	std::vector<uint16_t> pixels;
};

// A picture of the window made smaller if it is larger than most by most
// (each of its pixels the average of those it stands for), as RGB555.
ClipPicture clipPicture(const ScreenFrame& frame, int most);
// The same picture on a canvas of another size: scaled to fit, in the middle,
// with black either side.
ClipPicture fitPicture(const ClipPicture& p, int width, int height);

struct ClipFrame {
	int64_t ms = 0; // when it was seen
	int width = 0, height = 0;
	bool whole = false; // not a difference
	std::vector<uint8_t> packed; // (empty: the same as the one before)
};

// Some of them, to be read from the first (a whole one); those before "from"
// are only there for what they lead to.
struct ClipReel {
	std::vector<std::shared_ptr<const ClipFrame>> frames;
	int64_t from = 0, to = 0; // ms
};

class ClipFrames {
  public:
	void add(int64_t ms, ClipPicture picture);
	void forgetBefore(int64_t ms); // (as far as whole pictures allow)
	void clear();
	ClipReel reel(int64_t from, int64_t to) const;
	size_t bytes() const { return held; }
	size_t count() const { return frames.size(); }
	int64_t oldest() const { return frames.empty() ? 0 : frames.front()->ms; }

  private:
	std::deque<std::shared_ptr<const ClipFrame>> frames;
	ClipPicture last;
	int sinceWhole = 0;
	size_t held = 0;
};

// Reads a reel's pictures one after another.
class ClipReader {
  public:
	explicit ClipReader(const ClipReel& r)
		: reel(r) {}
	// the next one within the reel's times; nullptr at the end
	const ClipFrame* next();
	const ClipPicture& picture() const { return now; }

  private:
	const ClipReel& reel;
	size_t at = 0;
	ClipPicture now;
	std::vector<uint8_t> buffer;
};

struct ClipGif {
	std::vector<uint8_t> bytes; // (empty: there was nothing to show, or it was cancelled)
	int width = 0, height = 0;
	int pictures = 0; // in the file
	double seconds = 0;
	int everyMs = 0; // between pictures
	int tries = 0;
	bool shortened = false; // only its end would fit
};

// The GIF, smaller in stages (narrower, fewer pictures a second, plainer) until
// it is no larger than limit. progress is given 0 to 1, and says false to stop.
ClipGif makeClipGif(const ClipReel& reel, size_t limit, const std::function<bool(float)>& progress);

// ---- its text file ----

// text without what is private in it: each of the home folders becomes "~",
// each of the names (the computer's user; whole words, any case) "(user)", and
// e-mail addresses "(address)"
std::string withoutPrivateThings(std::string text, const std::vector<std::string>& homes, const std::vector<std::string>& names);
// the last so many lines of a text
std::string lastLines(const std::string& text, size_t count);
