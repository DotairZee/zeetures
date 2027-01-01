#include "ClipWindow.h"

#include "C2ToolBar.h" // (ShortcutText)
#include "ClipRecorder.h"
#include "ImGuiUtils.h"
#include "ReportFiles.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <imgui.h>
#include <string>

namespace Openc2eImgui {

namespace {

bool s_open = false;
unsigned int s_seen = 0; // how many clips had ended when the window last looked
std::string s_note; // (why a key did nothing)

std::string sizeText(const std::filesystem::path& p) {
	std::error_code ec;
	const auto n = std::filesystem::file_size(p, ec);
	return ec ? std::string() : n < 100000 ? fmt::format(" ({:.0f} KB)", std::max(1.0, n / 1000.0)) : fmt::format(" ({:.1f} MB)", n / 1e6);
}

void openClipIssuePage() {
	std::string files = "the clip's two files, the .gif and the .txt,";
	if (!ClipRecorder::madeGif().empty())
		files = fmt::format("\"{}\" and \"{}\"", ReportFiles::toUtf8(ClipRecorder::madeGif().filename()), ReportFiles::toUtf8(ClipRecorder::madeText().filename()));
	ReportFiles::openIssuePage("Bug: ",
		fmt::format("**What happened, and what did you expect instead?**\n\n\n\n"
					"**The clip:** drag {} from {} into this box.\n\n"
					"({})\n",
			files, ReportFiles::folderName(), ReportFiles::systemText()));
}

// (a key held down repeats: only its first press counts)
bool freshPress() {
	static double last = -1;
	const double now = ImGui::GetTime(), was = last;
	last = now;
	return was < 0 || now - was > 0.8;
}

} // namespace

void OpenClipWindow() {
	s_open = true;
	s_note.clear();
}

bool IsClipWindowOpen() {
	return s_open;
}

void ClipStartStop() {
	if (!freshPress())
		return;
	if (ClipRecorder::recording()) {
		ClipRecorder::stop();
		OpenClipWindow();
	} else if (ClipRecorder::making()) {
		OpenClipWindow();
	} else {
		s_open = false; // (out of the picture)
		ClipRecorder::start();
	}
}

void ClipSaveLast() {
	if (!freshPress())
		return;
	OpenClipWindow();
	if (ClipRecorder::recording())
		ClipRecorder::stop(); // (it has them already)
	else if (!ClipRecorder::keeping())
		s_note = "Nothing was kept: tick the box first, and the last 30 seconds will be there next time.";
	else
		ClipRecorder::saveLast();
}

void DrawClipDot() {
	if (!ClipRecorder::recording())
		return;
	const int s = (int)ClipRecorder::recordedSeconds();
	const std::string time = fmt::format("{}:{:02} / {}:{:02}", s / 60, s % 60, ClipRecorder::kLongestSeconds / 60, ClipRecorder::kLongestSeconds % 60);
	const float high = ImGui::GetFrameHeight(), dot = ImGui::GetFontSize() * 0.36f, pad = ImGui::GetStyle().ItemSpacing.x;
	const float wide = dot * 2 + pad + ImGui::CalcTextSize("0:00 / 0:00").x + pad * 2;
	ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - wide));
	const ImVec2 at = ImGui::GetCursorScreenPos();
	if (ImGui::InvisibleButton("##clip-dot", ImVec2(wide - pad, high))) {
		ClipRecorder::stop();
		OpenClipWindow();
	}
	const bool over = ImGui::IsItemHovered();
	if (over)
		ImGuiUtils::SetTooltip("Recording a clip.\nClick here%s to stop.", ShortcutText("clip").empty() ? "" : (" or press " + ShortcutText("clip")).c_str());
	ImDrawList* d = ImGui::GetWindowDrawList();
	const ImVec2 middle(at.x + pad * 0.5f + dot, at.y + high / 2);
	d->AddCircleFilled(middle, dot, over ? IM_COL32(240, 60, 50, 255) : IM_COL32(214, 32, 32, 255));
	d->AddText(ImVec2(middle.x + dot + pad, at.y + (high - ImGui::GetFontSize()) / 2), ImGui::GetColorU32(ImGuiCol_Text), time.c_str());
}

