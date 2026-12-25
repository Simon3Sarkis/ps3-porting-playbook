// A file of the disc that lies there in pieces
#include "test.h"
static void put(const std::string& n, const std::vector<u8>& all, size_t from, size_t to) { FILE* f = fopen(n.c_str(), "wb"); if (!f) stop("cannot write %s", n.c_str()); fwrite(&all[from], 1, to - from, f); fclose(f); }
static void cut_files(Ppu& c) {
    Paths was = paths; paths.disc = place("cut"); (void)system(("rmdir /s /q " + place("cut", true) + " 2>nul").c_str()); CreateDirectoryA(paths.disc.c_str(), nullptr); std::vector<u8> all(5000); for (u32 i = 0; i < 5000; i++) all[i] = (u8)(i * 31 + (i >> 8));
    std::string b = paths.disc + "/big.dat"; put(b + ".66600", all, 0, 2000); put(b + ".66601", all, 2000, 4000); put(b + ".66602", all, 4000, 5000); put(b + ".66604", all, 0, 7); put(paths.disc + "/plain.dat", all, 0, 10); put(paths.disc + "/plain.dat.66600", all, 0, 20); put(paths.disc + "/odd.66601", all, 0, 30);
    u32 name = str("/dev_bdvd/big.dat"), p = mem(16), st = mem(64), at = mem(8192); CHECK(!L(cellFsStat, name, st)); CHECK(ld64(g + st + 36) == 5000); CHECK(!L(cellFsOpen, name, 0, p, 0, 0)); u32 fd = rd(p); CHECK(!L(cellFsFstat, fd, st)); CHECK(ld64(g + st + 36) == 5000);
    auto same = [&](u64 from, u64 want, u64 n) { return ld64(g + p) == n && !memcmp(g + at, &all[from], (size_t)n) && (want == n || from + n == 5000); };
    CHECK(!L(cellFsRead, fd, at, 6000, p)); CHECK(same(0, 6000, 5000)); CHECK(!L(cellFsRead, fd, at, 10, p)); CHECK(!ld64(g + p));      // all of it at once, then the end
    for (u64 from : { 0, 1999, 2000, 2001, 3990, 4999 }) for (u64 n : { 1, 2, 700, 2500 }) { u64 k = std::min<u64>(n, 5000 - from); memset(g + at, 0xEE, 8192); CHECK(!L(cellFsLseek, fd, from, 0, p)); CHECK(!L(cellFsRead, fd, at, n, p)); CHECK(same(from, n, k)); CHECK(g[at + k] == 0xEE); memset(g + at, 0xEE, 8192); CHECK(!L(cellFsReadWithOffset, fd, from, at, n, p)); CHECK(same(from, n, k)); }
    CHECK(!L(cellFsLseek, fd, (u64)-100, 2, p)); CHECK(ld64(g + p) == 4900); CHECK(!L(cellFsRead, fd, at, 200, p)); CHECK(same(4900, 200, 100)); CHECK(!L(cellFsReadWithOffset, fd, 6000, at, 5, p)); CHECK(!ld64(g + p)); CHECK(!L(cellFsClose, fd));
    CHECK(!L(cellFsStat, str("/dev_bdvd/plain.dat"), st)); CHECK(ld64(g + st + 36) == 10); CHECK(L(cellFsStat, str("/dev_bdvd/odd"), st) == ENOENT_); CHECK(L(cellFsOpen, str("/dev_bdvd/odd"), 0, p, 0, 0) == ENOENT_); CHECK(L(cellFsOpen, str("/dev_bdvd/none"), 0, p, 0, 0) == ENOENT_);      // whole files and files that are not there
    std::vector<std::string> names; std::map<std::string, u64> size; CHECK(!L(cellFsOpendir, str("/dev_bdvd"), p)); fd = rd(p); for (;;) { CHECK(!L(cellFsReaddir, fd, at, p)); if (!ld64(g + p)) break; names.push_back(text(g, at + 2)); } CHECK(!L(cellFsClosedir, fd));
    for (const char* n : { "big.dat", "plain.dat", "plain.dat.66600", "odd.66601", "big.dat.66604" }) CHECK(std::count(names.begin(), names.end(), n) == 1); CHECK(names.size() == 7);      // and . and ..
    CHECK(!L(cellFsOpendir, str("/dev_bdvd"), p)); fd = rd(p); CHECK(!L(cellFsGetDirectoryEntries, fd, at, 8192, p)); for (u32 i = 0; i < rd(p); i++) size[text(g, at + i * 312 + 54)] = ld64(g + at + i * 312 + 36); CHECK(size["big.dat"] == 5000 && size["plain.dat"] == 10); CHECK(!L(cellFsClosedir, fd)); paths = was;
}
static Test t1("cutfiles", cut_files);
