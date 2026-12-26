// "Save a report": what somebody who helps needs, in one .zip, and nothing about the player. Only the files named in report.cpp are read. Every line of them is cleaned first: names of the player and of the PC, folders, addresses, numbers that belong to one device.
// Never in it: the game, its code, saved games, pictures. Nothing is sent: the file lies in data/reports and the player sees what is in it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
namespace tmx::ui {
namespace fs = std::filesystem;
struct ReportPart { std::string file, what, text; };                  // file: its name in the .zip; what: for the player, English (menu_texts.cpp has the other languages)
class Cleaner {                                                       // takes what is personal out of a text
public:
    void word(const std::string& name);                               // a name: whole words, large and small letters alike. Of a name of several words each one, from three letters on
    void place(const fs::path& folder, const std::string& instead);   // a folder that may be named: everything below it is kept, "<game>/logs"
    std::string clean(const std::string& text) const;                 // every other full path becomes <elsewhere>
private:
    std::vector<std::string> words; std::vector<std::pair<std::string, std::string>> places;
};
void know_this_pc(Cleaner&);                                         // the player's and the PC's names, as Windows has them
std::vector<ReportPart> report_parts(const fs::path& data, const fs::path& program, const std::vector<std::pair<std::string, std::string>>& more = {}, const Cleaner* own = nullptr);       // data: the folder with user, logs and build; more: lines for about.txt that only the running game knows. own: tests
std::string clean_line(const std::string& line, const fs::path& data, const fs::path& program, const Cleaner* own = nullptr);      // one text, cleaned like the logs: RecompLauncher keeps what the game prints
std::string text_for_launcher(const std::string& how, const fs::path& data, const fs::path& program, const Cleaner* own = nullptr);      // how it ended, and the logs: what RecompLauncher puts into its crash report. All of it is cleaned
std::string report_save(const std::vector<ReportPart>&, const fs::path& folder, fs::path& out);      // empty: `out` is the new .zip; else why not
std::string zip_of(const std::vector<ReportPart>&, int64_t when);      // the bytes
std::string size_of(uint64_t bytes);                                  // "182 KB"
void speed_note(double seconds);                                      // a new picture is shown, at this moment. Costs nothing worth speaking of
std::string speed_words();                                            // the last two minutes: pictures a second and the longest picture, second by second
}
