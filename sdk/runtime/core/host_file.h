#pragma once
// Linux: the names Windows' C runtime has for a few functions. _wfopen takes the paths and modes files are opened with; a
// path's c_str is UTF-8 here
#ifndef _WIN32
#include <strings.h>

#include <cstdio>

inline std::FILE* _wfopen(const char* path, const wchar_t* mode) {
    char narrow[8] = {};
    for (int i = 0; i < 7 && mode[i]; i++) narrow[i] = char(mode[i]);
    return std::fopen(path, narrow);
}
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
inline int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }
#endif
