// The names in a disc image and of a copy, for names_test.py.   names_test image IMAGE [LIST] | copy IMAGE TO [LIST] | mend FOLDER [LIST] | list FOLDER [LIST]      LIST: "BYTES PATH" for every file of the disc, as [disc] names in game.txt
#include "../src/prepare.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <windows.h>
using namespace tmx::ui; struct Quiet : setup::StepContext { void Progress(double) override {} void Detail(std::string) override {} bool Cancelled() const override { return false; } };
int wmain(int n, wchar_t** a) {
    const std::wstring what = n > 2 ? a[1] : L""; const int rest = what == L"copy" ? 4 : 3; static std::string list; if (n > rest) { std::ifstream f(a[rest], std::ios::binary); list.assign(std::istreambuf_iterator<char>(f), {}); disc_names_from = list.c_str(); }
    if (what == L"image") { Image i; if (!i.open(a[2])) { printf("NOT OPEN %s\n", i.error.c_str()); return 1; } for (auto& f : i.files) printf("%llu %s\n", (unsigned long long)f.bytes, f.path.c_str()); for (auto& x : i.absent) printf("ABSENT %s\n", x.c_str()); return 0; }
    if (what == L"copy" && n > 3) { Quiet q; FileList l; const std::string e = copy_image(a[2], a[3], q, &l); if (!e.empty()) { printf("%s\n", e.c_str()); return 1; } for (auto& [k, f] : l.files) printf("%s %s\n", f.hash.c_str(), k.c_str()); return 0; }
    if (what == L"mend") { for (auto& [x, y] : mend_names(a[2])) printf("%s -> %s\n", x.c_str(), y.c_str()); return 0; }
    if (what == L"list") {                                            // the list that the setup looks through: made under the cut names, right after the mending, and right again when only the files were mended
        Quiet q; FileList l; if (auto e = l.add("disc/", a[2], true, q); !e.empty()) { printf("%s\n", e.c_str()); return 1; } const size_t before = l.wrong(a[2], {}, false).size(); mend_names(a[2]); const size_t stale = l.wrong(a[2], {}, false).size(); const bool did = l.name_rightly();
        printf("%zu files, wrong: %zu before, %zu after the files were mended, %zu after the list was, named %d, again %d\n", l.files.size(), before, stale, l.wrong(a[2], {}, true).size(), did, l.name_rightly()); return 0; }
    return 2;
}
