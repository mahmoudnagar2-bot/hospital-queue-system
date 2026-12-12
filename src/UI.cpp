// UI.cpp
#include "UI.h"

#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace ui {

static bool g_colors = false;

void init() {
#ifdef _WIN32
    // Turn on ANSI colors in the Windows console (Windows 10 and later).
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (out != INVALID_HANDLE_VALUE && GetConsoleMode(out, &mode)) {
        const DWORD kVirtualTerminal = 0x0004;  // ENABLE_VIRTUAL_TERMINAL_PROCESSING
        if (SetConsoleMode(out, mode | kVirtualTerminal)) g_colors = true;
    }
#else
    g_colors = (isatty(STDOUT_FILENO) != 0);
    if (std::getenv("HOSPITAL_FORCE_COLOR") != nullptr) g_colors = true;  // for demos
#endif
}

bool colorsOn() { return g_colors; }

std::string paint(const std::string& text, const char* code) {
    if (!g_colors) return text;
    return std::string("\x1b[") + code + "m" + text + "\x1b[0m";
}

void clearScreen() {
    if (g_colors) std::cout << "\x1b[2J\x1b[H";
}

void pauseForEnter() {
    if (!g_colors) return;  // not interactive: do not wait
    std::cout << "\n" << paint("Press Enter to return to the menu...", kDim);
    std::string ignored;
    std::getline(std::cin, ignored);
}

void success(const std::string& message) {
    std::cout << paint("[OK] ", kGreen) << message << "\n";
}

void error(const std::string& message) {
    std::cout << paint("[Error] ", kRed) << message << "\n";
}

void info(const std::string& message) {
    std::cout << paint("[Info] ", kCyan) << message << "\n";
}

void warning(const std::string& message) {
    std::cout << paint("[Warning] ", kYellow) << message << "\n";
}

void title(const std::string& text) {
    std::cout << paint(text, kBold) << "\n"
              << paint(std::string(text.size(), '='), kCyan) << "\n";
}

std::string pad(const std::string& text, std::size_t width) {
    if (text.size() >= width) return text;
    return text + std::string(width - text.size(), ' ');
}

std::string cut(const std::string& text, std::size_t width) {
    if (text.size() <= width) return text;
    if (width < 3) return text.substr(0, width);
    return text.substr(0, width - 2) + "..";
}

void hline(const std::vector<int>& widths) {
    std::cout << "+";
    for (int w : widths) std::cout << std::string(static_cast<std::size_t>(w) + 2, '-') << "+";
    std::cout << "\n";
}

}  // namespace ui
