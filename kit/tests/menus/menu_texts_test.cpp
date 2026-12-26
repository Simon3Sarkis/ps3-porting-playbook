// The words of our lines in the game's menus:  menu_texts_test FOLDER    (writes nothing)
#include "menu_texts.h"
#include "../../launcher/src/pc_settings.h"
#include "options.h"
#include <cstdio>
#include <map>
#include <set>
#include <windows.h>
using namespace tmx; using namespace tmx::rt::menus; using std::string; static int bad, all, missing;
#define CHECK(x) (all++, (x) ? (void)0 : (void)(bad++, printf("line %d: %s\n", __LINE__, #x)))
static int signs(const string& s, char c) { int n = 0; for (char x : s) n += x == c; return n; }
static void one(const string& en, size_t most, const string& what) {   // both languages have it, and it has room
    if (en.empty() || en == "FSR 3" || en == "FSR 4" || en == "DLSS" || en == "XeSS") return; if (!known(en)) { missing++; printf("not translated: %s: %s\n", what.c_str(), en.c_str()); return; } for (int l : { FRENCH, SPANISH }) { speak(l); string t = tr(en); all++; if (letters(t) > most || t.empty() || signs(t, '%') != signs(en, '%') || signs(t, '*') != signs(en, '*')) { bad++; printf("%s, %zu letters of %zu: %s\n", what.c_str(), letters(t), most, t.c_str()); } if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, t.data(), (int)t.size(), nullptr, 0) <= 0) { bad++; printf("not UTF-8: %s\n", what.c_str()); } }
}
int main() {
    // every row of the table, also those that are not ready: labels 26 letters, values 28 (brackets may go), hints two lines of the page
    ui::show_unready = true; std::set<string> done; for (auto& r : pc::rows()) { one(r.label, 26, r.key); one(r.help, 190, r.key + ", its help"); if (r.is_key) continue; for (auto& c : r.choices) { if (r.key != "monitor") { string v = c.label; size_t a = v.rfind(" ("); one(v, 60, r.key + ", a value"); if (a != string::npos) v.resize(v.find_last_not_of(' ', a) + 1); for (int l : { FRENCH, SPANISH }) { speak(l); all++; if (letters(tr(v)) > 28) { bad++; printf("%s: %s has %zu letters\n", r.key.c_str(), tr(v).c_str(), letters(tr(v))); } } } one(c.tip, 190, r.key + ", a tip"); } }
    for (auto t : { "PC SETTINGS", "EXIT GAME", "KEEP THIS PICTURE?", "Exit Game", "PC Settings" }) { CHECK(known(t)); one(t, 26, t); }
    for (auto t : { "PC SETTINGS", "DISPLAY", "GRAPHICS", "SOUND", "CONTROLS", "KEYBOARD AND MOUSE", "SYSTEM", "EXIT GAME", "KEEP THIS PICTURE?", "DEFAULT SETTINGS", "LEAVE THIS MATCH?" }) { CHECK(known(t)); one(t, 19, "a title"); }      // the red behind a title ends after 19 letters
    // a key's help stands in one line with what the buttons do (menu_book.cpp): together two lines of the page
    { const string keys = "Select: another key.  Right: one more key.  Left: take the last one away."; int rows = 0; CHECK(known(keys)); for (auto& r : pc::rows()) if (r.is_key && !r.help.empty()) { rows++; for (int l : { ENGLISH, FRENCH, SPANISH }) { speak(l); string t = tr(r.help) + "  " + tr(keys); all++; if (letters(t) > 190) { bad++; printf("%s with what the buttons do, %zu letters of 190: %s\n", r.key.c_str(), letters(t), t.c_str()); } } } CHECK(rows >= 4); }
    CHECK(!known("Something new")); CHECK(known("1920 x 1080 (1080p)") && known("60 FPS") && known("Off (original)") && !known("Something (original)"));
    for (size_t i = 0; auto t = text_of(i, ENGLISH); i++) one(t, 190, "the list");
    { std::map<string, string> had; for (size_t i = 0; auto t = text_of(i, ENGLISH); i++) { const string w = string(text_of(i, FRENCH)) + " / " + text_of(i, SPANISH); auto [at, fresh] = had.emplace(t, w); all++; if (!fresh && at->second != w) { bad++; printf("twice in the list, and only the first counts: %s: %s, and %s\n", t, at->second.c_str(), w.c_str()); } } }
    speak(ENGLISH); CHECK(tr("EXIT GAME") == "EXIT GAME"); CHECK(tr("On (original)") == "On (original)"); speak(FRENCH); CHECK(tr("On (original)") == "Oui (d'origine)"); CHECK(tr("1920 x 1080  (your display)") == "1920 x 1080  (votre \xC3\xA9" "cran)"); CHECK(tr("Something new") == "Something new"); CHECK(tr_keys("Left Shift, W, Numpad 5, Key 254") == "Maj gauche, W, Pav\xC3\xA9 5, Touche 254"); speak(SPANISH); CHECK(tr_keys("Up arrow") == "Flecha arriba"); CHECK(upper(tr("YES")) == "S\xC3\x8D");
    CHECK(upper("\xC3\xA9t\xC3\xA9 \xC5\x93 \xC3\xB7 \xC2\xAB""a\xC2\xBB \xC3\xB1") == "\xC3\x89T\xC3\x89 \xC5\x92 \xC3\xB7 \xC2\xAB""A\xC2\xBB \xC3\x91"); CHECK(letters("\xC3\xA9t\xC3\xA9") == 3); CHECK(filled("%1 or %2, 100%, %1", "%2", "b") == "%2 or b, 100%, %2");
    // which language: what the player chose, else that of Windows if the game has it
    CHECK(language_of("auto", 0x040C) == FRENCH); CHECK(language_of("auto", 0x0C0C) == FRENCH); CHECK(language_of("auto", 0x0C0A) == SPANISH); CHECK(language_of("auto", 0x080A) == SPANISH); CHECK(language_of("auto", 0x0407) == ENGLISH); CHECK(language_of(nullptr, 0x0409) == ENGLISH); CHECK(language_of("english", 0x040C) == ENGLISH); CHECK(language_of("french", 0x0409) == FRENCH); CHECK(language_of("spanish", 0x040C) == SPANISH);
    for (auto v : { "french", "spanish", "auto", "" }) { SetEnvironmentVariableA("TMX_LANGUAGE", v); _putenv_s("TMX_LANGUAGE", v); speak(-1); CHECK(language() == language_of(v, GetUserDefaultUILanguage())); }
    printf("%d of %d checks failed, %d texts of the table without words of ours\n", bad, all, missing); return bad || missing;
}
