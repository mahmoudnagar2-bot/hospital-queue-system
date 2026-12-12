// Patient.h
// Patient record + small helpers (validation, printing).
#pragma once

#include <string>

// Lifecycle of a patient:
//   Registered -> Waiting -> Called   (a Called patient may be queued again)
enum class PatientStatus {
    Registered,  // has a file, not in the waiting queue
    Waiting,     // currently inside the waiting queue
    Called       // was called by the doctor
};

struct Patient {
    int id = 0;
    std::string name;
    int age = 0;
    std::string phone;
    std::string diagnosis;
    PatientStatus status = PatientStatus::Registered;
    int  doctorId = 0;     // doctor whose queue he is in (or was called by); 0 = none
    int  ticket   = 0;     // ticket number inside that doctor's queue
    bool online   = false; // true when he booked from the public page
};

// ---- helpers ----
std::string statusToString(PatientStatus status);
std::string trim(const std::string& text);

// ---- validation ----
bool isValidId(int id);                       // id > 0
bool isValidName(const std::string& name);    // not empty, <= 100 bytes
bool isValidAge(int age);                     // 0..120
bool isValidPhone(const std::string& phone);  // optional '+', then 10..15 digits
bool isValidDiagnosis(const std::string& d);  // not empty, <= 100 chars

// ---- printing ----
void printPatientDetails(const Patient& p);   // multi-line card
void printTableHeader();                      // top border + column titles
void printPatientRow(const Patient& p);       // one table row
void printTableFooter();                      // closing line of the table
