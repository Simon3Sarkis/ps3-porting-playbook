// The pictures and names of the controller's buttons that the game shows: PlayStation (the game's own), Xbox, Switch, or the keys that are set. They can change while the game runs.
#pragma once
#include "rt.h"
#include "input.h"
#include "pads.h"
namespace tmx::rt {
enum class ButtonSet : u8 { PLAYSTATION, XBOX, SWITCH, KEYBOARD };      // SWITCH: by position, so the lower button, the PS3's cross, is shown as B
constexpr int PLACES = 5, LAYOUTS = 3, ACTIONS = (int)input::TARGETS - (int)input::INPUTS;
struct ButtonKeys {                                                   // only for KEYBOARD. All of it comes from the input layer, by button_keys(): nobody else knows which key does what. Codes as there; 0 = none
    int key[PLACES][LAYOUTS][24];                                    // where the player is (input::Where), the game's control layout (input::Scheme), PadInput: the first key that does the job of this button there
    int action[ACTIONS];                                              // the first key of each action of the input layer, from input::T_FORWARD on: for texts that say what the player does
    u8 place, layout;                                                 // which of them count now, for the characters that menus and hints share
    bool joins;                                                       // the keyboard plays for player 1, so a lost controller is no end
    bool letters;                                                     // only for SWITCH: the player's option that the letters count and not the places
};
ButtonKeys button_keys(input::Where place, input::Scheme layout);     // the keys as they are set now
void buttons_show(ButtonSet set, const ButtonKeys& keys);             // from any thread, at every change of one of these; costs nothing if all stays
ButtonSet buttons_shown();
bool button_image(PadInput i, int size, std::vector<u32>& pixels, int& width);      // cross, circle, triangle, square or Start of the device used last, `size` high (a key may be wider): blue in the lowest byte, colours times alpha. For signs over the game. false: not now, take the name (input::label)
bool buttons_file(const std::string& guest, std::wstring& out);       // for host_path: another file instead of the game's own when it is read. False = none
// for the test
namespace pictures {
std::vector<u8> inflate(const u8* p, size_t n, size_t size);
std::vector<u8> movie(const std::vector<u8>& file, std::string* told); std::vector<u8> atlas(ButtonSet set); std::vector<u8> specials(const std::vector<u8>& file, ButtonSet set);
std::vector<u8> texts(const std::vector<u8>& file, ButtonSet set, int language, size_t* pool); std::wstring words(const std::wstring& s, ButtonSet set, int language);
std::vector<std::pair<int, std::vector<u8>>> sheets(const u8* archive, size_t n, int which); std::vector<u8> sheet(const std::vector<u8>& original, ButtonSet set);
void keys(const ButtonKeys&);
}
}
