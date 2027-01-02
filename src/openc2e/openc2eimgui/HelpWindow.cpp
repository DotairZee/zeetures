// The Help window (openc2e addition, owner 2026-11-11): how to play here and
// what this version adds to the game. In depth, with a topic for each kit,
// since 2026-11-22 (owner: "really get in-depth on topics like this and lots
// of other stuff, including each kit"). Our own text, in
// data/help/help-topics.md (built into the program):
//
//   # A group of topics, as the list on the left shows it
//   ## A topic
//   ### A heading in it
//   - a bullet
//   1. a numbered step
//   @show Look > Head     (below a step of the Breed Builder's tutorial: what
//                         it has the player press; BreedBuilderTutorial.cpp)
//   any other line: a paragraph
//   **words** in gold; [[A topic]] or [[A topic|words]] links to it
//
// Player-visible: British spelling.
//
// In another language each text (a title, a paragraph) is looked up in
// data/help/help-CODE.txt, whose form is that of the program's own languages
// (UiLanguage.h), without {places}; what it lacks is shown in English. A
// link names its topic in English there too: [[The hand|der Hand]], or
// [[The hand]] for the topic's own title. Topics are asked for by their
// English titles everywhere (OpenHelpTopic("Health Kit")).

#include "HelpWindow.h"
#include "creatures/Experiments.h"
#include "Engine.h"
#include "ImGuiUtils.h"
#include "PixelText.h"
#include "UiFont.h"
#include "UiLanguage.h"

#include "EmbeddedFiles.h"
#include "common/Ascii.h"
#include "common/devenv.h"

#include <algorithm>
#include <cctype>
#include <fmt/core.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <map>
#include <string>
#include <vector>

