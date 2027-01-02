// A language's texts and how a shown text is found among them (UiLanguage.h)

#include "PixelText.h"
#include "UiLanguage.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <deque>

namespace UiLanguage {

namespace {

bool isLetter(char c) {
	return std::isalpha((unsigned char)c) || (unsigned char)c >= 0x80;
}

int lettersIn(std::string_view s) {
	int n = 0;
	for (size_t i = 0; i < s.size(); i++)
		if (s[i] == '\xe2' && i + 2 < s.size() && s[i + 1] == '\x80')
			i += 2; // (dashes, curly quotes, and dots are no letters)
		else
			n += isLetter(s[i]);
	return n;
}

bool isSpace(char c) {
	return c == ' ' || c == '\n' || c == '\t' || c == '\r';
}

// "Norn 1152": the name of a creature that was given none, "Norn h": a breed's slot
// or "6SVE", a moniker
bool isUnnamed(std::string_view s) {
	if (s.size() == 4 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }))
		return true;
	size_t at = s.find(' ');
	if (at == std::string_view::npos || at + 1 == s.size() || at + 9 < s.size())
		return false;
	const std::string_view which = s.substr(at + 1);
	if (std::any_of(which.begin(), which.end(), [](char c) { return c < '0' || c > '9'; }) && !(which.size() <= 2 && std::all_of(which.begin(), which.end(), [](char c) { return c >= 'a' && c <= 'z'; })))
		return false;
	const std::string_view kind = s.substr(0, at);
	return kind == "Norn" || kind == "Grendel" || kind == "Ettin" || kind == "Creature";
}

bool isNumber(std::string_view s) {
	bool digit = false;
	for (char c : s) {
		if (c >= '0' && c <= '9')
			digit = true;
		else if (!std::strchr("+-.,:%/ ", c))
			return false;
	}
	return digit;
}

// "25°C": a temperature, the same in every language
bool isDegrees(std::string_view s) {
	if (s.size() > 1 && (s.back() == 'C' || s.back() == 'F'))
		s.remove_suffix(1);
	return s.ends_with("\xc2\xb0") && isNumber(s.substr(0, s.size() - 2));
}

// a piece of a text: letters, or a place to fill in
struct Part {
	std::string text;
	int slot = 0; // 1, 2...; 0 for letters
	char kind = 0; // '=', '#', or 0
	std::vector<std::string> forms; // plural forms ({1?a|b})
};

// "{1#} eggs" taken apart; false if a brace is out of place
bool parse(std::string_view s, std::vector<Part>& out) {
	Part lit;
	auto flush = [&] {
		if (!lit.text.empty())
			out.push_back(lit);
		lit = Part();
	};
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '}' || s[i] == '{') {
			if (i + 1 < s.size() && s[i + 1] == s[i]) { // "{{" is a brace
				lit.text += s[i++];
				continue;
			}
			if (s[i] == '}')
				return false;
			size_t end = s.find('}', i);
			if (end == std::string_view::npos || end == i + 1)
				return false;
			std::string_view in = s.substr(i + 1, end - i - 1);
			Part p;
			size_t k = 0;
			while (k < in.size() && in[k] >= '0' && in[k] <= '9')
				p.slot = p.slot * 10 + (in[k++] - '0');
			if (p.slot < 1 || p.slot > 40)
				return false;
			if (k < in.size() && in[k] == '?') {
				std::string form;
				for (char c : in.substr(k + 1))
					if (c == '|')
						p.forms.push_back(form), form.clear();
					else
						form += c;
				p.forms.push_back(form);
			} else if (k + 1 == in.size() && (in[k] == '=' || in[k] == '#'))
				p.kind = in[k];
			else if (k != in.size())
				return false;
			flush();
			out.push_back(p);
			i = end;
		} else
			lit.text += s[i];
	}
	flush();
	return true;
}

struct Template {
	std::vector<Part> from, to;
	int letters = 0; // in its fixed words
	int free = 0; // places that take any text
	std::string longest; // the longest of them
};

struct Hash {
	using is_transparent = void;
	size_t operator()(std::string_view s) const { return std::hash<std::string_view>()(s); }
};
template <class V>
using TextMap = std::unordered_map<std::string, V, Hash, std::equal_to<>>;

} // namespace

