#pragma once

#include <filesystem>
#include <string>

// What Help's reports (Report a Crash, Sound Report, Record a Clip) share:
// where their files go, their names, and the project's page for new reports.
namespace ReportFiles {

// the Desktop, or the Zeetures folder on a computer without one
std::filesystem::path folder();
std::string folderName(); // that, for the player: "your Desktop"
bool onDesktop(); // or else in Zeetures's own folder
std::string stamp(); // now, for a file's name: "2026-12-29 1542"
std::string systemText(); // "Zeetures 0.105.0 on Linux"
// opens the page for a new report, with its title and text begun (Markdown)
void openIssuePage(const std::string& title, const std::string& body);
void showFolderOf(const std::filesystem::path& file);
// a path from UTF-8 (SDL's strings), and its text as UTF-8, on any system
std::filesystem::path fromUtf8(const std::string& s);
std::string toUtf8(const std::filesystem::path& p);

} // namespace ReportFiles