namespace Openc2eImgui {

namespace {

// a run of text in one style
struct Run {
	std::string text;
	bool strong = false;
	int link = -1; // a topic
};
struct Line {
	enum Kind { paragraph, bullet, step, heading } kind = paragraph;
	std::string number; // (a step's, "1.")
	std::vector<Run> runs;
	std::string show; // (what the step has the player press: HelpWindow.h)
};
struct Topic {
	std::string title; // in English: what it is asked for by
	std::string group;
	std::vector<Line> lines;
	std::string plain; // its whole text, lower case, for the search
	std::string shownTitle, shownGroup; // in the player's language
	// "@hidden-until cryolab" under its title: not shown (in the list, the
	// search, links, or the arrows) until the Cryolab is unlocked in the
	// world open (Experiments.h)
	std::string hiddenUntil;
};

std::vector<Topic> s_topics;

bool hidden(const Topic& t) {
	return t.hiddenUntil == "cryolab" && !(engine.version == 2 && Experiments::unlocked());
}

int findTopic(const std::string& title) {
	for (size_t i = 0; i < s_topics.size(); i++)
		if (s_topics[i].title == title)
			return (int)i;
	return -1;
}

std::vector<Run> runsOf(const std::string& line) {
	std::vector<Run> out;
	bool strong = false;
	std::string text;
	auto flush = [&] {
		if (!text.empty())
			out.push_back({text, strong, -1});
		text.clear();
	};
	for (size_t k = 0; k < line.size();) {
		if (line.compare(k, 2, "**") == 0) {
			flush();
			strong = !strong;
			k += 2;
		} else if (line.compare(k, 2, "[[") == 0) {
			size_t end = line.find("]]", k);
			if (end == std::string::npos) {
				text += line.substr(k);
				break;
			}
			flush();
			std::string to = line.substr(k + 2, end - k - 2), shown;
			if (size_t bar = to.find('|'); bar != std::string::npos) {
				shown = to.substr(bar + 1);
				to = to.substr(0, bar);
			}
			int topic = findTopic(to);
			if (shown.empty())
				shown = topic < 0 ? to : s_topics[topic].shownTitle;
			if (topic < 0)
				fmt::print(stderr, "Help: no topic called {}\n", to);
			out.push_back({shown, strong, topic});
			k = end + 2;
		} else
			text += line[k++];
	}
	flush();
	return out;
}

// the Help's texts in the language, by their English
std::map<std::string, std::string> translations(const std::string& code) {
	std::map<std::string, std::string> out;
	const auto bytes = EmbeddedFile("help-" + code + ".txt");
	const std::string text(bytes.begin(), bytes.end());
	UiFontNeed(text);
	auto plain = [](const std::string& s) { // (a line that starts with "#" or "@" has a "\\" before it, and a "\\" is doubled)
		std::string p;
		for (size_t i = 0; i < s.size(); i++)
			p += s[i] == '\\' && i + 1 < s.size() ? s[++i] : s[i];
		return p;
	};
	std::string english;
	for (size_t at = 0; at < text.size();) {
		const size_t nl = std::min(text.find('\n', at), text.size());
		std::string line = text.substr(at, nl - at);
		at = nl + 1;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.empty() || line[0] == '#')
			continue;
		if (line[0] != '\t')
			english = plain(line);
		else if (!english.empty() && line.size() > 1)
			out[english] = plain(line.substr(1)), english.clear();
	}
	return out;
}

// lower case, for the search (each letter as long as it was: the marks on
// what was found are measured by it)
std::string lower(std::string s) {
	std::string out;
	for (char32_t c : PixelText::decode(s)) {
		const std::string was = PixelText::encode(c), low = PixelText::lower(was);
		out += low.size() == was.size() ? low : was;
	}
	return out.size() == s.size() ? out : to_ascii_lowercase(s);
}

void load() {
	static std::string done; // the language it was read in
	if (done == UiLanguage::current())
		return;
	done = UiLanguage::current();
	s_topics.clear();
	const std::map<std::string, std::string> theirs = done == "en" ? std::map<std::string, std::string>() : translations(done);
	auto in = [&](const std::string& english) {
		const auto it = theirs.find(english);
		return it == theirs.end() ? english : it->second;
	};
	auto bytes = EmbeddedFile("help-topics.md");
	std::string text(bytes.begin(), bytes.end());
	std::vector<std::pair<int, std::string>> raw; // topic, line
	std::string group;
	for (size_t at = 0; at < text.size();) {
		size_t nl = std::min(text.find('\n', at), text.size());
		std::string line = text.substr(at, nl - at);
		at = nl + 1;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.rfind("## ", 0) == 0) {
			s_topics.push_back({line.substr(3), group, {}, {}, in(line.substr(3)), in(group)});
		} else if (line.rfind("@hidden-until ", 0) == 0 && !s_topics.empty()) {
			s_topics.back().hiddenUntil = line.substr(14);
		} else if (line.rfind("# ", 0) == 0)
			group = line.substr(2);
		else if (!line.empty() && !s_topics.empty())
			raw.push_back({(int)s_topics.size() - 1, line});
	}
	// (the links are read once every topic is known)
	for (auto& [t, line] : raw) {
		if (line.rfind("@show ", 0) == 0) {
			if (!s_topics[t].lines.empty())
				s_topics[t].lines.back().show = line.substr(6);
			continue;
		}
		Line l;
		std::string rest = line;
		if (line.rfind("### ", 0) == 0) {
			l.kind = Line::heading;
			rest = line.substr(4);
		} else if (line.rfind("- ", 0) == 0) {
			l.kind = Line::bullet;
			rest = line.substr(2);
		} else if (const size_t dot = line.find(". "); dot > 0 && dot < 3 && std::all_of(line.begin(), line.begin() + dot, [](unsigned char c) { return std::isdigit(c); })) {
			l.kind = Line::step;
			l.number = line.substr(0, dot + 1);
			rest = line.substr(dot + 2);
		}
		l.runs = runsOf(in(rest));
		for (auto& r : l.runs)
			s_topics[t].plain += r.text;
		s_topics[t].plain += "\n";
		s_topics[t].lines.push_back(std::move(l));
	}
	for (auto& t : s_topics)
		t.plain = lower(UiLanguage::unmarked(t.title + "\n" + t.shownTitle + "\n" + t.plain));
}

bool s_open = false;
bool s_focus = false;
int s_topic = 0;
std::vector<int> s_back;
bool s_to_top = false;
int s_in_list = 0; // the topic the list was last scrolled to
char s_search[64] = "";

void goTo(int topic) {
	if (topic < 0 || topic >= (int)s_topics.size() || topic == s_topic || hidden(s_topics[topic]))
		return;
	s_back.push_back(s_topic);
	s_topic = topic;
	s_to_top = true;
}

