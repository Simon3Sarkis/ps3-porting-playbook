// The few functions with Windows' names that raster.cpp and pictures.inl call on Linux; the game's own runtime is not linked into the window
#include <cstdio>
#include <string>
static std::string narrow(const wchar_t* w) { std::string s; for (; *w; w++) { unsigned c = (unsigned)*w; if (c < 0x100) s += (char)c; else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); } else { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); } } return s; }      // main.cpp hands over the bytes of a UTF-8 name, one in each letter
FILE* _wfopen(const wchar_t* name, const wchar_t* how) { return fopen(narrow(name).c_str(), narrow(how).c_str()); }
