// UI.h
// Small console helpers: colors, messages, table lines, padding.
// Colors use ANSI escape codes. They are turned on only when the output is a
// real terminal (so redirected output and automated tests stay plain text).
#pragma once

#include <string>
#include <vector>

namespace ui {

// ANSI color codes (used with paint()).
inline constexpr const char* kGreen  = "32";
inline constexpr const char* kRed    = "31";
inline constexpr const char* kYellow = "33";
inline constexpr const char* kCyan   = "36";
inline constexpr const char* kBold   = "1";
inline constexpr const char* kDim    = "90";

void init();                 // call once at program start
bool colorsOn();             // true when running in an interactive console

std::string paint(const std::string& text, const char* code);

void clearScreen();          // only when interactive
void pauseForEnter();        // "Press Enter..." only when interactive

// Status messages: [OK] green, [Error] red, [Info] cyan, [Warning] yellow
void success(const std::string& message);
void error(const std::string& message);
void info(const std::string& message);
void warning(const std::string& message);

void title(const std::string& text);   // section heading with underline

// Table helpers
std::string pad(const std::string& text, std::size_t width);  // left aligned
std::string cut(const std::string& text, std::size_t width);  // shorten with ".."
void hline(const std::vector<int>& widths);                   // +----+----+

}  // namespace ui
