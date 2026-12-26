// What the menu does with input, where it puts things, how texts fit.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "host.h"
#include "ui/overlay/pause_menu_pending.h"
#include "scenes.h"

using namespace rex::ui;
using namespace rex::ui::pause_menu;
using Place = PauseMenuRow::Place;

namespace {

int g_checks = 0, g_failed = 0;
const char* g_part = "";

void Check(bool ok, const char* what, int line, const std::string& more = {}) {
  ++g_checks;
  if (!ok) {
    ++g_failed;
    std::printf("FAILED %s, line %d: %s %s\n", g_part, line, what, more.c_str());
  }
}
#define CHECK(x) Check(bool(x), #x, __LINE__)
#define CHECK_IN(x, where) Check(bool(x), #x, __LINE__, where)

constexpr uint16_t kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kStart = 0x10, kLb = 0x100,
                   kRb = 0x200, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;

std::string KeyName(VirtualKey key) {
  switch (key) {
    case VirtualKey::kG:
      return "G";
    case VirtualKey::kReturn:
      return "Return";
    case VirtualKey::kF5:
      return "F5";
    default:
      return "";
  }
}

PauseMenuRow Row(std::string id, Place place = Place::kGame) {
  PauseMenuRow row;
  row.id = id;
  row.label = id;
  row.help = "About " + id;
  row.place = place;
  return row;
}

// The rows given out of order; "camera" has choices, "restart" and "quit" ask first.
std::vector<PauseMenuRow> Rows() {
  std::vector<PauseMenuRow> rows = {
      Row("quit", Place::kQuit),         Row("camera"),
      Row("settings", Place::kSettings), Row("restart"),
      Row("leave", Place::kLeave),       Row("resume", Place::kResume)};
  rows[0].confirm = "Quit?";
  rows[0].stay_open = true;
  rows[1].choices = {"Near", "Far", "TV"};
  rows[3].confirm = "Restart?";
  return rows;
}

// The menu with a clock and the input's shortcuts.
struct Menu {
  Host& host;
  FakeSettings settings;
  State state;
  Painter painter;
  double now = 100.0;
  int width = 1920, height = 1080;