struct Catalogue::Impl {
	std::string rule = "one-other";
	TextMap<std::string> exact;
	std::map<std::string, TextMap<std::string>, std::less<>> byWindow;
	std::deque<Template> templates;
	TextMap<std::string> game; // (addFromGame)
	TextMap<char> names; // (addName)

	using Memo = std::unordered_map<std::string, Found>;

	// what each place holds, the shortest that fits first (skip: how many
	// ways that fit to pass over)
	static bool match(const Template& t, size_t part, std::string_view s, std::vector<std::string_view>& got, int& tries, int& skip) {
		if (++tries > 4000)
			return false;
		if (part == t.from.size())
			return s.empty() && skip-- == 0;
		const Part& p = t.from[part];
		if (!p.slot)
			return s.substr(0, p.text.size()) == p.text && match(t, part + 1, s.substr(p.text.size()), got, tries, skip);
		auto fits = [&](std::string_view v) {
			if (p.kind == '#')
				return isNumber(v);
			return true;
		};
		if (part + 1 == t.from.size()) {
			if (!fits(s))
				return false;
			got[part] = s;
			return skip-- == 0;
		}
		const std::string& next = t.from[part + 1].text; // (two places never touch)
		for (size_t at = s.find(next); at != std::string_view::npos; at = s.find(next, at + 1)) {
			if (!fits(s.substr(0, at)))
				continue;
			got[part] = s.substr(0, at);
			if (match(t, part + 1, s.substr(at), got, tries, skip))
				return true;
		}
		return false;
	}

	std::string fill(const Template& t, const std::vector<std::string_view>& got, std::string_view window, Memo& memo, int depth, int& known) const {
		std::map<int, std::string> by;
		std::map<int, std::string_view> raw;
		for (size_t i = 0; i < t.from.size(); i++) {
			const Part& p = t.from[i];
			if (!p.slot)
				continue;
			raw[p.slot] = got[i];
			auto name = names.find(got[i]);
			if (p.kind || got[i].empty() || (name != names.end() && name->second)) {
				by[p.slot] = std::string(got[i]);
				known += lettersIn(got[i]);
			} else {
				Found f = search(got[i], window, memo, depth + 1);
				// (a word in quotation marks that is not the program's: one a
				// creature or the player made up, and it stays)
				const bool quoted = i && i + 1 < t.from.size() && t.from[i - 1].text.ends_with('"') && (t.from[i + 1].text.starts_with('"') || t.from[i + 1].text.starts_with(",\"")) && got[i].find('"') == got[i].npos;
				if (quoted && f.known < lettersIn(got[i]))
					f.text = std::string(got[i]), f.known = lettersIn(got[i]);
				by[p.slot] = f.text;
				known += f.known;
			}
		}
		std::string out;
		for (const Part& p : t.to) {
			if (!p.slot)
				out += p.text;
			else if (!p.forms.empty()) {
				std::string digits;
				for (char c : raw[p.slot])
					if (c >= '0' && c <= '9')
						digits += c;
					else if (c == '.' || c == ',')
						break;
				const int form = pluralForm(rule, digits.empty() ? 0 : std::strtoll(digits.substr(0, 15).c_str(), nullptr, 10));
				out += p.forms[std::min((size_t)form, p.forms.size() - 1)];
			} else
				out += by[p.slot];
		}
		return out;
	}

	const std::string* exactly(std::string_view s, std::string_view window) const {
		if (!byWindow.empty() && !window.empty())
			if (auto w = byWindow.find(window); w != byWindow.end())
				if (auto it = w->second.find(s); it != w->second.end())
					return &it->second;
		auto it = exact.find(s);
		return it == exact.end() ? nullptr : &it->second;
	}

