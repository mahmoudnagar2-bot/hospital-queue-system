// LinkedList.h
// Singly linked list that stores the patient files (the "hospital archive").
// Built manually with nodes and pointers - no std::list / std::vector.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Patient.h"

struct ListNode {
    Patient   data;
    ListNode* next;

    explicit ListNode(const Patient& p) : data(p), next(nullptr) {}
};

class PatientList {
public:
    PatientList();
    ~PatientList();

    // The list owns raw pointers, so copying is forbidden (avoids double delete).
    PatientList(const PatientList&) = delete;
    PatientList& operator=(const PatientList&) = delete;

    bool add(const Patient& p);            // O(1)  - false if ID already exists
    Patient* search(int id);               // O(n)  - nullptr if not found
    const Patient* search(int id) const;   // O(n)
    bool remove(int id);                   // O(n)  - false if not found
    Patient* searchByPhone(const std::string& phone);              // O(n)
    const Patient* searchByPhone(const std::string& phone) const;  // O(n)
    void forEach(const std::function<void(Patient&)>& fn);         // O(n) visit every node
    void forEachConst(const std::function<void(const Patient&)>& fn) const;  // O(n)
    void clear();                          // O(n) delete every node
    void displayAll() const;               // O(n)
    std::vector<Patient> toVector() const; // O(n) - copy of all patients, head to tail (used by the web API)
    bool isEmpty() const;                  // O(1)
    int  size() const;                     // O(1)

private:
    ListNode* head_;
    ListNode* tail_;   // lets us append in O(1)
    int       count_;
};