std::vector<std::string> searchWords() {
	std::vector<std::string> out;
	std::string word;
	for (const char* p = s_search;; p++) {
		if (*p && *p != ' ')
			word += *p;
		else {
			if (!word.empty())
				out.push_back(lower(word));
			word.clear();
		}
		if (!*p)
			break;
	}
	return out;
}

const ImU32 GOLD = IM_COL32(255, 224, 140, 255);
const ImU32 LINK = IM_COL32(240, 190, 90, 255);

// One paragraph, wrapped word by word in its own styles, with the words
// searched for marked and the links clickable. Returns the topic of a link
// that was clicked, or -1. (measure: how high it is at that width, and
// nothing is drawn)
int drawRuns(const std::vector<Run>& runs, const std::vector<std::string>& marks, ImU32 plainColour, float wide = 0, float* measure = nullptr) {
	// the pieces between which a line may break: a word and what is joined to
	// it ("[[Health Kit]]." is three: Health, Kit and the full stop, the last
	// two without a break)
	struct Piece {
		std::string text;
		const Run* run;
		bool space;  // a space before it
		bool breaks; // a line may start with it
	};
	std::vector<Piece> pieces;
	bool space = false;
	for (auto& r : runs) {
		std::string word;
		auto flush = [&] {
			if (!word.empty())
				for (auto& part : ImGuiUtils::BreakableParts(word)) {
					pieces.push_back({part, &r, space, space || (!pieces.empty() && ImGuiUtils::MayBreakBetween(pieces.back().text, part))});
					space = false;
				}
			word.clear();
		};
		for (char ch : r.text) {
			if (ch == ' ') {
				flush();
				space = true;
			} else
				word += ch;
		}
		flush();
	}
	// In a right-to-left language, words in Latin letters that follow one
	// another ("Creatures 2") are still read from left to right. The signs
	// before and after them belong to the line, and become pieces of their own.
	std::vector<char> latin(pieces.size()); // (such words, and what is between them)
	if (ImGui::g_Mirrored) {
		std::vector<Piece> cut;
		for (auto& p : pieces) {
			if (PixelText::lettersRun(p.text) >= 0) {
				cut.push_back(p);
				continue;
			}
			auto sign = [](char c) { return std::string_view(".,;:!?()[]\"'").find(c) != std::string_view::npos; };
			size_t from = 0, to = p.text.size();
			if (p.text.size() > 1 && p.text[0] != '.') // (.cob)
				while (from < to && sign(p.text[from]))
					from++;
			while (to > from && sign(p.text[to - 1]))
				to--;
			if (from)
				cut.push_back({p.text.substr(0, from), p.run, p.space, p.breaks});
			cut.push_back({p.text.substr(from, to - from), p.run, from ? false : p.space, from ? false : p.breaks});
			if (to < p.text.size())
				cut.push_back({p.text.substr(to), p.run, false, false});
		}
		pieces = std::move(cut);
		latin.assign(pieces.size(), 0);
		for (size_t i = 0; i < pieces.size(); i++) {
			if (PixelText::lettersRun(pieces[i].text) >= 0)
				continue;
			latin[i] = 1;
			for (size_t j = i + 1; j < pieces.size(); j++) {
				const int run = PixelText::lettersRun(pieces[j].text);
				const bool number = run == 0 && pieces[j].text.find_first_of("0123456789") != std::string::npos;
				if (run > 0)
					break;
				if (run < 0 || (number && latin[j - 1])) {
					std::fill(latin.begin() + i, latin.begin() + j + 1, 1);
					i = j;
				}
			}
		}
	}
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float width = std::max(80.0f, wide > 0 ? wide : ImGui::GetContentRegionAvail().x);
	const float row = ImGui::GetTextLineHeight() + 3.0f;
	const float gap = ImGui::CalcTextSize(" ").x;
	// (Arabic letters are as wide as they are where they join)
	auto wideness = [](const std::string& text) {
		return ImGui::CalcTextSize(ImGui::g_Mirrored ? PixelText::encode(PixelText::joined(PixelText::decode(text))).c_str() : text.c_str()).x;
	};
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	const bool here = ImGui::IsWindowHovered();
	int clicked = -1;
	// where each goes
	struct Place {
		float x, y, w;
		bool joined; // (the gap inside a link is underlined with it)
	};
	std::vector<Place> places(pieces.size());
	float x = 0, y = 0;
	for (size_t i = 0; i < pieces.size();) {
		// this piece and those joined to it
		size_t end = i + 1;
		float w = wideness(pieces[i].text);
		for (; end < pieces.size() && !pieces[end].breaks; end++)
			w += wideness(pieces[end].text);
		float before = x > 0 && pieces[i].space ? gap : 0;
		if (x > 0 && x + before + w > width) {
			if (ImGui::g_TextNarrow) { // (the check of the languages)
				std::string line;
				for (size_t k = i; k-- > 0 && places[k].y == y;)
					line = pieces[k].text + line;
				if (const size_t n = PixelText::decode(line).size(); n < 3)
					ImGui::g_TextNarrow(line.data(), line.data() + line.size(), (float)n, width);
			}
			x = 0;
			y += row;
			before = 0;
		}
		bool joined = before > 0 && i > 0 && pieces[i].run == pieces[i - 1].run && pieces[i].run->link >= 0;
		x += before;
		for (; i < end; i++) {
			const float size = wideness(pieces[i].text);
			places[i] = {x, y, size, joined};
			joined = false;
			x += size;
		}
	}
	if (measure) {
		*measure = y + row;
		return clicked;
	}
	for (size_t from = 0; from < pieces.size();) {
		// one piece, or the Latin words of a row
		size_t to = from + 1;
		while (latin[from] && to < pieces.size() && latin[to] && places[to].y == places[from].y)
			to++;
		const ImGui::KeepLeftToRight kept(origin.x + places[from].x, origin.x + places[to - 1].x + places[to - 1].w, latin[from]);
		const ImVec2 mouse = ImGuiUtils::PointerHere();
		for (; from < to; from++) {
			const Piece& p = pieces[from];
			const Place& place = places[from];
			const ImVec2 at(origin.x + place.x, origin.y + place.y);
			const float high = ImGui::GetTextLineHeight(), before = place.joined ? gap : 0;
			std::string low = marks.empty() ? std::string() : lower(p.text);
			for (auto& m : marks)
				for (size_t f = low.find(m); f != std::string::npos; f = low.find(m, f + m.size())) {
					float x0 = wideness(p.text.substr(0, f)), x1 = wideness(p.text.substr(0, f + m.size()));
					dl->AddRectFilled(ImVec2(at.x + x0 - 1, at.y), ImVec2(at.x + x1 + 1, at.y + high + 1), IM_COL32(120, 96, 20, 255), 2);
				}
			ImU32 colour = p.run->link >= 0 ? LINK : p.run->strong ? GOLD : plainColour;
			if (p.run->link >= 0) {
				float under = at.y + high;
				dl->AddLine(ImVec2(at.x - before, under), ImVec2(at.x + place.w, under), IM_COL32(240, 190, 90, 140));
				if (here && mouse.x >= at.x - before && mouse.x < at.x + place.w && mouse.y >= at.y && mouse.y < at.y + row) {
					ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
					colour = IM_COL32(255, 255, 255, 255);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
						clicked = p.run->link;
				}
			}
			dl->AddText(at, colour, p.text.c_str());
		}
	}
	ImGui::Dummy(ImVec2(width, y + row));
	return clicked;
}

