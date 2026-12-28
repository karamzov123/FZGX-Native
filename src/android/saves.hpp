#pragma once
#include <filesystem>
namespace android {
constexpr const char* kSavesNote = "saves-moved.txt";           // in the old folder, once everything is in the new one
bool saves_moved(const std::filesystem::path& from);
// Copies card_a, card_b and mods-saves, and leaves the old ones. It replaces nothing. All or none: false when the old ones still count.
bool move_saves(const std::filesystem::path& from, const std::filesystem::path& to);
} // namespace android
