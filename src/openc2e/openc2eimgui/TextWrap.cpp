#include "TextWrap.h"

namespace TextWrap {

namespace {
bool continuation(char c) {
	return ((unsigned char)c & 0xC0) == 0x80;
}

// how many bytes at the start and end of `was` and `now` are the same
void sameEnds(const std::string& was, const std::string& now, size_t& p, size_t& q) {
	p = 0;
	while (p < was.size() && p < now.size() && was[p] == now[p])
		p++;
	q = 0;
	while (q < was.size() - p && q < now.size() - p && was[was.size() - 1 - q] == now[now.size() - 1 - q])
		q++;
}
} // namespace

size_t CharAt(const std::string& s, size_t pos) {
	if (pos >= s.size())
		return 0;
	size_t n = 1;
	while (pos + n < s.size() && continuation(s[pos + n]))
		n++;
	return n;
}

size_t CharBefore(const std::string& s, size_t pos) {
	if (pos == 0 || pos > s.size())
		return 0;
	size_t n = 1;
	while (n < pos && continuation(s[pos - n]))
		n++;
	return n;
}

Layout Wrap(const std::string& value, float width, const Measure& measure) {
	Layout out;
	out.shown.reserve(value.size() + value.size() / 8);
	out.kind.reserve(out.shown.capacity());
	const std::string::size_type none = std::string::npos;
	size_t lineStart = 0, lastSpace = none, lastSpaceOut = 0;
	for (size_t i = 0; i < value.size();) {
		const size_t len = CharAt(value, i);
		const char c = value[i];
		out.shown.append(value, i, len);
		out.kind.insert(out.kind.end(), len, WRITTEN);
		if (c == '\n') {
			lineStart = i + 1, lastSpace = none;
			i += len;
			continue;
		}
		if (c == ' ')
			lastSpace = i, lastSpaceOut = out.shown.size() - 1;
		// past the width: break at the line's last space, or else before
		// this letter (a line keeps at least one)
		while (lineStart < i && measure(value.data() + lineStart, value.data() + i + len) > width) {
			if (lastSpace != none) {
				out.shown[lastSpaceOut] = '\n';
				out.kind[lastSpaceOut] = SPACE_BREAK;
				lineStart = lastSpace + 1, lastSpace = none;
			} else {
				out.shown.insert(out.shown.size() - len, 1, '\n');
				out.kind.insert(out.kind.end() - len, WORD_BREAK);
				lineStart = i;
			}
		}
		i += len;
	}
	return out;
}

std::string Unwrap(const std::string& shown, const std::vector<char>& kind) {
	std::string value;
	value.reserve(shown.size());
	for (size_t i = 0; i < shown.size(); i++) {
		const char k = i < kind.size() ? kind[i] : WRITTEN;
		if (k == WORD_BREAK)
			continue;
		value += k == SPACE_BREAK ? ' ' : shown[i];
	}
	return value;
}

size_t ShownToValue(const std::vector<char>& kind, size_t pos) {
	size_t v = 0;
	for (size_t i = 0; i < pos && i < kind.size(); i++)
		if (kind[i] != WORD_BREAK)
			v++;
	return v;
}

size_t ValueToShown(const std::vector<char>& kind, size_t pos) {
	size_t v = 0;
	for (size_t i = 0; i < kind.size(); i++) {
		if (kind[i] == WORD_BREAK)
			continue;
		if (v == pos)
			return i;
		v++;
	}
	return kind.size();
}

std::vector<char> KindsAfterEdit(const std::string& was, const std::vector<char>& wasKind, const std::string& now) {
	size_t p, q;
	sameEnds(was, now, p, q);
	std::vector<char> kind(now.size(), WRITTEN);
	for (size_t k = 0; k < p && k < wasKind.size(); k++)
		kind[k] = wasKind[k];
	for (size_t k = 0; k < q; k++)
		if (was.size() - 1 - k < wasKind.size())
			kind[now.size() - 1 - k] = wasKind[was.size() - 1 - k];
	return kind;
}

bool RemovedOnlyWordBreaks(const std::string& was, const std::vector<char>& wasKind, const std::string& now) {
	if (now.size() >= was.size())
		return false;
	size_t p, q;
	sameEnds(was, now, p, q);
	if (p + q != now.size())
		return false; // something was typed in as well
	for (size_t k = p; k < was.size() - q; k++)
		if (k >= wasKind.size() || wasKind[k] != WORD_BREAK)
			return false;
	return true;
}

} // namespace TextWrap
