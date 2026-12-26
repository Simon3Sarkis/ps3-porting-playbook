// For games that have none of their own (see bring_saves.h): no saved games of the player's RPCS3 are known, so nothing is offered
#include "bring_saves.h"
namespace tmx::ui {
std::vector<OldSave> old_saves(const std::vector<fs::path>&) { return {}; } std::vector<fs::path> old_drives(const fs::path&, const std::vector<fs::path>&) { return {}; } std::vector<OldSave> old_saves_of(const fs::path&) { return {}; }
bool own_save(const fs::path&, OldSave&) { return false; } std::string bring(const OldSave&, const fs::path&) { return "This game cannot take over saved games yet."; } bool brought(const fs::path&) { return false; } void take_back(const fs::path&) {}
bool save_is_whole(const std::string&, const std::string&) { return false; } std::map<int, uint64_t> won_trophies(const std::string&) { return {}; } std::string day_of(int64_t) { return "?"; }
}
