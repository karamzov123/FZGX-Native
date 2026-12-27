#include "first_start.hpp"
#include "lobby_page.hpp"
#include "menu.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <aurora/imgui.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace lobby_page {
std::string address, code;
namespace {
enum Row { ROW_HOST, ROW_ADDRESS, ROW_CODE, ROW_JOIN, ROW_START, ROW_COPY, ROW_BACK };
const char* const kKeys[] = {"1234567890", "abcdefghij", "klmnopqrst", "uvwxyz.-:_"};
constexpr int kColumns = 10, kLetterRows = 4;
enum { PASTE, ERASE, DONE, WORDS };     // the row below the letters
const char* const kWords[WORDS] = {"Paste", "Delete", "Done"};

int s_row;
std::string* s_typing;                  // the letters on the screen write here, when they are shown
int s_key_x, s_key_y;
Action s_action;
View s_view{true, false, false, {}, {}};
Uint64 s_copied;

std::vector<Row> rows() {
  if (s_view.first) return {ROW_HOST, ROW_ADDRESS, ROW_CODE, ROW_JOIN, ROW_BACK};
  if (s_view.hosting) return {ROW_START, ROW_COPY, ROW_BACK};
  return {ROW_BACK};
}
Row chosen() {
  const auto all = rows();
  s_row = std::clamp(s_row, 0, int(all.size()) - 1);
  return all[s_row];
}
bool possible(Row row) { return row == ROW_JOIN ? !address.empty() && !code.empty() : row != ROW_START || s_view.can_start; }
std::string* text_of(Row row) { return row == ROW_ADDRESS ? &address : row == ROW_CODE ? &code : nullptr; }

void type(std::string& to, const char* text) {
  for (; *text; ++text)
    if (*text > ' ' && *text < 127 && to.size() < (&to == &code ? 16u : 200u)) to += *text;
}
void erase(std::string& from) { if (!from.empty()) from.pop_back(); }
void paste(std::string& to) {
  char* const text = SDL_GetClipboardText();
  if (!text) return;
  // An invitation has both, with a space between them.
  std::string first = text;
  SDL_free(text);
  while (!first.empty() && std::isspace(static_cast<unsigned char>(first.back()))) first.pop_back();
  const size_t space = first.find(' ');
  if (space == std::string::npos) return to.clear(), type(to, first.c_str());
  address.clear(), type(address, first.substr(0, space).c_str());
  code.clear(), type(code, first.substr(space + 1).c_str());
}

void press() {
  const Row row = chosen();
  if (std::string* const text = text_of(row)) s_typing = text, s_key_x = s_key_y = 0;
  else if (row == ROW_COPY) { if (SDL_SetClipboardText(s_view.invitation.c_str())) s_copied = SDL_GetTicks(); }
  else if (possible(row)) s_action = row == ROW_HOST ? HOST : row == ROW_JOIN ? JOIN : row == ROW_START ? START : BACK;
}
void done() { s_typing = nullptr, ++s_row; }
void press_key() {
  if (s_key_y < kLetterRows) { const char letter[] = {kKeys[s_key_y][s_key_x], 0}; return type(*s_typing, letter); }
  const int word = s_key_x * WORDS / kColumns;
  if (word == PASTE) paste(*s_typing);
  else if (word == ERASE) erase(*s_typing);
  else done();
}
void move(int x, int y) {
  if (!s_typing) { s_row = (chosen(), s_row + y + int(rows().size())) % int(rows().size()); return; }
  s_key_y = (s_key_y + y + kLetterRows + 1) % (kLetterRows + 1);
  if (s_key_y < kLetterRows) s_key_x = (s_key_x + x + kColumns) % kColumns;
  else if (x) s_key_x = ((s_key_x * WORDS / kColumns + x + WORDS) % WORDS) * kColumns / WORDS + 1;
}
void back() {
  if (s_typing) s_typing = nullptr;
  else s_action = BACK;
}

std::string last_file() {
  return data_folder() + "last_host.txt";
}
} // namespace

void open() {
  if (!address.empty()) return;
  if (FILE* f = std::fopen(last_file().c_str(), "r")) {
    char text[256] = {};
    std::fread(text, 1, sizeof text - 1, f);
    std::fclose(f);
    type(address, text);
  }
}
void remember_address() {
  if (FILE* f = std::fopen(last_file().c_str(), "w")) std::fprintf(f, "%s\n", address.c_str()), std::fclose(f);
}

void event(const SDL_Event& e) {
  std::string* const text = !s_view.first ? nullptr : s_typing ? s_typing : text_of(chosen());
  if (e.type == SDL_EVENT_TEXT_INPUT && text) type(*text, e.text.text);
  if (e.type != SDL_EVENT_KEY_DOWN) return;
  switch (e.key.scancode) {
  case SDL_SCANCODE_UP: move(0, -1); break;
  case SDL_SCANCODE_DOWN: move(0, 1); break;
  case SDL_SCANCODE_LEFT: move(-1, 0); break;
  case SDL_SCANCODE_RIGHT: move(1, 0); break;
  case SDL_SCANCODE_BACKSPACE: if (text) erase(*text); break;
  case SDL_SCANCODE_ESCAPE: if (!e.key.repeat) back(); break;
  case SDL_SCANCODE_RETURN:
  case SDL_SCANCODE_KP_ENTER:
    if (e.key.repeat) break;
    if (text) done();           // who types needs no letters on the screen
    else press();
    break;
  default: if (text && e.key.key == SDLK_V && (e.key.mod & SDL_KMOD_CTRL)) paste(*text);
  }
}

