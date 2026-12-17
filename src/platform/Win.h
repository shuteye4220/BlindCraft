// BlindCraft - the one place windows.h is included.
// SPDX-License-Identifier: MIT
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace bc {

// UTF-8 <-> wide conversions for Win32 calls.
std::wstring widen(const std::string& utf8);
std::string narrow(const std::wstring& wide);

// Folder that contains BlindCraft.exe, as UTF-8, without a trailing slash.
std::string exeDir();

// Joins two path parts with a backslash.
std::string joinPath(const std::string& a, const std::string& b);
bool fileExists(const std::string& utf8Path);

// Loads a DLL only from BlindCraft's own folder, never from the search path,
// so a stray DLL in the current directory or PATH can't be loaded instead.
HMODULE loadLocalLibrary(const char* fileName);

// Text of a Win32 error code.
std::string winErrorText(DWORD code);

} // namespace bc