// a line of a topic; the topic of a link in it that was clicked, or -1
int drawLine(const Line& l, const std::vector<std::string>& marks) {
	const ImU32 text = ImGui::GetColorU32(ImGuiCol_Text);
	int clicked = -1;
	if (l.kind == Line::heading) {
		ImGui::SetWindowFontScale(1.15f);
		clicked = drawRuns(l.runs, marks, GOLD);
		ImGui::SetWindowFontScale(1.0f);
	} else if (l.kind == Line::bullet) {
		const float indent = 16;
		ImVec2 at = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + 6, at.y + ImGui::GetTextLineHeight() * 0.55f), 2.2f, GOLD);
		ImGui::Indent(indent);
		clicked = drawRuns(l.runs, marks, text);
		ImGui::Unindent(indent);
	} else if (l.kind == Line::step) {
		const float indent = ImGui::CalcTextSize("0. ").x + 4;
		ImGui::GetWindowDrawList()->AddText(ImGui::GetCursorScreenPos(), GOLD, l.number.c_str());
		ImGui::Indent(indent);
		clicked = drawRuns(l.runs, marks, text);
		ImGui::Unindent(indent);
		ImGui::Dummy(ImVec2(1, 1));
	} else {
		clicked = drawRuns(l.runs, marks, text);
		ImGui::Dummy(ImVec2(1, 2));
	}
	return clicked;
}

