#pragma once

#include <functional>
#include <string>
#include <vector>

// Soft wrapping for a text box (the Owner's Kit's Notes): the text as the
// writer has it (`value`) and as it is shown, laid out to a width. Kept apart
// from ImGui so it can be tested.
namespace TextWrap {

// what a byte of the shown text is
enum : char {
	WRITTEN = 0, // the writer's own
	SPACE_BREAK = 1, // a space of theirs, shown as a line break
	WORD_BREAK = 2, // a line break of ours inside a word too wide for a line
};

struct Layout {
	std::string shown;
	std::vector<char> kind; // one per byte of `shown`
};

// width of value[begin, end) on screen
using Measure = std::function<float(const char* begin, const char* end)>;

// `value` laid out at `width`: a line breaks at its last space; a line with
// no space to break at breaks inside the word, between two letters (never
// inside a UTF-8 character). A line break of the writer's is kept.
Layout Wrap(const std::string& value, float width, const Measure& measure);

// the writer's text from a shown one
std::string Unwrap(const std::string& shown, const std::vector<char>& kind);

// a place in the shown text as a place in the writer's text, and back (a
// place just after one of our word breaks goes after it, to the next line)
size_t ShownToValue(const std::vector<char>& kind, size_t pos);
size_t ValueToShown(const std::vector<char>& kind, size_t pos);

// After an edit of the shown text (`was` → `now`): the kinds of `now`'s
// bytes. The bytes before and after the part that changed keep theirs; what
// was typed or pasted is the writer's own.
std::vector<char> KindsAfterEdit(const std::string& was, const std::vector<char>& wasKind, const std::string& now);

// whether the edit `was` → `now` took out only our own word breaks (the
// writer pressed Backspace or Delete at one, meaning the letter beside it)
bool RemovedOnlyWordBreaks(const std::string& was, const std::vector<char>& wasKind, const std::string& now);

// the length of the UTF-8 character that ends just before `pos`, and the
// one that starts at it
size_t CharBefore(const std::string& s, size_t pos);
size_t CharAt(const std::string& s, size_t pos);

} // namespace TextWrap