	Found search(std::string_view whole, std::string_view window, Memo& memo, int depth) const {
		// the spaces around it stay as they are
		size_t a = 0, b = whole.size();
		while (a < b && isSpace(whole[a]))
			a++;
		while (b > a && isSpace(whole[b - 1]))
			b--;
		const std::string_view s = whole.substr(a, b - a);
		Found best;
		best.letters = lettersIn(s);
		best.text = std::string(whole);
		if (best.letters < 2) { // (a figure, a sign, a letter)
			best.known = best.letters;
			return best;
		}
		auto around = [&](const std::string& t) { return std::string(whole.substr(0, a)) + t + std::string(whole.substr(b)); };
		if (const std::string* e = exactly(s, window)) {
			best.known = best.letters;
			best.text = around(*e);
			return best;
		}
		if (names.find(s) != names.end() || isUnnamed(s) || isDegrees(s)) {
			best.known = best.letters;
			return best;
		}
		const std::string key(s);
		if (auto it = memo.find(key); it != memo.end()) {
			best.known = it->second.known;
			best.text = around(it->second.text);
			return best;
		}
		Found core = best;
		core.text = key;
		memo[key] = core; // (while it is looked for: no going round in circles)
		if (depth < 8) {
			templated(s, window, memo, depth, core, false);
			if (auto g = game.find(s); g != game.end() && core.known < core.letters)
				core.known = core.letters, core.text = g->second;
			if (core.known < core.letters)
				bySentences(s, window, memo, depth, core);
			if (core.known < core.letters)
				byPieces(s, "; ", window, memo, depth, core);
			if (core.known < core.letters)
				templated(s, window, memo, depth, core, true);
			for (const char* sep : {"   |   ", " ... ", " \xe2\x80\x94 ", "\xe2\x80\x94", ", and ", ", ", " and ", "/", " + ", "+", ": ", " ("})
				if (core.known < core.letters)
					byPieces(s, sep, window, memo, depth, core);
			if (core.known < core.letters)
				byEnds(s, window, memo, depth, core);
			if (core.known < core.letters)
				byCase(s, window, core);
		}
		memo[key] = core;
		best.known = core.known;
		best.text = around(core.text);
		return best;
	}

	static bool acrossSentences(std::string_view s) {
		for (size_t i = 0; i + 2 < s.size(); i++)
			if (s[i + 1] == ' ' && (s[i] == ';' || (std::strchr(".!?", s[i]) && std::isupper((unsigned char)s[i + 2]))))
				return true;
		return false;
	}

	// across: a place may hold the end of one sentence and the start of the next
	// (tried only when the sentences by themselves are not known)
	void templated(std::string_view s, std::string_view window, Memo& memo, int depth, Found& best, bool across) const {
		std::vector<std::string_view> got;
		for (const Template& t : templates) { // (the most words first)
			if (s.find(t.longest) == std::string_view::npos)
				continue;
			if (!t.from.front().slot && s.substr(0, t.from.front().text.size()) != t.from.front().text)
				continue;
			if (!t.from.back().slot && (s.size() < t.from.back().text.size() || s.substr(s.size() - t.from.back().text.size()) != t.from.back().text))
				continue;
			// ("pick up nature: done 3 times" is "pick up" and "nature", not
			// "pick" and "up nature": the next way, until one is known)
			for (int way = 0; way < (t.free > 1 ? 4 : 1); way++) {
				got.assign(t.from.size(), {});
				int tries = 0, skip = way;
				if (!match(t, 0, s, got, tries, skip))
					break;
				if (!across && std::any_of(got.begin(), got.end(), [](std::string_view g) { return acrossSentences(g); }))
					continue;
				// (a small word between two places, "{1} the {2}", holds them
				// together only within one part of a sentence; so does one after
				// a place, "{1} more", which is not said of a whole list)
				if (t.letters < 6 && (t.free > 1 || (t.from.front().slot && t.free == 1)) && (t.from.back().slot || t.from.back().text.back() != '.') && std::any_of(got.begin(), got.end(), [](std::string_view g) { return g.find(", ") != g.npos || g.find(": ") != g.npos || g.find("; ") != g.npos; }))
					continue;
				int known = t.letters;
				std::string text = fill(t, got, window, memo, depth, known);
				known = std::min(known, best.letters);
				// (a few joining words, "{1} to {2}", put nothing right in a
				// sentence that is not known)
				if (known < best.letters && t.letters < 12)
					continue;
				if (known > best.known) {
					best.known = known;
					best.text = text;
					if (known == best.letters)
						return;
				}
			}
		}
	}