void DrawClipWindow() {
	ClipRecorder::tick();
	if (ClipRecorder::finished() != s_seen) {
		s_seen = ClipRecorder::finished();
		s_note.clear();
		s_open = true; // (it stopped by itself, or was made while the window was shut)
	}
	if (!s_open)
		return;
	const float wrap = ImGui::GetFontSize() * 34;
	ImGui::SetNextWindowSizeConstraints(ImVec2(420, 0), ImVec2(620, FLT_MAX));
	if (!ImGui::Begin("Record a Clip", &s_open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return;
	}
	const bool recording = ClipRecorder::recording(), making = ClipRecorder::making();
	const std::string key = ShortcutText("clip"), lastKey = ShortcutText("cliplast");
	ImGui::PushTextWrapPos(wrap);
	ImGui::TextUnformatted("Seen something go wrong? Record a few seconds of play, and send the clip to the people who make Zeetures.");
	ImGui::TextUnformatted(("This window steps out of the way while it records. To stop, " + (key.empty() ? std::string() : "press " + key + " or ") +
							"click the red dot at the top right; it stops by itself after two minutes.")
							   .c_str());
	ImGui::PopTextWrapPos();
	ImGui::Spacing();
	if (recording) {
		if (ImGui::Button("Stop"))
			ClipRecorder::stop();
		ImGui::SameLine();
		ImGui::Text("%.0f seconds", std::floor(ClipRecorder::recordedSeconds()));
	} else {
		ImGui::BeginDisabled(making);
		if (ImGui::Button("Start recording")) {
			s_open = false;
			s_note.clear();
			ClipRecorder::start();
		}
		ImGui::EndDisabled();
		if (!key.empty()) {
			ImGui::SameLine();
			ImGui::TextDisabled("(%s)", key.c_str());
		}
	}
	ImGui::SeparatorText("After it has happened");
	bool keep = ClipRecorder::keeping();
	if (ImGui::Checkbox("Always keep the last 30 seconds", &keep)) {
		ClipRecorder::setKeeping(keep);
		s_note.clear();
	}
	ImGui::PushTextWrapPos(wrap);
	ImGui::TextDisabled("%s", "A bug is usually over before anyone can press record. With this ticked, what you have just seen can still be saved. It uses some memory, and nothing is written until you save it.");
	ImGui::PopTextWrapPos();
	const double kept = ClipRecorder::keptSeconds();
	ImGui::BeginDisabled(!keep || kept < 0.5 || making || recording);
	if (ImGui::Button("Save the last 30 seconds")) {
		s_note.clear();
		ClipRecorder::saveLast();
	}
	ImGui::EndDisabled();
	if (keep) {
		ImGui::SameLine();
		const std::string so = kept < ClipRecorder::kKeptSeconds - 1 ? fmt::format("{:.0f} seconds so far", kept) : fmt::format("{:.0f} MB of memory", ClipRecorder::memoryUsed() / 1e6);
		ImGui::TextDisabled("%s", lastKey.empty() ? so.c_str() : fmt::format("({}) {}", lastKey, so).c_str());
	}
	if (!s_note.empty()) {
		ImGui::PushTextWrapPos(wrap);
		ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", s_note.c_str());
		ImGui::PopTextWrapPos();
	}

	const bool made = !ClipRecorder::madeGif().empty();
	if (making || made || !ClipRecorder::error().empty())
		ImGui::SeparatorText("Your clip");
	if (making)
		ImGui::ProgressBar(ClipRecorder::madeSoFar(), ImVec2(-FLT_MIN, 0), "Making the clip: you can play on");
	if (made) {
		ImGui::PushTextWrapPos(wrap);
		ImGui::Text("Made: %s%s", ReportFiles::toUtf8(ClipRecorder::madeGif().filename()).c_str(), sizeText(ClipRecorder::madeGif()).c_str());
		ImGui::Text("and %s%s", ReportFiles::toUtf8(ClipRecorder::madeText().filename()).c_str(), sizeText(ClipRecorder::madeText()).c_str());
		ImGui::TextUnformatted(ReportFiles::onDesktop() ? "Both are on your Desktop. Drag them into the report page's box, or into Discord."
															   : "Both are in your Zeetures folder. Drag them into the report page's box, or into Discord.");
		ImGui::PopTextWrapPos();
		if (ImGui::Button("Show it"))
			ReportFiles::showFolderOf(ClipRecorder::madeGif());
		ImGui::SameLine();
		if (ImGui::Button("Open the report page"))
			openClipIssuePage();
		if (ImGui::IsItemHovered())
			ImGuiUtils::SetTooltip("Zeetures' page on GitHub, which needs a free account.");
	}
	if (!ClipRecorder::error().empty()) {
		ImGui::PushTextWrapPos(wrap);
		ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.0f), "%s", ClipRecorder::error().c_str());
		ImGui::PopTextWrapPos();
	}
	ImGui::Spacing();
	ImGui::PushTextWrapPos(wrap);
	ImGui::TextDisabled("%s", "The clip shows the whole game window. The text file beside it says which version this is, where you were, what you clicked, and what the game's log said, which may name your worlds and creatures; your own name and your home folder are left out. Nothing is sent until you send it.");
	ImGui::PopTextWrapPos();
	ImGui::End();
}

} // namespace Openc2eImgui