  explicit Menu(Host& h, std::vector<PauseMenuRow> rows = Rows(), PauseMenuStyle style = {},
                bool long_texts = false)
      : host(h), settings(long_texts), state(style, {}, &settings, &KeyName) {
    state.Open(std::move(rows), true, now);
    state.Pad({}, now);
    Wait(1.0);
    Show();
  }
  void Show() { host.Frame(state, painter, width, height, now); }
  void Wait(double seconds) {
    for (double end = now + seconds; now < end;) {
      now += 0.01;
      state.Tick(now);
    }
  }
  bool Key(VirtualKey key, bool repeat = false) {
    const bool changed = state.KeyDown(key, repeat, false, now);
    if (!repeat) {
      state.KeyUp(key);
    }
    Show();
    return changed;
  }
  void Pad(uint16_t buttons, int x = 0, int y = 0) {
    state.Pad({buttons, int16_t(x), int16_t(y)}, now);
    Show();
  }
  void Tap(uint16_t buttons) {
    Pad(buttons);
    Pad(0);
  }
  void MoveTo(const Rect& r) {
    state.PointerMove(r.middle_x() - 1, r.middle_y());
    state.PointerMove(r.middle_x(), r.middle_y());
    Show();
  }
  void Click(const Rect& r, int button = 0) {
    MoveTo(r);
    state.PointerDown(button, now);
    Show();
    state.PointerUp(button, now);
    Show();
  }
  std::string focus() const { return state.rows()[state.focused_row()].id; }
  void Focus(const std::string& id) {
    while (focus() != id) {
      Key(VirtualKey::kDown);
    }
  }
  std::string setting() const {
    return state.pages()[state.tab()].rows[state.focused_setting()].key;
  }
  // "row>chosen" and so on, joined with spaces.
  std::string Outputs() {
    std::string out;
    for (const Output& o : state.TakeOutputs()) {
      out += out.empty() ? "" : " ";
      if (o.kind == Output::Kind::kClosed) {
        out += "closed";
      } else {
        out += state.rows()[o.row].id;
        out += o.kind == Output::Kind::kChosen ? "" : "=" + std::to_string(o.index);
      }
    }
    return out;
  }
};

void CheckFocus(Host& host) {
  g_part = "focus";
  Menu m(host);
  std::string order;
  for (const auto& row : m.state.rows()) {
    order += row.id + " ";
  }
  CHECK(order == "resume camera restart settings leave quit ");
  CHECK(m.focus() == "resume");
  m.Key(VirtualKey::kUp);
  CHECK(m.focus() == "quit");  // a press goes round
  m.Key(VirtualKey::kDown);
  CHECK(m.focus() == "resume");
  m.state.KeyDown(VirtualKey::kDown, false, false, m.now);
  for (int i = 0; i < 20; ++i) {
    m.state.KeyDown(VirtualKey::kDown, true, false, m.now);
  }
  CHECK(m.focus() == "quit");  // a held key stops at the end
  m.state.KeyUp(VirtualKey::kDown);
  m.Key(VirtualKey::kHome);
  CHECK(m.focus() == "resume");
  m.Key(VirtualKey::kEnd);
  CHECK(m.focus() == "quit");
  m.Key(VirtualKey::kW);
  CHECK(m.focus() == "leave");
  // New rows keep the focus on the same id, or start at the top.
  m.state.SetRows({Row("resume", Place::kResume), Row("more"), Row("leave", Place::kLeave)});
  CHECK(m.focus() == "leave");
  m.state.SetRows({Row("resume", Place::kResume), Row("more")});
  CHECK(m.focus() == "resume");
  CHECK(m.Outputs().empty());
  // Without settings there is no settings row.
  State bare({}, {}, nullptr, nullptr);
  bare.Open(Rows(), true, 0.0);
  CHECK(bare.rows().size() == 5);
  // Nothing at all doesn't break it.
  Menu empty(host, {});
  empty.Key(VirtualKey::kDown);
  empty.Key(VirtualKey::kReturn);
  empty.Tap(kA);
  empty.Key(VirtualKey::kEscape);
  CHECK(!empty.state.open());
}

void CheckValues(Host& host) {
  g_part = "values";
  Menu m(host);
  m.Focus("camera");
  m.Key(VirtualKey::kRight);
  m.Key(VirtualKey::kD);
  m.Key(VirtualKey::kRight);  // at the end: stays
  CHECK(m.Outputs() == "camera=1 camera=2");
  m.Key(VirtualKey::kReturn);  // chooses the next, round
  CHECK(m.Outputs() == "camera=0");
  m.Key(VirtualKey::kLeft);
  CHECK(m.Outputs().empty());
  CHECK(m.state.open());
}

void CheckClosing(Host& host) {
  g_part = "closing";
  for (int way = 0; way < 6; ++way) {
    Menu m(host);
    m.Focus("restart");
    if (way == 0)
      m.Key(VirtualKey::kEscape);
    if (way == 1)
      m.Tap(kB);
    if (way == 2)
      m.Tap(kStart);
    if (way == 3) {
      m.Focus("resume");
      m.Key(VirtualKey::kSpace);
    }
    if (way == 4) {
      m.Focus("resume");
      m.Tap(kA);
    }
    if (way == 5)
      m.Click(m.state.layout().column, 1);
    CHECK_IN(!m.state.open() && m.state.visible(), std::to_string(way));
    CHECK_IN(m.Outputs() == "resume", std::to_string(way));
    // More input while it fades out does nothing.
    m.Tap(kA);
    m.Key(VirtualKey::kReturn);
    CHECK(m.Outputs().empty());
    m.Wait(0.2);
    CHECK(!m.state.visible());
    CHECK(m.Outputs() == "closed");
  }
  // The game closes it: no row is chosen.
  Menu m(host);
  m.state.Close(m.now);
  m.Wait(0.2);
  CHECK(m.Outputs() == "closed");
  // RB + START is the SDK's own chord.
  Menu chord(host);
  chord.Pad(kRb);
  chord.Pad(kRb | kStart);
  CHECK(chord.state.open());
}

void CheckQuestion(Host& host) {
  g_part = "question";
  Menu m(host);
  m.Focus("restart");
  m.Key(VirtualKey::kReturn);
  CHECK(m.state.box() == State::Box::kConfirm);
  CHECK(m.state.focused_button() == 0 && m.state.button_text(0) == "No");
  m.Key(VirtualKey::kReturn);
  CHECK(m.state.box() == State::Box::kNone && m.state.open() && m.Outputs().empty());
  m.Tap(kA);
  m.Tap(kB);  // back from the question only
  CHECK(m.state.box() == State::Box::kNone && m.state.open());
  m.Tap(kA);
  m.Tap(kStart);
  CHECK(m.state.box() == State::Box::kNone && m.state.open());
  m.Tap(kA);
  m.Tap(kRight);
  CHECK(m.state.focused_button() == 1);
  m.Tap(kRight);
  CHECK(m.state.focused_button() == 1);
  m.Tap(kA);
  CHECK(m.Outputs() == "restart" && !m.state.open());
  // Quit stays on the screen, takes no more input, until the game closes it.
  Menu q(host);
  q.Focus("quit");
  q.Key(VirtualKey::kReturn);
  q.Click(q.state.layout().buttons[1]);
  CHECK(q.Outputs() == "quit");
  q.Wait(1.0);
  CHECK(q.state.visible() && q.state.open());
  q.Key(VirtualKey::kEscape);
  q.Tap(kB);
  q.Click(q.state.layout().rows[0].box);
  CHECK(q.Outputs().empty() && q.state.open());
  CHECK(q.state.Prompts().empty());
  q.state.Close(q.now);
  q.Wait(0.2);
  CHECK(q.Outputs() == "closed");
}

void CheckHeld(Host& host) {
  g_part = "held input";
  // Held when it opens: nothing until it was let go.
  Menu m(host);
  m.state.Close(m.now);
  m.Wait(0.2);
  m.Outputs();
  m.state.Open(Rows(), true, m.now);
  m.Show();
  m.Pad(kStart | kA | kDown);
  m.Wait(1.0);
  m.Pad(kStart | kA | kDown);
  CHECK(m.focus() == "resume" && m.state.open() && m.Outputs().empty());
  m.Pad(kA | kDown);
  m.Pad(kA | kDown | kStart);  // START let go and pressed again counts, A still doesn't
  CHECK(!m.state.open() && m.Outputs() == "resume");

  Menu stick(host);
  stick.state.ReleaseInput();
  stick.Pad(0, 0, -32000);
  stick.Wait(1.0);
  CHECK(stick.focus() == "resume");
  stick.Pad(0, 0, 0);
  stick.Pad(0, 0, -32000);
  CHECK(stick.focus() == "camera");

  // The keyboard's repeats of a key that was down before.
  Menu k(host);
  CHECK(k.state.TakesKey(VirtualKey::kEscape, true, false));  // kept from the game all the same
  k.state.KeyDown(VirtualKey::kEscape, true, false, k.now);
  k.state.KeyDown(VirtualKey::kReturn, true, false, k.now);
  CHECK(k.state.open() && k.Outputs().empty());

  // Held when it closes: the game doesn't get the repeats, but a new press.
  k.state.KeyDown(VirtualKey::kReturn, false, false, k.now);
  k.state.KeyDown(VirtualKey::kW, false, false, k.now);
  CHECK(!k.state.open());
  k.Wait(0.2);
  CHECK(k.state.HoldsKeys());
  CHECK(k.state.TakesKey(VirtualKey::kReturn, true, false));
  CHECK(!k.state.TakesKey(VirtualKey::kReturn, false, false));
  CHECK(!k.state.TakesKey(VirtualKey::kA, true, false));
  k.state.KeyUp(VirtualKey::kReturn);
  k.state.KeyUp(VirtualKey::kW);
  CHECK(!k.state.HoldsKeys());
  CHECK(!k.state.TakesKey(VirtualKey::kReturn, true, false));

  // Which keys stay with the SDK.
  Menu f(host);
  CHECK(!f.state.TakesKey(VirtualKey::kF3, false, false));
  CHECK(!f.state.TakesKey(VirtualKey::kF5, false, false));
  CHECK(!f.state.TakesKey(VirtualKey::kOem3, false, false));
  CHECK(!f.state.TakesKey(VirtualKey::kReturn, false, true));  // Alt+Enter
  CHECK(f.state.TakesKey(VirtualKey::kReturn, false, false));
}

void CheckRepeat(Host& host) {
  g_part = "repeat";
  std::vector<PauseMenuRow> rows;
  for (int i = 0; i < 12; ++i) {
    rows.push_back(Row(std::to_string(i)));
  }
  Menu m(host, rows);
  m.Pad(0);
  m.Pad(kDown);
  CHECK(m.focus() == "1");
  m.Wait(State::kRepeatDelay - 0.03);
  CHECK(m.focus() == "1");
  m.Wait(0.06);
  CHECK(m.focus() == "2");
  m.Wait(State::kRepeatStep * 3);
  CHECK(m.focus() == "5");
  m.Pad(0);
  m.Wait(1.0);
  CHECK(m.focus() == "5");
  m.Pad(kDown);
  m.Wait(3.0);
  CHECK(m.focus() == "11");  // stops at the end
  m.Pad(0);
  // The stick: one step a push, small wobbles don't count again, a diagonal goes one way.
  m.Pad(0, 0, 20000);
  CHECK(m.focus() == "10");
  m.Pad(0, 0, 15000);
  m.Pad(0, 0, 20000);
  CHECK(m.focus() == "10");
  m.Pad(0, 0, 5000);
  m.Pad(0, 15000, 25000);
  CHECK(m.focus() == "9");
  // A late clock makes up for one step, not for all.
  m.Pad(0);
  m.Pad(kUp);
  m.now += 5.0;
  m.state.Tick(m.now);
  CHECK(m.focus() == "7");
}

void CheckSettings(Host& host) {
  g_part = "settings";
  Menu m(host);
  CHECK(!m.state.layout().settings);
  m.Focus("settings");
  CHECK(m.state.layout().settings && !m.state.in_settings());  // seen before it is opened
  CHECK(!m.settings.held());
  m.Key(VirtualKey::kReturn);
  CHECK(m.state.in_settings() && m.settings.held());
  CHECK(m.setting() == "Screen mode");
  // Nothing changed: leaves without a question.
  m.Key(VirtualKey::kEscape);
  CHECK(!m.state.in_settings() && !m.settings.held() && m.state.open());
  m.Tap(kRight);
  CHECK(m.state.in_settings());
  // Changes wait for Apply.
  m.Tap(kLeft);
  CHECK(m.settings.IndexOf("Screen mode") == 1);
  CHECK(m.state.pages()[0].rows[0].index == 0 && m.state.Changed(m.state.pages()[0].rows[0]));
  m.Tap(kB);
  CHECK(m.state.box() == State::Box::kApply && m.state.focused_button() == 0);
  m.Tap(kB);  // back to editing
  CHECK(m.state.box() == State::Box::kNone && m.state.in_settings());
  m.Tap(kB);
  m.Tap(kRight);
  m.Tap(kA);  // Discard
  CHECK(!m.state.in_settings() && m.settings.IndexOf("Screen mode") == 1);
  CHECK(m.settings.reverts == 1 && m.settings.applies == 0 && !m.settings.held());
  m.Tap(kA);
  m.Tap(kLeft);
  m.Tap(kB);
  m.Tap(kA);  // Apply
  CHECK(m.settings.IndexOf("Screen mode") == 0 && m.settings.applies == 1);
  CHECK(m.state.open() && m.focus() == "settings" && m.Outputs().empty());
  // Back to the old choice is no change.
  m.Tap(kA);
  m.Tap(kRight);
  m.Tap(kLeft);
  m.Tap(kB);
  CHECK(!m.state.in_settings() && m.state.box() == State::Box::kNone);
  // Tabs.
  m.Tap(kRb);  // opens the page at the next tab
  CHECK(m.state.in_settings() && m.state.tab() == 1);
  CHECK(m.setting() == "Resolution");
  m.Tap(kLb);
  m.Tap(kLb);
  CHECK(m.state.pages()[m.state.tab()].title == "Keys");
  m.Key(VirtualKey::kE);
  CHECK(m.state.tab() == 0);
  // What needs a restart is named.
  m.Tap(kRb);
  m.Tap(kRight);
  m.Tap(kStart);  // leaves and closes, after the question
  CHECK(m.state.box() == State::Box::kApply);
  CHECK(m.state.box_text().find("Resolution") != std::string::npos);
  m.Tap(kA);
  CHECK(!m.state.open() && m.Outputs() == "resume" && m.settings.applies == 2);
  // Defaults.
  Menu d(host);
  d.Focus("settings");
  d.Tap(kA);
  d.Tap(kRb);
  d.Tap(kX);
  CHECK(d.state.pages()[1].rows[0].index == 3 && d.settings.IndexOf("Resolution") == 4);
  CHECK(d.settings.HasPendingChanges());
  CHECK(d.state.TakesKey(VirtualKey::kF5, false, false));
  // APPLY at any time, by its button, its key or the prompt: the page stays.
  Menu a(host);
  a.Focus("settings");
  a.Tap(kA);
  a.Tap(kY);
  CHECK(a.state.box() == State::Box::kNone);  // nothing to keep yet
  const auto offers = [&] {
    for (const auto& p : a.state.Prompts()) {
      if (p.button == PromptButton::kApply) {
        return true;
      }
    }
    return false;
  };
  CHECK(!offers());
  a.Tap(kLeft);
  CHECK(offers());
  a.Tap(kY);
  CHECK(a.state.box() == State::Box::kApply && a.state.focused_button() == 0);
  a.Tap(kA);
  CHECK(a.settings.applies == 1 && a.state.in_settings() && a.state.box() == State::Box::kNone);
  CHECK(!offers() && !a.state.Changed(a.state.pages()[0].rows[0]));
  a.Tap(kRight);
  a.Key(VirtualKey::kR);
  CHECK(a.state.box() == State::Box::kApply);
  a.Tap(kRight);
  a.Tap(kA);  // No
  CHECK(a.settings.reverts == 1 && a.state.in_settings() && !a.settings.HasPendingChanges());
  // Its own key closes it: with changes the question comes first, once.
  a.state.AskToClose(a.now);
  CHECK(!a.state.open());
  Menu c(host);
  c.Focus("settings");
  c.Tap(kA);
  c.Tap(kLeft);
  c.state.AskToClose(c.now);
  CHECK(c.state.open() && c.state.box() == State::Box::kApply);
  c.state.AskToClose(c.now);
  CHECK(c.state.open() && c.state.box() == State::Box::kApply);
  c.Tap(kA);
  CHECK(!c.state.open() && c.settings.applies == 1);
  // The game closes the menu meanwhile: dropped.
  d.state.Close(d.now);
  CHECK(!d.settings.held() && d.settings.applies == 0 && d.settings.IndexOf("Resolution") == 4);
}

void CheckKeys(Host& host) {
  g_part = "key bindings";
  Menu m(host);
  m.Focus("settings");
  m.Key(VirtualKey::kReturn);
  m.Key(VirtualKey::kQ);
  auto text = [&] {
    return m.state.pages()[m.state.tab()].rows[m.state.focused_setting()].choices[0];
  };
  CHECK(text() == "W");
  m.state.KeyDown(VirtualKey::kReturn, false, false, m.now);
  CHECK(m.state.capturing_key());
  m.state.KeyDown(VirtualKey::kReturn, true, false, m.now);  // its own repeats
  m.state.KeyUp(VirtualKey::kReturn);
  CHECK(m.state.capturing_key());
  m.Key(VirtualKey::kH);  // can't be bound here
  CHECK(m.state.capturing_key());
  CHECK(m.state.TakesKey(VirtualKey::kF5, false, false));
  m.Key(VirtualKey::kG);
  CHECK(!m.state.capturing_key() && text() == "G");
  m.Key(VirtualKey::kReturn);
  m.Key(VirtualKey::kEscape);
  CHECK(!m.state.capturing_key() && text() == "G" && m.state.in_settings());
  m.Key(VirtualKey::kReturn);
  m.Key(VirtualKey::kDelete);
  CHECK(text().empty());
  m.Key(VirtualKey::kReturn);
  m.state.Wheel(-1.0f);
  CHECK(text() == "WheelDown");
  m.Key(VirtualKey::kDelete);  // without choosing it first
  CHECK(text().empty());
  // By mouse: the click that starts it doesn't become the key, the next one does.
  m.Click(m.state.layout().settings_rows[1].value);
  CHECK(m.setting() == "Backward" && m.state.capturing_key());
  m.Click(m.state.layout().settings_rows[3].box);
  CHECK(m.setting() == "Backward" && text() == "LMB" && !m.state.capturing_key());
  m.Key(VirtualKey::kRight);  // left and right do nothing on a key
  CHECK(text() == "LMB");
}

// Only what lies under the pointer is lit; with keys it is the chosen one again.
void CheckLight(Host& host) {
  g_part = "light";
  Menu m(host);
  const auto lit = [&] {
    int n = 0;
    for (size_t i = 0; i < m.state.rows().size(); ++i) {
      n += m.state.row_lit(i) ? int(i) + 1 : 0;
    }
    return n;
  };
  const size_t first = m.state.focused_row();
  CHECK(lit() == int(first) + 1);
  m.MoveTo(m.state.layout().rows[3].box);
  CHECK(lit() == 4 && m.focus() == "settings");
  CHECK(m.state.PointerMove(3.0f, 3.0f));  // beside everything: drawn anew, chosen as before
  CHECK(lit() == 0 && m.focus() == "settings");
  CHECK(!m.state.PointerMove(4.0f, 3.0f));
  m.Key(VirtualKey::kDown);
  CHECK(lit() == 5 && m.focus() == "leave");
  m.Key(VirtualKey::kUp);
  m.Key(VirtualKey::kReturn);  // into the settings: their first row is lit, no row of the menu
  CHECK(lit() == 0 && m.state.setting_lit(m.state.focused_setting()));
  m.MoveTo(m.state.layout().rows[0].box);  // from there a row can be clicked, so it is lit
  CHECK(lit() == 1 && !m.state.setting_lit(m.state.focused_setting()) && m.state.in_settings());
  m.MoveTo(m.state.layout().tabs[1]);
  CHECK(lit() == 0 && m.state.tab_lit(1) && !m.state.tab_lit(0));
}

void CheckPointer(Host& host) {
  g_part = "pointer";
  Menu m(host);
  const auto row = [&](size_t i) { return m.state.layout().rows[i].box; };
  // Where the pointer rests when the menu opens changes nothing; nor does being placed.
  m.state.PointerMove(row(4).middle_x(), row(4).middle_y());
  CHECK(m.focus() == "resume");
  m.state.PointerMove(row(3).middle_x(), row(3).middle_y(), false);
  CHECK(m.focus() == "resume");
  m.state.PointerMove(row(3).middle_x() + 1, row(3).middle_y());
  CHECK(m.focus() == "settings");
  m.Show();
  // The keyboard takes over and the resting pointer doesn't take it back.
  m.Key(VirtualKey::kDown);
  m.state.PointerMove(row(3).middle_x() + 1, row(3).middle_y());
  CHECK(m.focus() == "leave");
  // With a controller in hand a bump doesn't count, a real move does.
  m.state.SetDevice(PromptDevice::kXbox, false);
  m.state.PointerMove(row(3).middle_x() + 3, row(3).middle_y());
  CHECK(m.focus() == "leave");
  m.state.PointerMove(row(3).middle_x() + 20, row(3).middle_y());
  CHECK(m.focus() == "settings");
  m.state.SetDevice(PromptDevice::kKeyboard, false);
  m.Show();
  // A value: arrows, click, wheel, drag.
  const RowBox camera = m.state.layout().rows[1];
  m.Click(camera.right);
  CHECK(m.Outputs() == "camera=1");
  m.Click(camera.left);
  CHECK(m.Outputs() == "camera=0");
  m.Click(camera.value);
  CHECK(m.Outputs() == "camera=1");
  m.state.Wheel(1.0f);
  CHECK(m.Outputs() == "camera=2");
  m.state.PointerDown(0, m.now);
  m.state.PointerMove(camera.value.x0 - 40, camera.value.middle_y());
  m.state.PointerUp(0, m.now);
  CHECK(m.Outputs() == "camera=0");
  // Pressed on one row, let go on another: nothing.
  m.MoveTo(row(0));
  m.state.PointerDown(0, m.now);
  m.state.PointerMove(row(2).middle_x(), row(2).middle_y());
  m.state.PointerUp(0, m.now);
  CHECK(m.state.open() && m.state.box() == State::Box::kNone && m.Outputs().empty());
  // The settings page: a click on a row or tab goes in; crossing the column doesn't leave.
  m.MoveTo(row(3));
  m.Click(m.state.layout().tabs[1]);
  CHECK(m.state.in_settings() && m.state.tab() == 1);
  m.Click(m.state.layout().settings_rows[1].right);
  CHECK(m.setting() == "Anti-aliasing" && m.settings.HasPendingChanges());
  m.MoveTo(row(1));
  CHECK(m.state.in_settings() && m.focus() == "settings");
  m.Click(row(2));  // asks first
  CHECK(m.state.box() == State::Box::kApply);
  m.Click(m.state.layout().buttons[0]);
  CHECK(!m.state.in_settings() && m.focus() == "restart" && m.settings.applies == 1);
  CHECK(m.state.box() == State::Box::kNone && m.state.open());
  // Prompts can be clicked.
  m.Click(m.state.layout().prompts.back().box);
  CHECK(!m.state.open() && m.Outputs() == "resume");
}

void CheckScrolling(Host& host) {
  g_part = "scrolling";
  std::vector<PauseMenuRow> rows;
  for (int i = 0; i < 30; ++i) {
    rows.push_back(Row(std::to_string(i)));
  }
  Menu m(host, rows);
  auto good = [&](const char* where) {
    const Layout& l = m.state.layout();
    const RowBox& focused = l.rows[m.state.focused_row()];
    CHECK_IN(focused.visible && focused.box.Inside(l.column), where);
    CHECK_IN(l.rows_thumb.Inside(l.rows_track) && l.rows_thumb.height() > 0, where);
    CHECK_IN(l.column.y1 <= l.footer.y0, where);
  };
  for (int i = 0; i < 29; ++i) {
    m.Key(VirtualKey::kDown);
    good("down");
  }
  CHECK(m.state.layout().rows_thumb.y1 >= m.state.layout().rows_track.y1 - 1.0f);
  for (int i = 0; i < 29; ++i) {
    m.Key(VirtualKey::kUp);
    good("up");
  }
  CHECK(m.state.layout().rows_thumb.y0 == m.state.layout().rows_track.y0);
  m.Key(VirtualKey::kUp);
  good("round");
  CHECK(m.focus() == "29");
  m.Key(VirtualKey::kHome);
  // The wheel scrolls without moving the focus; the next key brings it back into view.
  m.MoveTo(m.state.layout().rows[3].box);
  for (int i = 0; i < 50; ++i) {
    m.state.Wheel(-1.0f);
    m.Show();
  }
  CHECK(m.focus() == "3" && !m.state.layout().rows[3].visible && m.state.layout().rows[29].visible);
  m.Key(VirtualKey::kDown);
  good("back");
  CHECK(m.focus() == "4");
  // No bar when everything fits.
  Menu few(host);
  CHECK(few.state.layout().rows_track.width() == 0.0f);
}

void CheckFade(Host& host) {
  g_part = "fade";
  Menu m(host);
  State& s = m.state;
  s.Close(m.now);
  m.Wait(0.5);
  CHECK(!s.animating(m.now) && s.Presence(m.now) == 0.0f);
  s.Open(Rows(), true, m.now);
  CHECK(s.Presence(m.now) == 0.0f && s.animating(m.now));
  float last = 0.0f;
  for (int i = 1; i <= 12; ++i) {
    m.now += 0.01;
    CHECK(s.Tick(m.now));
    CHECK(s.Presence(m.now) >= last);
    last = s.Presence(m.now);
  }
  m.now += 0.01;
  s.Tick(m.now);
  CHECK(s.Presence(m.now) == 1.0f && !s.animating(m.now));
  CHECK(!s.Tick(m.now + 0.1));  // nothing to repaint any more
  // Closed half way in: out from where it was.
  s.Close(m.now);
  m.Wait(0.2);
  s.Open(Rows(), true, m.now);
  m.now += 0.05;
  s.Tick(m.now);
  const float half = s.Presence(m.now);
  s.Close(m.now);
  CHECK(std::abs(s.Presence(m.now) - half) < 0.01f);
  m.Wait(0.2);
  CHECK(!s.visible());
  // No motion asked for.
  s.Open(Rows(), false, m.now);
  CHECK(s.Presence(m.now) == 1.0f && !s.animating(m.now) && !s.Tick(m.now));
  s.Close(m.now);
  s.Tick(m.now);
  CHECK(!s.visible());
}

void CheckPrompts() {
  g_part = "prompts";
  auto text = [](PromptDevice device, PromptButton button, bool by_label = false) {
    std::string out;
    for (const auto& g : PromptGlyphs(device, button, by_label)) {
      out += g.text;
    }
    return out;
  };
  CHECK(text(PromptDevice::kXbox, PromptButton::kAccept) == "A");
  CHECK(text(PromptDevice::kNintendo, PromptButton::kAccept) == "B");  // the same place
  CHECK(text(PromptDevice::kNintendo, PromptButton::kAccept, true) == "A");
  CHECK(text(PromptDevice::kNintendo, PromptButton::kBack) == "A");
  CHECK(text(PromptDevice::kPlayStation, PromptButton::kPage) == "L1R1");
  CHECK(PromptGlyphs(PromptDevice::kPlayStation, PromptButton::kAccept, false)[0].shape ==
        PromptGlyph::Shape::kCross);
  for (int d = 0; d < 5; ++d) {
    for (int b = 0; b < 5; ++b) {
      CHECK(!PromptGlyphs(PromptDevice(d), PromptButton(b), false).empty());
    }
  }
}

// Texts, on their own: every letter one size wide.
void CheckFitting() {
  g_part = "fitting";
  struct : TextMeasure {
    float Width(std::string_view text, float size, Face) const override {
      float n = 0;
      for (const char c : text) {
        n += (uint8_t(c) & 0xC0) != 0x80;  // characters, not bytes
      }
      return n * size;
    }
  } m;
  FittedLine line = FitLine(m, "Resume", 10, 100);
  CHECK(line.text == "Resume" && line.size == 10);
  line = FitLine(m, "Resume now!!", 10, 100);
  CHECK(line.text == "Resume now!!" && line.size < 10 && line.width <= 100);
  line = FitLine(m, "Resume the match on centre court", 10, 100);
  CHECK(line.text == "Resume the..." && line.width <= 100.0f);
  line = FitLine(m, "ÄÖÜÄÖÜÄÖÜÄÖÜÄÖÜÄÖÜ", 10, 72);
  CHECK(line.text == "ÄÖÜÄÖÜÄ..." && line.width <= 72.0f);
  FittedText text = FitText(m, "one two three four", 10, 90, 100);
  CHECK(text.lines.size() == 3 && text.lines[0] == "one two" && text.size == 10);
  text = FitText(m, "one two three four five six seven eight", 10, 90, 25);
  CHECK(text.height <= 25.5f && text.lines.back().ends_with("..."));
  text = FitText(m, "Donaudampfschifffahrtsgesellschaft", 10, 90, 100);
  CHECK(text.lines.size() > 1);
  for (const std::string& l : text.lines) {
    CHECK(m.Width(l, text.size, Face::kHelp) <= 90.0f);
  }
  text = FitText(m, "first\nsecond", 10, 200, 100);
  CHECK(text.lines.size() == 2);
  text = FitText(m, "", 10, 200, 100);
  CHECK(text.lines.size() == 1);
}

void CheckRow(const RowBox& row, const Rect& in, const std::string& where) {
  if (!row.visible) {
    return;
  }
  CHECK_IN(row.box.Inside(in), where);
  CHECK_IN(row.label.width() > 0 && row.label_text.width <= row.label.width() + 0.5f, where);
  if (row.has_value) {
    CHECK_IN(row.label.x1 <= row.left.x0 && row.right.x1 <= row.box.x1, where);
    CHECK_IN(row.value_text.width <= row.value.width() + 0.5f, where);
  }
  if (!row.tag_text.text.empty()) {
    CHECK_IN(row.label_text.width + row.tag_text.width <= row.label.width(), where);
  }
}

// Every style at many sizes, with usual and overlong texts: everything inside its box and the
// window, nothing over anything else, texts big enough to read.
void CheckLayouts(Host& host) {
  g_part = "layout";
  static constexpr int kSizes[][2] = {{1280, 800},  {1280, 720},  {1920, 1080}, {1920, 1200},
                                      {2560, 1080}, {3440, 1440}, {5120, 1440}, {3840, 2160},
                                      {1024, 768},  {1600, 1200}, {800, 600},   {640, 360}};
  for (const Game& game : Games()) {
    for (const auto& size : kSizes) {
      for (int scene = 0; scene < 6; ++scene) {
        const bool longer = scene >= 3;
        Menu m(host, longer ? LongRows() : game.rows, game.style, longer);
        m.width = size[0];
        m.height = size[1];
        m.Show();
        const std::string where = game.id + " " + std::to_string(size[0]) + "x" +
                                  std::to_string(size[1]) + " scene " + std::to_string(scene);
        auto look = [&] {
          const Layout& l = m.state.layout();
          CHECK_IN(l.title.Inside(l.window) && l.footer.Inside(l.window), where);
          const float title_x = game.style.layout.title_x * l.scale;
          CHECK_IN(l.title_text.width + title_x <= l.title.width() + 0.5f, where);
          CHECK_IN(l.panel.width() <= 0 || l.panel.y0 >= l.title.y1 || l.panel.x0 >= l.title.x1,
                   where);
          CHECK_IN(l.content.width() <= l.window.height() * 16.0f / 9.0f + 1.0f, where);
          CHECK_IN(l.column.Inside(l.content) && l.column.y1 <= l.footer.y0, where);
          CHECK_IN(l.title.y1 <= l.column.y0, where);
          Rect shifted = l.column;
          shifted.x1 += game.style.layout.focused_shift * l.scale + 1.0f;
          for (const RowBox& row : l.rows) {
            CheckRow(row, shifted, where);
          }
          if (l.panel.width() > 0) {
            CHECK_IN(
                l.panel.Inside(l.content) && l.panel.x0 >= shifted.x1 && l.panel.y1 <= l.footer.y0,
                where);
            CHECK_IN(l.help.Inside(l.panel), where);
            CHECK_IN(l.help_text.height <= l.help.height() + 1.0f, where);
            for (const std::string& line : l.help_text.lines) {
              CHECK_IN(
                  m.painter.Width(line, l.help_text.size, Face::kHelp) <= l.help.width() + 0.5f,
                  where);
            }
          }
          for (const RowBox& row : l.settings_rows) {
            CheckRow(row, l.panel, where);
            CHECK_IN(
                !row.visible || (row.box.y0 >= l.tabs_bar.y1 && row.box.y1 <= l.settings_help.y0),
                where);
          }
          for (size_t i = 0; i < l.tabs.size(); ++i) {
            CHECK_IN(l.tabs[i].Inside(l.tabs_bar) && l.tab_texts[i].width <= l.tabs[i].width(),
                     where);
            CHECK_IN(i == 0 || l.tabs[i].x0 >= l.tabs[i - 1].x1, where);
          }
          if (l.box_up) {
            CHECK_IN(l.box.Inside(l.window) && l.box_title.Inside(l.box) &&
                         l.box_text_area.Inside(l.box) && l.box_text_area.y1 < l.buttons[0].y0,
                     where);
            CHECK_IN(l.buttons[0].Inside(l.box) && l.buttons[1].Inside(l.box) &&
                         l.buttons[0].x1 < l.buttons[1].x0,
                     where);
            CHECK_IN(l.box_title_text.width <= l.box_title.width() + 0.5f, where);
          }
          for (const auto& prompt : l.prompts) {
            CHECK_IN(prompt.box.x0 >= l.content.x0 && prompt.box.x1 <= l.content.x1, where);
          }
          // Seven inches at 1280 x 800: capitals of 13 pixels and more, tags of 9.
          if (size[0] == 1280 && !longer) {
            CHECK_IN(l.help_text.size >= 12.5f && l.footer_text_size >= 13.0f,
                     where + " " + std::to_string(l.help_text.size) + " " +
                         std::to_string(l.footer_text_size));
            for (const RowBox& row : l.rows) {
              CHECK_IN(!row.visible || row.label_text.size >= 14.5f,
                       where + " " + row.label_text.text);
            }
          }
        };
        look();
        const int part = scene % 3;
        if (part == 1) {
          while (!m.state.shows_settings()) {
            m.Key(VirtualKey::kDown);
          }
          m.Key(VirtualKey::kReturn);
          for (size_t tab = 0; tab < m.state.pages().size(); ++tab) {
            look();
            m.Key(VirtualKey::kEnd);
            look();
            m.Key(VirtualKey::kE);
          }
        } else if (part == 2) {
          while (m.state.rows()[m.state.focused_row()].confirm.empty()) {
            m.Key(VirtualKey::kDown);
            look();
          }
          m.Key(VirtualKey::kReturn);
          CHECK_IN(m.state.layout().box_up, where);
          look();
        }
        // 16-bit indices: one draw list can't hold more.
        const int vertices = host.Frame(m.state, m.painter, m.width, m.height, m.now);
        CHECK_IN(vertices < 60000, where + " vertices " + std::to_string(vertices));
      }
    }
  }
}

// Stand-ins for SettingsModel: one that applies at once, one that holds changes itself.
struct PlainModel {
  struct Row {
    std::string key;
    std::vector<std::string> choices;
    int index = 0;
  };
  std::vector<Row> rows = {{"size", {"720", "1080", "2160"}, 1}, {"sync", {"Off", "On"}, 0}};
  std::vector<std::string> chosen;
  int saved = 0;