void pads(const PADStatus* four) {
  static menu::Repeat repeat;
  // The keyboard is controller 1 as well, but here its letters are letters: event() has them.
  int count = 0;
  const bool* const keys = SDL_GetKeyboardState(&count);
  const bool typing = std::any_of(keys, keys + count, [](bool down) { return down; });
  const u16 now = repeat.presses(typing ? 0 : menu::held_buttons(four));
  if (now & PAD_BUTTON_UP) move(0, -1);
  else if (now & PAD_BUTTON_DOWN) move(0, 1);
  else if (now & PAD_BUTTON_LEFT) move(-1, 0);
  else if (now & PAD_BUTTON_RIGHT) move(1, 0);
  else if (now & PAD_BUTTON_A) s_typing ? press_key() : press();
  else if (now & PAD_BUTTON_B) s_typing && !s_typing->empty() ? erase(*s_typing) : back();
  else if (now & PAD_BUTTON_START) {
    if (s_typing) done();
    else if (s_view.can_start) s_action = START;
    else press();
  }
}

Action draw(const View& view) {
  if (view.first != s_view.first || view.hosting != s_view.hosting) s_row = 0, s_typing = nullptr;
  s_view = view;
  if (!ImGui::GetCurrentContext() || !ImGui::GetFrameCount()) return std::exchange(s_action, NOTHING);
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  const float unit = std::min(size.y / 720.f, size.x / 920.f);
  menu::text_size(22 * unit);
  ImGui::SetNextWindowPos({size.x / 2, size.y / 2}, 0, {0.5f, 0.5f});
  ImGui::SetNextWindowSize({700 * unit, 0});
  ImGui::Begin("Online play", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
  ImGui::PushTextWrapPos();
  for (const std::string& line : view.lines) ImGui::TextUnformatted(line.c_str());
  ImGui::Separator();
  const float right = ImGui::GetContentRegionMax().x - 8 * unit;
  const Row now = chosen();
  const auto all = rows();
  for (int i = 0; i < int(all.size()); ++i) {
    const char* const names[] = {"Host a game", "Address of the host", "Join code", "Join", "Start the game", s_copied && SDL_GetTicks() - s_copied < 3000 ? "Copied: send it to your friends" : "Copy the invitation", "Back"};
    const bool dim = !possible(all[i]);
    if (ImGui::Selectable(("##" + std::to_string(i)).c_str(), all[i] == now, ImGuiSelectableFlags_AllowOverlap)) s_row = i, s_typing = nullptr, press();
    if (dim) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::SameLine(8 * unit);
    ImGui::TextUnformatted(names[all[i]]);
    if (dim) ImGui::PopStyleColor();
    const std::string* const text = text_of(all[i]);
    if (!text) continue;
    std::string shown = text->size() > 34 ? "..." + text->substr(text->size() - 31) : *text;
    if (all[i] == now) shown += SDL_GetTicks() / 500 % 2 ? "_" : " ";
    else if (shown.empty()) shown = "-";
    ImGui::SameLine(right - ImGui::CalcTextSize(shown.c_str()).x);
    ImGui::TextUnformatted(shown.c_str());
  }
  if (s_typing) {
    ImGui::Separator();
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0.5f, 0.5f});
    const float left = ImGui::GetStyle().WindowPadding.x, width = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
    for (int y = 0; y <= kLetterRows && s_typing; ++y) {
      const int count = y < kLetterRows ? kColumns : WORDS;
      for (int x = 0; x < count && s_typing; ++x) {
        const char letter[] = {y < kLetterRows ? kKeys[y][x] : ' ', 0};
        const bool here = y == s_key_y && x == (y < kLetterRows ? s_key_x : s_key_x * WORDS / kColumns);
        if (x) ImGui::SameLine(left + width / count * x);
        if (ImGui::Selectable(y < kLetterRows ? letter : kWords[x], here, 0, {width / count - gap, 0}))
          s_key_y = y, s_key_x = y < kLetterRows ? x : x * kColumns / WORDS + 1, press_key();
      }
    }
    ImGui::PopStyleVar();
  }
  ImGui::Separator();
  ImGui::TextDisabled("%s", s_typing ? "A: type. B: delete. Start: done. Or use a keyboard." : "Up, down: choose. A or Enter: go on. B or Esc: back.");
  ImGui::PopTextWrapPos();
  ImGui::End();
  return std::exchange(s_action, NOTHING);
}
} // namespace lobby_page
