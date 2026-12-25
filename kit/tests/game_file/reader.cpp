// The program's reader of game.txt on its own, for game_file_test.py: reader FILE ...    for every file its answer and what it understood, with a line "== FILE" before it; reader --schema: the table of names; reader --own: what stands in this very program;
// reader --wrong FILE [--alone]: a program whose own text is wrong. --alone: as a program with a window, that has no stderr; what the box would say goes into FILE
#include "game_file.h"
#include <cstdio>
#include <cstring>
#include <windows.h>
static const char* told;
int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "--schema")) { fputs(tmx::game_file_schema().c_str(), stdout); return 0; }
    if (argc > 1 && !strcmp(argv[1], "--own")) { const auto& g = tmx::game_file(); printf("%s|%s|%zu|%zu|%s|%s\n", g.title.c_str(), tmx::folder_of_game().c_str(), g.programs.size(), g.plain().size(), g.programs.back().name.c_str(), tmx::kGameText); return 0; }
    if (argc > 2 && !strcmp(argv[1], "--wrong")) { told = argv[2]; tmx::game_file_tell = [](const char* w) { if (FILE* f = fopen(told, "w")) { fputs(w, f); fclose(f); } }; if (argc > 3) { FreeConsole(); SetStdHandle(STD_ERROR_HANDLE, nullptr); } return tmx::game_file().title.size() ? 1 : 2; }
    for (int i = 1; i < argc; i++) {
        std::string t, dump; if (FILE* f = fopen(argv[i], "rb")) { char b[4096]; while (size_t n = fread(b, 1, sizeof b, f)) t.append(b, n); fclose(f); } else return 2;
        tmx::GameFile g; std::string e = tmx::read_game_file(t, g, &dump); printf("== %s\n%s", argv[i], e.empty() ? dump.c_str() : (e + "\n").c_str());
    }
}
