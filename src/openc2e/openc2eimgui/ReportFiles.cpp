#include "ReportFiles.h"

#include "PathResolver.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_platform.h>
#include <cctype>
#include <ctime>
#include <fmt/format.h>

namespace fs = std::filesystem;

namespace Openc2eImgui {
const char* ZeeturesVersion(); // (C2ToolBar.cpp)
}

namespace ReportFiles {

namespace {

constexpr const char* kIssuePage = "https://github.com/DotairZee/zeetures/issues/new";

fs::path desktop() {
	std::error_code ec;
	if (const char* d = SDL_GetUserFolder(SDL_FOLDER_DESKTOP); d && *d) {
		fs::path p = fromUtf8(d);
		if (fs::is_directory(p, ec))
			return p;
	}
	return {};
}

std::string urlEncode(const std::string& s) {
	std::string o;
	for (unsigned char c : s) {
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
			o += (char)c;
		else
			o += fmt::format("%{:02X}", c);
	}
	return o;
}

} // namespace

fs::path fromUtf8(const std::string& s) {
	return fs::path(reinterpret_cast<const char8_t*>(s.c_str()));
}

std::string toUtf8(const fs::path& p) {
	const auto s = p.u8string();
	return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

fs::path folder() {
	fs::path d = desktop();
	return d.empty() ? storageBaseDirectory() : d;
}

std::string folderName() {
	return desktop().empty() ? "your Zeetures folder" : "your Desktop";
}

std::string whereText() {
	return (desktop().empty() ? "in " : "on ") + folderName();
}

std::string stamp() {
	const std::time_t now = std::time(nullptr);
	char date[32];
	std::strftime(date, sizeof date, "%Y-%m-%d %H%M", std::localtime(&now));
	return date;
}

std::string systemText() {
	return fmt::format("Zeetures {} on {}", Openc2eImgui::ZeeturesVersion(), SDL_GetPlatform());
}

void openIssuePage(const std::string& title, const std::string& body) {
	const std::string url = fmt::format("{}?title={}&body={}", kIssuePage, urlEncode(title), urlEncode(body));
	SDL_OpenURL(url.c_str());
}

void showFolderOf(const fs::path& file) {
	const std::string url = "file://" + toUtf8(file.parent_path());
	SDL_OpenURL(url.c_str());
}

} // namespace ReportFiles