	// at its line breaks and the ends of its sentences: as many together as
	// are known together, then the next
	void bySentences(std::string_view s, std::string_view window, Memo& memo, int depth, Found& best) const {
		std::vector<size_t> starts{0};
		for (size_t i = 1; i < s.size(); i++) {
			if (s[i - 1] == '\n' && s[i] != '\n')
				starts.push_back(i);
			else if (s[i - 1] == ' ' && i >= 2 && std::strchr(".!?", s[i - 2]))
				starts.push_back(i);
			else if (s[i - 1] == ' ' && i >= 3 && s[i - 2] == ')' && std::strchr(".!?", s[i - 3]))
				starts.push_back(i);
		}
		if (starts.size() < 2 || starts.size() > 60)
			return;
		starts.push_back(s.size());
		std::string text;
		int known = 0;
		for (size_t i = 0; i + 1 < starts.size();) {
			size_t used = 1;
			Found f;
			for (size_t n = std::min<size_t>(starts.size() - 1 - i, 8); n >= 1; n--) {
				if (n == starts.size() - 1)
					continue; // (the whole of it)
				std::string_view piece = s.substr(starts[i], starts[i + n] - starts[i]);
				if (n > 1) {
					// (several together only as one known text)
					size_t e = piece.size();
					while (e && isSpace(piece[e - 1]))
						e--;
					Found whole;
					whole.letters = lettersIn(piece);
					if (const std::string* x = exactly(piece.substr(0, e), window))
						whole.known = whole.letters, whole.text = *x;
					else
						templated(piece.substr(0, e), window, memo, depth + 1, whole, false);
					if (whole.known < whole.letters)
						continue;
					f = whole;
					f.text += std::string(piece.substr(e));
				} else
					f = search(piece, window, memo, depth + 1);
				used = n;
				break;
			}
			text += f.text;
			known += f.known;
			i += used;
		}
		if (known > best.known)
			best.known = known, best.text = text;
	}

	// a list, a heading and what follows it: only when every part is known
	// (half a sentence is no sentence), but for ": " and "; "
	// a word that joins two others: none between Chinese and Japanese ones, and
	// the Arabic "and" is written on to the word after it
	static bool wideLetter(char32_t c) { return (c >= 0x2E80 && c < 0xA000) || (c >= 0xFF01 && c < 0xFFE7); }
	static bool blankBefore(const std::string& word) {
		const char32_t c = word.empty() ? 0 : PixelText::decode(word).front();
		return !wideLetter(c) && (c >= 0x80 ? c != 0x060C : std::isalpha((int)c) != 0); // (but none before a comma)
	}
	static bool blankAfter(const std::string& word) {
		const char32_t c = word.empty() ? 0 : PixelText::decode(word).back();
		return !wideLetter(c) && c != 0x0648;
	}

	void byPieces(std::string_view s, std::string_view sep, std::string_view window, Memo& memo, int depth, Found& best) const {
		if (s.find(sep) == std::string_view::npos)
			return;
		const bool loose = sep == ": " || sep == " (";
		std::string text;
		int known = 0;
		for (size_t at = 0;;) {
			size_t next = s.find(sep, at);
			std::string_view piece = s.substr(at, next == std::string_view::npos ? std::string_view::npos : next - at);
			Found f = search(piece, window, memo, depth + 1);
			if (f.known < f.letters && !loose)
				return;
			text += f.text;
			known += f.known;
			if (next == std::string_view::npos)
				break;
			// (" and " by "and", ", and " by ", and": with a comma or without)
			// (", and 9 more": a text of its own, "and {1} more", with the
			// comma this language has there)
			if (sep == ", and ") {
				const std::string_view rest = s.substr(next + 2);
				const std::string* joint = exactly(", and", window);
				if (joint && !joint->empty() && rest.find(", ") == std::string_view::npos)
					if (Found last = search(rest, window, memo, depth + 1); last.known >= last.letters && !last.text.empty()) {
						const std::u32string j = PixelText::decode(*joint), l = PixelText::decode(last.text);
						const bool comma = j[0] == ',' || j[0] == 0x060C || j[0] == 0x3001 || j[0] == 0xFF0C;
						text += comma ? PixelText::encode(j.substr(0, 1)) : wideLetter(l[0]) ? "\uFF0C" : "";
						text += (wideLetter(l[0]) ? "" : " ") + last.text;
						known += last.known;
						break;
					}
			}
			const std::string_view word = lettersIn(sep) ? sep.substr(sep[0] == ' ', sep.size() - 1 - (sep[0] == ' ')) : std::string_view();
			if (const std::string* w = word.empty() ? nullptr : exactly(word, window))
				text += (blankBefore(*w) ? " " : "") + *w + (blankAfter(*w) ? " " : ""), known += lettersIn(sep);
			else
				text += sep;
			at = next + sep.size();
		}
		known = std::min(known, best.letters);
		if (known > best.known)
			best.known = known, best.text = text;
	}

