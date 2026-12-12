// Patient.cpp
#include "Patient.h"
#include "UI.h"

#include <cctype>
#include <vector>
#include <iostream>

std::string statusToString(PatientStatus status) {
    switch (status) {
        case PatientStatus::Registered: return "Registered";
        case PatientStatus::Waiting:    return "Waiting";
        case PatientStatus::Called:     return "Called";
    }
    return "Unknown";
}

std::string trim(const std::string& text) {
    std::size_t first = 0;
    while (first < text.size() &&
           std::isspace(static_cast<unsigned char>(text[first]))) {
        ++first;
    }
    std::size_t last = text.size();
    while (last > first &&
           std::isspace(static_cast<unsigned char>(text[last - 1]))) {
        --last;
    }
    return text.substr(first, last - first);
}

bool isValidId(int id) { return id > 0; }

bool isValidName(const std::string& name) {
    std::string t = trim(name);
    return !t.empty() && t.size() <= 100;
}

bool isValidAge(int age) { return age >= 0 && age <= 120; }

bool isValidPhone(const std::string& phone) {
    std::size_t start = 0;
    if (!phone.empty() && phone[0] == '+') start = 1;  // allow leading '+'
    std::size_t digits = phone.size() - start;
    if (digits < 10 || digits > 15) return false;
    for (std::size_t i = start; i < phone.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(phone[i]))) return false;
    }
    return true;
}

bool isValidDiagnosis(const std::string& d) {
    std::string t = trim(d);
    return !t.empty() && t.size() <= 100;
}

// Colors the status text: Registered = cyan, Waiting = yellow, Called = green.
static std::string coloredStatus(PatientStatus status, std::size_t width) {
    std::string text = ui::pad(statusToString(status), width);
    switch (status) {
        case PatientStatus::Registered: return ui::paint(text, ui::kCyan);
        case PatientStatus::Waiting:    return ui::paint(text, ui::kYellow);
        case PatientStatus::Called:     return ui::paint(text, ui::kGreen);
    }
    return text;
}

// Column widths of the patients table: ID, Name, Age, Phone, Diagnosis, Status
static const std::vector<int> kColumns = {6, 16, 4, 16, 14, 10};

void printPatientDetails(const Patient& p) {
    auto label = [](const std::string& text) {
        return ui::paint(text, ui::kCyan);
    };
    std::cout << "  " << label("ID        :") << " " << p.id << "\n"
              << "  " << label("Name      :") << " " << p.name << "\n"
              << "  " << label("Age       :") << " " << p.age << "\n"
              << "  " << label("Phone     :") << " " << p.phone << "\n"
              << "  " << label("Diagnosis :") << " " << p.diagnosis << "\n"
              << "  " << label("Status    :") << " "
              << coloredStatus(p.status, 0) << "\n";
}

void printTableHeader() {
    ui::hline(kColumns);
    std::cout << "| " << ui::paint(ui::pad("ID", kColumns[0]), ui::kBold)
              << " | " << ui::paint(ui::pad("Name", kColumns[1]), ui::kBold)
              << " | " << ui::paint(ui::pad("Age", kColumns[2]), ui::kBold)
              << " | " << ui::paint(ui::pad("Phone", kColumns[3]), ui::kBold)
              << " | " << ui::paint(ui::pad("Diagnosis", kColumns[4]), ui::kBold)
              << " | " << ui::paint(ui::pad("Status", kColumns[5]), ui::kBold)
              << " |\n";
    ui::hline(kColumns);
}

void printPatientRow(const Patient& p) {
    std::cout << "| " << ui::pad(std::to_string(p.id), kColumns[0])
              << " | " << ui::pad(ui::cut(p.name, kColumns[1]), kColumns[1])
              << " | " << ui::pad(std::to_string(p.age), kColumns[2])
              << " | " << ui::pad(ui::cut(p.phone, kColumns[3]), kColumns[3])
              << " | " << ui::pad(ui::cut(p.diagnosis, kColumns[4]), kColumns[4])
              << " | " << coloredStatus(p.status, kColumns[5])
              << " |\n";
}

void printTableFooter() {
    ui::hline(kColumns);
}
