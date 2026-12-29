#include "ClipFrames.h"

#include "common/backend/Backend.h" // (ScreenFrame)
#include "fileformats/gifImage.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include <zlib.h>

namespace {

constexpr int kWholeEvery = 20;

uint16_t rgb555(uint32_t r, uint32_t g, uint32_t b) { // (each 0-255)
	return (uint16_t)((((r * 31 + 127) / 255) << 10) | (((g * 31 + 127) / 255) << 5) | ((b * 31 + 127) / 255));
}

// the 32-bit picture src, made w by h: each pixel the average of those it
// covers (or, made larger, of the parts of them it lies on)
std::vector<uint16_t> scaled(const ScreenFrame& src, int w, int h) {
	std::vector<uint16_t> out((size_t)w * h);
	if (w == src.width && h == src.height) {
		for (int y = 0; y < h; y++) {
			const uint8_t* p = src.pixels + (size_t)y * src.pitch;
			uint16_t* o = out.data() + (size_t)y * w;
			for (int x = 0; x < w; x++, p += 4)
				o[x] = rgb555(p[src.r], p[src.g], p[src.b]);
		}
		return out;
	}
	struct Span {
		int from;
		std::vector<uint32_t> weights; // (256 together)
	};
	auto spans = [](int from, int to) {
		std::vector<Span> all(to);
		for (int i = 0; i < to; i++) {
			const double a = (double)i * from / to, b = (double)(i + 1) * from / to;
			const int first = std::min((int)a, from - 1), last = std::clamp((int)std::ceil(b) - 1, first, from - 1);
			all[i].from = first;
			uint32_t given = 0;
			double seen = 0;
			for (int k = first; k <= last; k++) {
				seen += std::min<double>(b, k + 1) - std::max<double>(a, k);
				const uint32_t upTo = k == last ? 256 : (uint32_t)std::lround(256 * std::min(1.0, seen / (b - a)));
				all[i].weights.push_back(upTo - given);
				given = upTo;
			}
		}
		return all;
	};
	const auto across = spans(src.width, w), down = spans(src.height, h);
	std::vector<uint32_t> row((size_t)w * 3), sum((size_t)w * 3);
	int rowOf = -1; // which of its rows "row" is (one may count toward two)
	for (int y = 0; y < h; y++) {
		std::fill(sum.begin(), sum.end(), 0);
		for (size_t k = 0; k < down[y].weights.size(); k++) {
			const int sy = down[y].from + (int)k;
			if (sy != rowOf) {
				rowOf = sy;
				const uint8_t* line = src.pixels + (size_t)sy * src.pitch;
				for (int x = 0; x < w; x++) {
					const uint8_t* p = line + (size_t)across[x].from * 4;
					uint32_t r = 0, g = 0, b = 0;
					for (uint32_t weight : across[x].weights) {
						r += weight * p[src.r];
						g += weight * p[src.g];
						b += weight * p[src.b];
						p += 4;
					}
					row[(size_t)x * 3] = r, row[(size_t)x * 3 + 1] = g, row[(size_t)x * 3 + 2] = b;
				}
			}
			const uint32_t weight = down[y].weights[k];
			for (size_t x = 0; x < row.size(); x++)
				sum[x] += weight * row[x];
		}
		uint16_t* o = out.data() + (size_t)y * w;
		for (int x = 0; x < w; x++)
			o[x] = rgb555((sum[(size_t)x * 3] + 32768) >> 16, (sum[(size_t)x * 3 + 1] + 32768) >> 16, (sum[(size_t)x * 3 + 2] + 32768) >> 16);
	}
	return out;
}

// w by h made to fit in fw by fh, never larger than it was unless asked
void fit(int w, int h, int fw, int fh, bool larger, int& tw, int& th) {
	double s = std::min((double)fw / w, (double)fh / h);
	if (!larger)
		s = std::min(s, 1.0);
	tw = std::clamp((int)std::lround(w * s), 1, fw);
	th = std::clamp((int)std::lround(h * s), 1, fh);
}

} // namespace

ClipPicture clipPicture(const ScreenFrame& frame, int most) {
	ClipPicture p;
	fit(frame.width, frame.height, most, most, false, p.width, p.height);
	p.pixels = scaled(frame, p.width, p.height);
	return p;
}