// (its text is in the player's language already: ImGui::TextAsIs)
void drawTopic(const Topic& t, const std::vector<std::string>& marks) {
	const ImGui::TextAsIs asIs;
	ImGui::SetWindowFontScale(1.45f);
	ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(GOLD), "%s", t.shownTitle.c_str());
	ImGui::SetWindowFontScale(1.0f);
	ImGui::TextDisabled("%s", t.shownGroup.c_str());
	ImGui::Separator();
	ImGui::Spacing();
	int to = -1;
	bool firstLine = true;
	for (auto& l : t.lines) {
		if (l.kind == Line::heading && !firstLine)
			ImGui::Dummy(ImVec2(1, 4));
		if (const int clicked = drawLine(l, marks); clicked >= 0)
			to = clicked;
		firstLine = false;
	}
	if (to >= 0)
		goTo(to);
}

// the lines of a topic's section, its heading first: [from, to)
std::pair<size_t, size_t> sectionOf(const Topic& t, int section) {
	std::vector<size_t> at;
	for (size_t i = 0; i < t.lines.size(); i++)
		if (t.lines[i].kind == Line::heading)
			at.push_back(i);
	if (section < 0 || section >= (int)at.size())
		return {0, 0};
	return {at[section], section + 1 < (int)at.size() ? at[section + 1] : t.lines.size()};
}

// a section's steps: its numbered lines, then its bullets
std::vector<const Line*> stepsOf(const Topic& t, int section) {
	std::vector<const Line*> steps;
	const auto [from, to] = sectionOf(t, section);
	for (auto kind : {Line::step, Line::bullet})
		for (size_t i = from; i < to; i++)
			if (t.lines[i].kind == kind)
				steps.push_back(&t.lines[i]);
	return steps;
}

} // namespace

int HelpSections(const std::string& topic) {
	load();
	const int t = findTopic(topic);
	return t < 0 ? 0 : (int)std::count_if(s_topics[t].lines.begin(), s_topics[t].lines.end(), [](auto& l) { return l.kind == Line::heading; });
}

std::string HelpSectionTitle(const std::string& topic, int section) {
	load();
	std::string title;
	if (const int t = findTopic(topic); t >= 0)
		if (const auto [from, to] = sectionOf(s_topics[t], section); to > from)
			for (auto& r : s_topics[t].lines[from].runs)
				title += r.text;
	return title;
}

void DrawHelpSection(const std::string& topic, int section) {
	load();
	const int t = findTopic(topic);
	if (t < 0)
		return;
	int go = -1;
	const ImGui::TextAsIs asIs;
	const auto [from, to] = sectionOf(s_topics[t], section);
	for (size_t i = from + 1; i < to; i++)
		if (const int clicked = drawLine(s_topics[t].lines[i], {}); clicked >= 0)
			go = clicked;
	if (go >= 0)
		OpenHelpTopic(s_topics[go].title);
}

std::vector<HelpStep> HelpSteps(const std::string& topic, int section) {
	load();
	std::vector<HelpStep> all;
	const int t = findTopic(topic);
	if (t < 0)
		return all;
	bool numbered = false;
	for (const Line* l : stepsOf(s_topics[t], section)) {
		HelpStep s;
		if (l->kind == Line::step)
			numbered = true, s.number = l->number.substr(0, l->number.size() - 1);
		else if (!numbered)
			s.number = fmt::format("{}", all.size() + 1);
		if (!l->runs.empty() && l->runs[0].strong)
			s.name = l->runs[0].text;
		if (!s.name.empty() && (s.name.back() == '.' || s.name.back() == ':'))
			s.name.pop_back();
		s.show = l->show;
		all.push_back(std::move(s));
	}
	return all;
}

std::string HelpSectionIntro(const std::string& topic, int section) {
	load();
	std::string words;
	if (const int t = findTopic(topic); t >= 0)
		if (const auto [from, to] = sectionOf(s_topics[t], section); from + 1 < to && s_topics[t].lines[from + 1].kind == Line::paragraph)
			for (auto& r : s_topics[t].lines[from + 1].runs)
				words += r.text;
	return words;
}