  std::vector<Row> Rows() const { return rows; }
  std::vector<Row> DefaultRows() const {
    auto out = rows;
    out[0].index = 0;
    out[1].index = 0;
    return out;
  }
  bool Choose(std::string_view key, int index) {
    for (Row& row : rows) {
      if (row.key == key) {
        row.index = index;
        chosen.push_back(row.key);
        return true;
      }
    }
    return false;
  }
  void RestoreDefaults() { rows = DefaultRows(); }
  void SaveAll() { ++saved; }
};

struct HoldingModel : PlainModel {
  std::vector<Row> applied;
  bool held = false;
  int applies = 0;

  void HoldChanges(bool hold) {
    held = hold;
    applied = rows;
  }
  bool HasPendingChanges() const { return held && chosen.size() > 0; }
  void ApplyChanges() {
    ++applies;
    chosen.clear();
    applied = rows;
  }
  void RevertChanges() {
    rows = applied;
    chosen.clear();
  }
};

// Settings wait for Apply with either kind of model.
void CheckPending() {
  g_part = "pending settings";
  PlainModel plain;
  PendingModel<PlainModel> menu(&plain);
  menu.Hold(true);
  CHECK(!menu.HasChanges());
  menu.Choose("sync", 1);
  menu.Choose("size", 2);
  CHECK(menu.HasChanges() && menu.Rows()[0].index == 2 && menu.Rows()[1].index == 1);
  CHECK(plain.chosen.empty() && plain.rows[0].index == 1);
  menu.Choose("size", 1);  // back to what it was: no change left there
  menu.Choose("sync", 0);
  CHECK(!menu.HasChanges());
  menu.Choose("size", 2);
  menu.Revert();
  CHECK(!menu.HasChanges() && menu.Rows()[0].index == 1 && plain.chosen.empty());
  menu.Apply();
  CHECK(plain.saved == 0);  // nothing to do
  menu.Choose("sync", 1);
  menu.Choose("size", 2);
  menu.Apply();
  CHECK(plain.chosen == (std::vector<std::string>{"size", "sync"}));  // in the model's order
  CHECK(plain.rows[0].index == 2 && plain.rows[1].index == 1 && plain.saved == 1);
  CHECK(!menu.HasChanges());
  menu.RestoreDefaults();
  CHECK(menu.HasChanges() && menu.Rows()[0].index == 0 && plain.rows[0].index == 2);
  menu.Hold(false);
  CHECK(!menu.HasChanges() && plain.rows[0].index == 2);

  HoldingModel holding;
  PendingModel<HoldingModel> other(&holding);
  other.Hold(true);
  other.Choose("size", 2);
  CHECK(holding.held && holding.rows[0].index == 2 && other.HasChanges());
  other.Revert();
  CHECK(holding.rows[0].index == 1 && !other.HasChanges());
  other.Choose("size", 0);
  other.Apply();
  CHECK(holding.applies == 1 && holding.saved == 0 && holding.rows[0].index == 0);
}

}  // namespace

int RunChecks(Host& host) {
  CheckPending();
  CheckFitting();
  CheckPrompts();
  CheckFocus(host);
  CheckValues(host);
  CheckClosing(host);
  CheckQuestion(host);
  CheckHeld(host);
  CheckRepeat(host);
  CheckSettings(host);
  CheckKeys(host);
  CheckPointer(host);
  CheckLight(host);
  CheckScrolling(host);
  CheckFade(host);
  CheckLayouts(host);
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  return g_failed;
}