ClipPicture fitPicture(const ClipPicture& p, int width, int height) {
	if (p.width == width && p.height == height)
		return p;
	std::vector<uint8_t> wide(p.pixels.size() * 4);
	for (size_t i = 0; i < p.pixels.size(); i++) {
		const int c = p.pixels[i];
		int shift = 10;
		for (int k = 0; k < 3; k++, shift -= 5) {
			const int five = (c >> shift) & 31;
			wide[i * 4 + k] = (uint8_t)((five << 3) | (five >> 2));
		}
	}
	ScreenFrame f;
	f.pixels = wide.data();
	f.width = p.width;
	f.height = p.height;
	f.pitch = p.width * 4;
	int w, h;
	fit(p.width, p.height, width, height, true, w, h);
	std::vector<uint16_t> in = scaled(f, w, h);
	ClipPicture out;
	out.width = width;
	out.height = height;
	if (w == width && h == height) {
		out.pixels = std::move(in);
		return out;
	}
	out.pixels.assign((size_t)width * height, 0);
	const int left = (width - w) / 2, top = (height - h) / 2;
	for (int y = 0; y < h; y++)
		std::copy_n(in.data() + (size_t)y * w, w, out.pixels.data() + (size_t)(top + y) * width + left);
	return out;
}

// ---- kept ----

void ClipFrames::add(int64_t ms, ClipPicture picture) {
	auto f = std::make_shared<ClipFrame>();
	f->ms = ms;
	f->width = picture.width;
	f->height = picture.height;
	f->whole = frames.empty() || sinceWhole >= kWholeEvery - 1 || picture.width != last.width || picture.height != last.height;
	sinceWhole = f->whole ? 0 : sinceWhole + 1;
	if (f->whole || picture.pixels != last.pixels) {
		std::vector<uint16_t> change;
		const std::vector<uint16_t>* from = &picture.pixels;
		if (!f->whole) {
			change.resize(picture.pixels.size());
			for (size_t i = 0; i < change.size(); i++)
				change[i] = picture.pixels[i] ^ last.pixels[i];
			from = &change;
		}
		const uLong size = (uLong)(from->size() * 2);
		uLongf got = compressBound(size);
		std::vector<uint8_t> packed(got);
		if (compress2(packed.data(), &got, reinterpret_cast<const Bytef*>(from->data()), size, 1) != Z_OK)
			return; // (out of memory: this one is left out)
		f->packed.assign(packed.begin(), packed.begin() + (std::ptrdiff_t)got);
	}
	held += f->packed.size();
	frames.push_back(std::move(f));
	last = std::move(picture);
}

void ClipFrames::forgetBefore(int64_t ms) {
	for (;;) {
		// (the next whole one after the first, if it is old enough itself)
		size_t next = 1;
		while (next < frames.size() && !frames[next]->whole)
			next++;
		if (next >= frames.size() || frames[next]->ms > ms)
			return;
		for (; next > 0; next--) {
			held -= frames.front()->packed.size();
			frames.pop_front();
		}
	}
}

void ClipFrames::clear() {
	frames.clear();
	last = {};
	sinceWhole = 0;
	held = 0;
}

ClipReel ClipFrames::reel(int64_t from, int64_t to) const {
	ClipReel r;
	r.from = from;
	r.to = to;
	size_t start = 0, end = 0;
	for (size_t i = 0; i < frames.size(); i++) {
		if (frames[i]->whole && frames[i]->ms <= from)
			start = i;
		if (frames[i]->ms <= to)
			end = i + 1;
	}
	if (start < end)
		r.frames.assign(frames.begin() + (std::ptrdiff_t)start, frames.begin() + (std::ptrdiff_t)end);
	return r;
}

const ClipFrame* ClipReader::next() {
	while (at < reel.frames.size()) {
		const ClipFrame& f = *reel.frames[at++];
		const size_t count = (size_t)f.width * f.height;
		if (!f.packed.empty()) {
			buffer.resize(count * 2);
			uLongf got = (uLongf)buffer.size();
			if (uncompress(buffer.data(), &got, f.packed.data(), (uLong)f.packed.size()) != Z_OK || got != buffer.size())
				return nullptr;
			if (f.whole) {
				now.width = f.width;
				now.height = f.height;
				now.pixels.resize(count);
				std::memcpy(now.pixels.data(), buffer.data(), buffer.size());
			} else {
				if (now.pixels.size() != count)
					return nullptr;
				for (size_t i = 0; i < count; i++) {
					uint16_t c;
					std::memcpy(&c, buffer.data() + i * 2, 2);
					now.pixels[i] ^= c;
				}
			}
		}
		if (f.ms >= reel.from)
			return &f;
	}
	return nullptr;
}

