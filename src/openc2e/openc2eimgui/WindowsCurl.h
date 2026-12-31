#pragma once

// Windows's own curl (10 and later), by its whole path. By its name alone,
// Windows looks in the program's folder and the current one first, so a
// curl.exe left beside the game would have been run instead.
#ifdef _WIN32
#include <string>
#include <windows.h>

inline std::wstring windowsCurl() {
	wchar_t folder[MAX_PATH];
	const UINT n = GetSystemDirectoryW(folder, MAX_PATH);
	if (n == 0 || n >= MAX_PATH)
		return L"\"C:\\Windows\\System32\\curl.exe\"";
	return L"\"" + std::wstring(folder, n) + L"\\curl.exe\"";
}
#endif