	// "Name:" by "Name", "(asleep)" by "asleep"
	void byEnds(std::string_view s, std::string_view window, Memo& memo, int depth, Found& best) const {
		size_t a = 0, b = s.size();
		while (a < b && std::strchr("(\"'[*-<>0123456789 .", s[a]))
			a++;
		while (b > a && std::strchr(")\"']*:;,.!? 0123456789%-<>", s[b - 1]))
			b--;
		if (a == 0 && b == s.size())
			return;
		// (a full stop of the text's own is tried first: search() has been
		// through here without it)
		Found f = search(s.substr(a, b - a), window, memo, depth + 1);
		if (f.known > best.known)
			best.known = f.known, best.text = std::string(s.substr(0, a)) + f.text + std::string(s.substr(b));
	}

	// "Norn" by "norn", and the other way round
	void byCase(std::string_view s, std::string_view window, Found& best) const {
		if (s.empty() || !std::isalpha((unsigned char)s[0]))
			return;
		std::string t(s);
		const bool upper = std::isupper((unsigned char)t[0]);
		if (!upper) // (the translation of a heading, in the middle of a sentence, would be wrong)
			return;
		t[0] = (char)std::tolower((unsigned char)t[0]);
		if (const std::string* e = exactly(t, window); e && !e->empty()) {
			best.known = best.letters;
			best.text = *e;
			unsigned char c = (unsigned char)best.text[0];
			if (c < 0x80)
				best.text[0] = (char)std::toupper(c);
			else if (best.text.size() > 1 && c == 0xC3 && (unsigned char)best.text[1] >= 0xA0 && (unsigned char)best.text[1] != 0xB7)
				best.text[1] = (char)((unsigned char)best.text[1] - 0x20); // (accented Latin letters)
		}
	}
};

Catalogue::Catalogue()
	: m(std::make_unique<Impl>()) {}
Catalogue::~Catalogue() = default;

int Catalogue::pluralForm(const std::string& rule, long long n) {
	const long long d = n % 10, h = n % 100;
	if (rule == "none") // Japanese, Korean, Chinese, Thai, Vietnamese, Indonesian, Turkish after a number
		return 0;
	if (rule == "zero-one-other") // French, Portuguese (Brazil): 0 and 1 alike
		return n > 1;
	if (rule == "east-slavic") // Russian, Ukrainian
		return d == 1 && h != 11 ? 0 : d >= 2 && d <= 4 && (h < 12 || h > 14) ? 1 : 2;
	if (rule == "polish")
		return n == 1 ? 0 : d >= 2 && d <= 4 && (h < 12 || h > 14) ? 1 : 2;
	if (rule == "czech")
		return n == 1 ? 0 : n >= 2 && n <= 4 ? 1 : 2;
	if (rule == "hebrew")
		return n == 1 ? 0 : n == 2 ? 1 : 2;
	if (rule == "arabic")
		return n == 0 ? 0 : n == 1 ? 1 : n == 2 ? 2 : h >= 3 && h <= 10 ? 3 : h >= 11 ? 4 : 5;
	return n != 1; // one-other: German, Dutch, Swedish, Greek...
}