// ---- the GIF ----

namespace {

struct Stage {
	int width;
	int everyMs;
	int colors;
	bool dither;
};
// (a clip where most of the picture changes all the time, as when the view
// scrolls, is the one that needs the later ones)
const Stage kStages[] = {
	{800, 100, 255, true},
	{640, 100, 255, true},
	{640, 200, 255, true},
	{640, 200, 128, false},
	{480, 200, 255, true},
	{480, 200, 128, false},
	{400, 250, 96, false},
	{320, 333, 64, false},
	{240, 500, 48, false},
};

enum class Outcome { DONE, TOO_LARGE, STOPPED };

} // namespace

ClipGif makeClipGif(const ClipReel& whole, size_t limit, const std::function<bool(float)>& progress) {
	ClipGif result;
	ClipReel reel = whole;
	const size_t stages = std::size(kStages);
	size_t stage = 0;
	// the canvas has the first picture's shape
	int firstW = 0, firstH = 0;
	{
		ClipReader r(reel);
		if (!r.next())
			return result;
		firstW = r.picture().width;
		firstH = r.picture().height;
	}
	float shown = 0;
	auto tell = [&](float f) {
		shown = std::max(shown, f); // (never backwards, whatever has to be done again)
		return progress(std::min(shown, 1.0f));
	};
	while (true) {
		const Stage& s = kStages[stage];
		result.tries++;
		const double scale = std::min(1.0, (double)s.width / std::max(firstW, firstH));
		const int w = std::max(1, (int)std::lround(firstW * scale)), h = std::max(1, (int)std::lround(firstH * scale));
		auto each = [&](const std::function<bool(const ClipPicture&, int64_t)>& f) {
			ClipReader r(reel);
			int64_t due = reel.from;
			while (const ClipFrame* now = r.next()) {
				if (now->ms + 20 < due) // (a little early will do)
					continue;
				due = std::max(due + s.everyMs, now->ms + s.everyMs / 2);
				if (!f(r.picture(), now->ms))
					return;
			}
		};
		// the colors: of forty or so of its pictures
		size_t many = 0;
		for (auto& f : reel.frames)
			many += f->ms >= reel.from;
		GifHistogram seen;
		const size_t step = std::max<size_t>(1, many / 40);
		size_t n = 0;
		bool stopped = false;
		{
			ClipReader r(reel);
			while (r.next()) {
				if (n++ % step)
					continue;
				seen.add(fitPicture(r.picture(), w, h).pixels);
				if (!tell(shown + 0.1f * (1 - shown) * (float)step / (float)many)) {
					stopped = true;
					break;
				}
			}
		}
		if (stopped)
			return result;
		GifEncoder gif(w, h, GifPalette(seen, s.colors, s.dither));
		ClipPicture waiting; // (its length is known when the next comes)
		int64_t waitingSince = 0;
		const int64_t length = std::max<int64_t>(1, reel.to - reel.from);
		int64_t start = -1;
		int told = 0; // hundredths of a second given out
		auto put = [&](int64_t until) {
			const int upTo = (int)((until - start + 5) / 10);
			gif.addFrame(waiting.pixels, std::max(2, upTo - told));
			told = std::max(told + 2, upTo);
		};
		Outcome outcome = Outcome::DONE;
		double done = 0; // how much of the clip had been written
		const float before = shown;
		each([&](const ClipPicture& p, int64_t ms) {
			if (start < 0)
				start = ms;
			else
				put(ms);
			waiting = fitPicture(p, w, h);
			waitingSince = ms;
			done = (double)(ms - reel.from) / (double)length;
			if (gif.size() > limit)
				outcome = Outcome::TOO_LARGE;
			else if (!tell(before + (1 - before) * (float)done * 0.98f))
				outcome = Outcome::STOPPED;
			return outcome == Outcome::DONE;
		});
		if (outcome == Outcome::STOPPED)
			return result;
		if (outcome == Outcome::DONE && !waiting.pixels.empty()) {
			put(std::max(reel.to, waitingSince + 100));
			result.pictures = gif.frames();
			std::vector<uint8_t> bytes = gif.finish();
			if (bytes.size() <= limit) {
				result.bytes = std::move(bytes);
				result.width = w;
				result.height = h;
				result.everyMs = s.everyMs;
				result.seconds = told / 100.0;
				progress(1.0f);
				return result;
			}
			done = 1;
		}
		if (stage + 1 < stages) {
			// on to the next stage that could be small enough, going by how far
			// this one got (the pictures shrink more slowly than their area)
			const double reached = (double)limit / std::max(0.02, done);
			do {
				stage++;
				const Stage& t = kStages[stage];
				const double ratio = std::pow((double)t.width / s.width, 1.6) * s.everyMs / t.everyMs * (s.dither && !t.dither ? 0.7 : 1.0) * 0.7;
				if (reached * ratio <= (double)limit)
					break;
			} while (stage + 1 < stages);
		} else {
			// even the plainest is too long: its end, where the bug most likely is
			result.shortened = true;
			reel.from = reel.to - (int64_t)((double)(reel.to - reel.from) * std::clamp(done * 0.85, 0.05, 0.85));
			while (reel.frames.size() > 1) {
				size_t next = 1;
				while (next < reel.frames.size() && !reel.frames[next]->whole)
					next++;
				if (next >= reel.frames.size() || reel.frames[next]->ms > reel.from)
					break;
				reel.frames.erase(reel.frames.begin(), reel.frames.begin() + (std::ptrdiff_t)next);
			}
			if (result.tries > 20)
				return result; // (never met: a limit of a few bytes)
		}
	}
}