float HelpStepWords(const std::string& topic, int section, int step, float width, bool draw) {
	load();
	const int t = findTopic(topic);
	if (t < 0)
		return 0;
	const auto steps = stepsOf(s_topics[t], section);
	if (step < 0 || step >= (int)steps.size())
		return 0;
	std::vector<Run> runs = steps[step]->runs;
	if (!runs.empty() && runs[0].strong)
		runs.erase(runs.begin());
	if (!runs.empty()) // (a sentence of its own: "Layers: draw on ...")
		if (const size_t first = runs[0].text.find_first_not_of(' '); first != std::string::npos) {
			std::string& s = runs[0].text;
			std::u32string letters = PixelText::decode(s.substr(first));
			letters[0] = PixelText::upper(letters[0]);
			if (UiLanguage::current() == "tr" && letters[0] == 'I' && s[first] == 'i')
				letters[0] = 0x130; // (dotted)
			s = s.substr(0, first) + PixelText::encode(letters);
		}
	float high = 0;
	const ImGui::TextAsIs asIs;
	drawRuns(runs, {}, 0, width, &high);
	if (draw)
		if (const int clicked = drawRuns(runs, {}, ImGui::GetColorU32(ImGuiCol_Text), width); clicked >= 0)
			OpenHelpTopic(s_topics[clicked].title);
	return high;
}

std::string HelpTopicTitle(const std::string& topic) {
	load();
	const int t = findTopic(topic);
	return t < 0 ? topic : s_topics[t].shownTitle;
}

void SetHelpOpen(bool open) {
	s_open = open;
	s_focus = open;
}

void OpenHelpTopic(const std::string& topic) {
	load();
	SetHelpOpen(true);
	goTo(findTopic(topic));
}

// the topic of the kit (or the like) in front now, or ""
static std::string topicInFront() {
	ImGuiWindow* w = ImGui::GetCurrentContext() ? GImGui->NavWindow : nullptr;
	if (!w)
		return "";
	std::string name = w->RootWindow->Name;
	name = name.substr(0, name.find("##"));
	name = name.substr(0, name.find("   -   ")); // ("Breed Builder   -   Sapphire Norns, step by step")
	load();
	return findTopic(name) >= 0 ? name : "";
}

void OpenHelpHere() {
	std::string topic = topicInFront();
	if (topic.empty())
		SetHelpOpen(true);
	else
		OpenHelpTopic(topic);
}

void OpenHelpForTest(const std::string& test) {
	std::string t = test;
	s_search[0] = 0;
	if (size_t bar = t.find('|'); bar != std::string::npos) {
		snprintf(s_search, sizeof(s_search), "%s", t.substr(bar + 1).c_str());
		t = t.substr(0, bar);
	}
	OpenHelpTopic(t);
}