bool Catalogue::load(std::string_view file, std::vector<std::string>* errors) {
	size_t line = 0, bad = 0;
	auto wrong = [&](const std::string& what) {
		bad++;
		if (errors)
			errors->push_back("line " + std::to_string(line) + ": " + what);
	};
	auto unescape = [&](std::string_view s) {
		std::string out;
		for (size_t i = 0; i < s.size(); i++)
			if (s[i] == '\\' && i + 1 < s.size())
				i++, out += s[i] == 'n' ? '\n' : s[i];
			else
				out += s[i];
		return out;
	};
	std::string english, window;
	bool waiting = false;
	size_t waitingLine = 0;
	auto add = [&](const std::string& from, const std::string& to) {
		std::vector<Part> f, t;
		if (!parse(from, f))
			return wrong("the English has a brace out of place");
		if (!parse(to, t))
			return wrong("the translation has a brace out of place");
		std::map<int, char> slots;
		for (size_t i = 0; i < f.size(); i++)
			if (f[i].slot) {
				if (slots.count(f[i].slot) || !f[i].forms.empty())
					return wrong("{" + std::to_string(f[i].slot) + "} twice in the English");
				if (i && f[i - 1].slot)
					return wrong("two places with nothing between them in the English");
				slots[f[i].slot] = f[i].kind;
			}
		for (auto& p : t)
			if (p.slot && !slots.count(p.slot))
				return wrong("{" + std::to_string(p.slot) + "} is not in the English");
		m_size++;
		if (slots.empty()) {
			std::string a, b;
			for (auto& p : f)
				a += p.text;
			for (auto& p : t)
				b += p.text;
			auto& where = window.empty() ? m->exact : m->byWindow[window];
			if (!where.emplace(a, b).second)
				wrong("a text that is there already");
			return;
		}
		Template x;
		x.from = f, x.to = t;
		for (auto& p : f)
			if (p.slot)
				x.free += !p.kind;
			else {
				x.letters += lettersIn(p.text);
				if (p.text.size() > x.longest.size())
					x.longest = p.text;
			}
		if (x.letters < 1)
			return wrong("nothing but places in the English");
		m->templates.push_back(std::move(x));
	};
	for (size_t at = 0; at < file.size();) {
		size_t nl = file.find('\n', at);
		std::string_view l = file.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
		at = nl == std::string_view::npos ? file.size() : nl + 1;
		line++;
		if (!l.empty() && l.back() == '\r')
			l.remove_suffix(1);
		if (l.empty() || l[0] == '#')
			continue;
		if (l[0] == '\t') {
			if (!waiting) {
				wrong("a translation with no English above it");
				continue;
			}
			waiting = false;
			const std::string to = unescape(l.substr(1));
			if (to.empty())
				continue; // (not done yet)
			if (to == "=") { // (the places without their kinds)
				std::string same;
				std::vector<Part> f;
				if (parse(english, f))
					for (auto& p : f)
						if (p.slot)
							same += "{" + std::to_string(p.slot) + "}";
						else
							for (char c : p.text)
								same += c == '{' ? "{{" : c == '}' ? "}}" : std::string(1, c);
				add(english, same);
			} else
				add(english, to);
			continue;
		}
		if (waiting) {
			wrong("no translation (line " + std::to_string(waitingLine) + ")");
			waiting = false;
		}
		if (l[0] == '@') {
			size_t s = l.find_first_not_of(' ', 1);
			window = s == std::string_view::npos ? std::string() : std::string(l.substr(s));
			continue;
		}
		if (m_size == 0 && l.substr(0, 6) == "name: ") {
			m_name = std::string(l.substr(6));
			continue;
		}
		if (m_size == 0 && l.substr(0, 11) == "direction: ") // (UiLanguage.cpp reads it)
			continue;
		if (m_size == 0 && l.substr(0, 9) == "plurals: ") {
			m->rule = std::string(l.substr(9));
			continue;
		}
		english = unescape(l);
		waiting = true;
		waitingLine = line;
	}
	if (waiting)
		wrong("no translation (line " + std::to_string(waitingLine) + ")");
	// (the most letters first; of as many, the one with more signs between its
	// places: "the scent of {1} ({2=})" before "the scent of {1}")
	auto signs = [](const Template& t) {
		size_t n = 0;
		for (const Part& p : t.from)
			n += p.text.size();
		return n;
	};
	std::stable_sort(m->templates.begin(), m->templates.end(), [&](const Template& a, const Template& b) {
		return a.letters != b.letters ? a.letters > b.letters : signs(a) > signs(b);
	});
	return bad == 0;
}

void Catalogue::addFromGame(const std::string& english, const std::string& translation) {
	m->game.emplace(english, translation);
}

void Catalogue::addName(const std::string& name, bool first) {
	m->names[name] |= first ? 1 : 0;
}

Catalogue::Found Catalogue::find(std::string_view english, std::string_view window) const {
	Impl::Memo memo;
	return m->search(english, window, memo, 0);
}

} // namespace UiLanguage