// ---- its text file ----

namespace {

bool sameLetter(char a, char b) {
	return std::tolower((unsigned char)a) == std::tolower((unsigned char)b);
}

// (letters of other alphabets, all above 127 in UTF-8, belong to words too)
bool wordLetter(char c) {
	return std::isalnum((unsigned char)c) || (unsigned char)c >= 128;
}

void replaceAll(std::string& text, const std::string& from, const std::string& to, bool wholeWords) {
	if (from.empty())
		return;
	std::string out;
	for (size_t i = 0; i < text.size();) {
		const bool here = text.size() - i >= from.size() && std::equal(from.begin(), from.end(), text.begin() + (std::ptrdiff_t)i, sameLetter);
		const size_t end = i + from.size();
		// (a folder ends where its name does: /home/ann is not in /home/anna)
		if (here && !(end < text.size() && wordLetter(text[end]) && wordLetter(from.back())) &&
			!(wholeWords && i > 0 && wordLetter(text[i - 1]) && wordLetter(from.front()))) {
			out += to;
			i = end;
		} else
			out += text[i++];
	}
	text = std::move(out);
}

std::string withoutAddresses(const std::string& text) {
	auto part = [](char c) { return wordLetter(c) || c == '.' || c == '-' || c == '_' || c == '+' || c == '%'; };
	std::string out;
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] != '@') {
			out += text[i];
			continue;
		}
		size_t from = out.size(), to = i + 1;
		while (from > 0 && part(out[from - 1]))
			from--;
		while (to < text.size() && part(text[to]))
			to++;
		const std::string host = text.substr(i + 1, to - i - 1);
		const size_t dot = host.find('.');
		if (from == out.size() || dot == std::string::npos || dot == 0 || dot + 2 > host.size() || !wordLetter(host[dot + 1])) {
			out += '@';
			continue;
		}
		out.resize(from);
		out += "(address)";
		i = to - 1;
	}
	return out;
}

} // namespace

std::string withoutPrivateThings(std::string text, const std::vector<std::string>& homes, const std::vector<std::string>& names) {
	text = withoutAddresses(text);
	for (std::string home : homes) {
		while (home.size() > 1 && (home.back() == '/' || home.back() == '\\'))
			home.pop_back();
		if (home.size() < 4)
			continue; // ("/", "C:\": not anybody's)
		// (as Windows writes it, with the slashes the other way, and doubled)
		std::string forward = home, doubled;
		std::replace(forward.begin(), forward.end(), '\\', '/');
		for (char c : home)
			doubled += c == '\\' ? std::string("\\\\") : std::string(1, c);
		for (auto& h : {home, forward, doubled})
			replaceAll(text, h, "~", false);
	}
	for (auto& name : names)
		if (name.size() >= 2)
			replaceAll(text, name, "(user)", true);
	return text;
}

std::string lastLines(const std::string& text, size_t count) {
	size_t at = text.size();
	if (at > 0 && text[at - 1] == '\n')
		at--;
	while (at > 0) {
		if (text[at - 1] == '\n' && --count == 0)
			break;
		at--;
	}
	return text.substr(at);
}
