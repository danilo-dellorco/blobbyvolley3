/*=============================================================================
Blobby Volley 3 - plain files and folders outside PhysFS (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#include "PlatformFiles.h"

#include <cstdlib>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace PlatformFiles
{

#if defined(_WIN32)

namespace
{
	std::wstring wide(const std::string& s)
	{
		if (s.empty())
			return std::wstring();
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
		std::wstring w(n, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
		return w;
	}

	std::string utf8(const wchar_t* w)
	{
		const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
		if (n <= 1)
			return std::string();
		std::string s(n - 1, '\0');
		WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
		return s;
	}
}

FILE* open(const std::string& path, const char* mode)
{
	return _wfopen(wide(path).c_str(), wide(mode).c_str());
}

bool makeDir(const std::string& path)
{
	return CreateDirectoryW(wide(path).c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool exists(const std::string& path)
{
	return GetFileAttributesW(wide(path).c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool isDir(const std::string& path)
{
	const DWORD a = GetFileAttributesW(wide(path).c_str());
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool remove(const std::string& path)
{
	return DeleteFileW(wide(path).c_str()) != 0;
}

std::vector<std::string> list(const std::string& dir)
{
	std::vector<std::string> out;
	std::string pattern = dir;
	if (!pattern.empty() && pattern.back() != '/' && pattern.back() != '\\')
		pattern += '\\';
	pattern += '*';
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW(wide(pattern).c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return out;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			out.push_back(utf8(fd.cFileName));
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	return out;
}

std::string documentsDir()
{
	// the real Documents folder, also when it is moved (OneDrive)
	PWSTR path = nullptr;
	std::string out;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path)))
		out = utf8(path);
	CoTaskMemFree(path);
	return out.empty() ? out : out + "\\";
}

#else

FILE* open(const std::string& path, const char* mode)
{
	return std::fopen(path.c_str(), mode);
}

bool makeDir(const std::string& path)
{
	return mkdir(path.c_str(), 0775) == 0 || isDir(path);
}

bool exists(const std::string& path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0;
}

bool isDir(const std::string& path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool remove(const std::string& path)
{
	return std::remove(path.c_str()) == 0;
}

std::vector<std::string> list(const std::string& dir)
{
	std::vector<std::string> out;
	DIR* d = opendir(dir.c_str());
	if (!d)
		return out;
	while (dirent* e = readdir(d))
	{
		const std::string n = e->d_name;
		if (n == "." || n == "..")
			continue;
		std::string full = dir;
		if (!full.empty() && full.back() != '/')
			full += '/';
		if (!isDir(full + n))
			out.push_back(n);
	}
	closedir(d);
	return out;
}

std::string documentsDir()
{
	// $XDG_DOCUMENTS_DIR when set, else ~/Documents, else the home folder
	if (const char* xdg = std::getenv("XDG_DOCUMENTS_DIR"))
		if (*xdg && isDir(xdg))
			return std::string(xdg) + "/";
	const char* home = std::getenv("HOME");
	if (!home || !*home)
		return "";
	std::string h = home;
	if (h.back() == '/')
		h.pop_back();
	if (isDir(h + "/Documents"))
		return h + "/Documents/";
	return h + "/";
}

#endif

}