void DrawHelpWindow() {
	// developer aid: OPENC2E_TEST_HELP="Topic" or "Topic|search words" opens
	// it there, for snapshots
	static bool tested = false;
	if (const char* test = devenv("OPENC2E_TEST_HELP"); test && !tested) {
		tested = true;
		OpenHelpForTest(test);
	}
	// (F1, or the key chosen for Help, is a shortcut: C2ToolBar.cpp, which
	// lets the function keys through even while a box is typed in)
	if (!s_open)
		return;
	load();
	const ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
	ImGui::SetNextWindowSize(ImVec2(std::min(900.0f, screen.x * 0.94f), std::min(600.0f, screen.y * 0.8f)), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->WorkPos + ImVec2(screen.x * 0.5f, screen.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(520, 260), ImVec2(FLT_MAX, FLT_MAX));
	if (s_focus) {
		ImGui::SetNextWindowFocus();
		s_focus = false;
	}
	if (!ImGui::Begin("Help", &s_open, ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return;
	}
	if (s_topics.empty()) {
		ImGui::TextDisabled("(the topics are missing from this build)");
		ImGui::End();
		return;
	}
	const std::vector<std::string> words = searchWords();
	auto matches = [&](const Topic& t) {
		if (hidden(t))
			return false;
		for (auto& w : words)
			if (t.plain.find(w) == std::string::npos)
				return false;
		return true;
	};

	// the topics, by group
	ImGui::BeginChild("topics", ImVec2(UiLanguage::current() == "en" ? 256 : 264, 0), ImGuiChildFlags_None);
	ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - 4);
	bool typed = ImGui::InputTextWithHint("##search", "Search the Help...", s_search, sizeof(s_search));
	ImGui::SameLine(0, 4);
	ImGui::BeginDisabled(s_search[0] == 0);
	if (ImGui::Button("x##clear", ImVec2(ImGui::GetFrameHeight(), 0)))
		s_search[0] = 0;
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("Clear the search");
	ImGui::BeginChild("list", ImVec2(0, 0), ImGuiChildFlags_Borders);
	std::string group;
	int shown = 0, first = -1;
	for (size_t i = 0; i < s_topics.size(); i++) {
		const Topic& t = s_topics[i];
		if (!matches(t))
			continue;
		// (a title with the words in it is the likeliest one meant)
		std::string title = lower(UiLanguage::unmarked(t.shownTitle));
		bool inTitle = !words.empty() && std::all_of(words.begin(), words.end(), [&](const std::string& w) { return title.find(w) != std::string::npos; });
		if (first < 0 || (inTitle && lower(UiLanguage::unmarked(s_topics[first].shownTitle)).find(words[0]) == std::string::npos))
			first = (int)i;
		shown++;
		const ImGui::TextAsIs asIs;
		if (t.group != group) {
			if (!group.empty())
				ImGui::Spacing();
			group = t.group;
			ImGui::TextDisabled("%s", t.shownGroup.c_str());
		}
		ImGui::Indent(8);
		if (inTitle)
			ImGui::PushStyleColor(ImGuiCol_Text, GOLD);
		if (ImGui::Selectable(fmt::format("{}##{}", t.shownTitle, t.title).c_str(), (int)i == s_topic))
			goTo((int)i);
		// (reached by a link or F1: brought into sight in the list)
		if ((int)i == s_topic && s_in_list != s_topic) {
			if (!ImGui::IsItemVisible())
				ImGui::SetScrollHereY(0.5f);
			s_in_list = s_topic;
		}
		if (inTitle)
			ImGui::PopStyleColor();
		ImGui::Unindent(8);
	}
	if (shown == 0)
		ImGui::TextWrapped("No topic has all of those words in it.");
	ImGui::EndChild();
	ImGui::EndChild();
	// typing goes to the first topic found, unless this one has the words too
	if (typed && !words.empty() && first >= 0 && (!matches(s_topics[s_topic]) || lower(UiLanguage::unmarked(s_topics[first].shownTitle)).find(words[0]) != std::string::npos)) {
		s_topic = first; // (not a step for Back: it would be one for each letter)
		s_to_top = true;
	}

	// the topic
	ImGui::SameLine();
	ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_None);
	ImGui::BeginDisabled(s_back.empty());
	if (ImGui::Button("Back")) {
		s_topic = s_back.back();
		s_back.pop_back();
		s_to_top = true;
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		ImGuiUtils::SetTooltip("The topic before");
	ImGui::SameLine();
	// (stepping over topics not shown yet)
	int above = s_topic - 1, below = s_topic + 1;
	while (above >= 0 && hidden(s_topics[above]))
		above--;
	while (below < (int)s_topics.size() && hidden(s_topics[below]))
		below++;
	ImGui::BeginDisabled(above < 0);
	if (ImGui::ArrowButton("##previous", ImGuiDir_Left))
		goTo(above);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("The topic above this in the list");
	ImGui::EndDisabled();
	ImGui::SameLine(0, 2);
	ImGui::BeginDisabled(below >= (int)s_topics.size());
	if (ImGui::ArrowButton("##next", ImGuiDir_Right))
		goTo(below);
	if (ImGui::IsItemHovered())
		ImGuiUtils::SetTooltip("The topic below this in the list");
	ImGui::EndDisabled();
	ImGui::BeginChild("text", ImVec2(0, 0), ImGuiChildFlags_Borders);
	if (s_to_top) {
		ImGui::SetScrollY(0);
		s_to_top = false;
	}
	drawTopic(s_topics[s_topic], words);
	ImGui::EndChild();
	ImGui::EndChild();
	ImGui::End();
}

} // namespace Openc2eImgui
