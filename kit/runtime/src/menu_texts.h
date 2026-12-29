// The language of the game, and our own lines of its menus in it. The player's files hold three languages (localization/us-english.loc, french.loc, spanish.loc, and the voices to them), so the port offers these three.
#pragma once
#include <string>
namespace tmx::rt::menus {
enum Language : int { ENGLISH, FRENCH, SPANISH, LANGUAGES, GERMAN = LANGUAGES, ITALIAN, DUTCH };          // one less than the console's numbers for them
int language();                                                       // [game] language (TMX_LANGUAGE), auto: that of Windows if the game has it, else English. Decided at the first question, as the game does
int language_of(const char* setting, int windows);                    // the same without looking anywhere. windows: a language id of Windows
int game_language(); void speak_as(const char* setting);               // the language that the game itself has until it ends; from now on our own texts are in the one of this setting
void speak(int language); const char* text_of(size_t line, int language);        // for tests. text_of: the list itself, null behind its end
extern const char* (*more_words)(const std::string& english, int language);      // a game that speaks more languages (GERMAN, ITALIAN, DUTCH) or says things that are not in the list brings its own words; nullptr: none
std::string tr(const std::string& english);                           // a text of ours in that language. What is not in the list stays as it is, also names of screens and keys
std::string tr_keys(const std::string& list);                         // "Left Shift, W"
bool known(const std::string& english);                               // it is in the list, or needs no other words (numbers, names)
std::string filled(std::string text, const std::string& a, const std::string& b = {}, const std::string& c = {});     // %1, %2 and %3 in it
std::string upper(const std::string& text);                           // capitals, also with accents
size_t letters(const std::string& text);                              // how many, not how many bytes
}
