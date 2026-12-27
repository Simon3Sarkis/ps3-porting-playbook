// Encrypted data files that a game has open already: it gets the decrypted copy that game.txt names as a second open file, and its own stays as it was
#include "test.h"
#include "game_file.h"
static void put(const std::string& n, const std::string& d) { FILE* f = fopen(n.c_str(), "wb"); if (!f) stop("cannot write %s", n.c_str()); fwrite(d.data(), 1, d.size(), f); fclose(f); }
static void sdata_by_fd(Ppu& c) {
    Paths was = paths; paths.disc = place("sdata"); CreateDirectoryA(paths.disc.c_str(), nullptr); put(paths.disc + "/Locked.sdat", std::string("NPD\0", 4) + std::string(300, 'x')); put(paths.disc + "/locked.plain", "what is in it"); put(paths.disc + "/Open.sdat", "never encrypted");
    auto& data = const_cast<std::vector<GameFile::Plain>&>(game_file().data); const auto before = data; GameFile::Plain p; p.name = "locked"; p.file = paths.disc + "/locked.plain"; p.place_of = "disc"; p.from = "Locked.sdat"; data.push_back(p);
    const u32 fd = mem(16), out = mem(16), b = mem(64), n = mem(16); auto read = [&](u32 f) { memset(g + b, 0, 64); CHECK(!L(cellFsRead, f, b, 32, n)); return std::string(text(g, b)); }; auto open = [&](const char* name) { CHECK(!L(cellFsOpen, str(name), 0, fd, 0, 0)); return rd(fd); };
    u32 f = open("/dev_bdvd/Locked.sdat"); CHECK(!L(cellFsLseek, f, 1, 0, n)); CHECK(!L(cellFsSdataOpenByFd, f, 0, out, 0, 0, 0)); const u32 plain = rd(out); CHECK(plain != f && read(plain) == "what is in it"); CHECK(read(f) == "PD");      // the game's own stands where it stood and is still the encrypted one
    CHECK(!L(cellFsClose, f)); CHECK(!L(cellFsLseek, plain, 8, 0, n)); CHECK(read(plain) == "in it"); CHECK(!L(cellFsClose, plain)); CHECK(L(cellFsClose, plain) == EBADF_);
    f = open("/dev_bdvd/Open.sdat"); CHECK(!L(cellFsSdataOpenByFd, f, 0, out, 0, 0, 0)); CHECK(rd(out) != f && read(rd(out)) == "never encrypted" && read(f) == "never encrypted"); CHECK(!L(cellFsClose, rd(out)) && !L(cellFsClose, f));      // plain already in the player's copy: like cellFsSdataOpen
    CHECK(L(cellFsSdataOpenByFd, f, 0, out, 0, 0, 0) == EBADF_ && rd(out) == ~0u); CHECK(L(cellFsSdataOpenByFd, f, 0, 0, 0, 0, 0) == EFAULT_); CHECK(!L(cellFsOpendir, str("/dev_bdvd"), fd)); CHECK(L(cellFsSdataOpenByFd, rd(fd), 0, out, 0, 0, 0) == EBADF_); CHECK(!L(cellFsClosedir, rd(fd)));
    CHECK(!L(cellFsSdataOpen, str("/dev_bdvd/Locked.sdat"), 0, out, 0, 0)); CHECK(rd(out) == f && read(f) == "what is in it"); CHECK(!L(cellFsClose, f)); data = before; paths = was;      // by its name, and nothing was left open: the same number again
}
static Test t1("sdatabyfd", sdata_by_fd);
