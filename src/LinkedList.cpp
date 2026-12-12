// LinkedList.cpp
#include "LinkedList.h"

#include <iostream>

PatientList::PatientList() : head_(nullptr), tail_(nullptr), count_(0) {}

PatientList::~PatientList() { clear(); }

void PatientList::clear() {
    ListNode* current = head_;
    while (current != nullptr) {
        ListNode* nextNode = current->next;
        delete current;
        current = nextNode;
    }
    head_ = tail_ = nullptr;
    count_ = 0;
}

Patient* PatientList::searchByPhone(const std::string& phone) {
    for (ListNode* cur = head_; cur != nullptr; cur = cur->next) {
        if (cur->data.phone == phone) return &cur->data;
    }
    return nullptr;
}

const Patient* PatientList::searchByPhone(const std::string& phone) const {
    for (const ListNode* cur = head_; cur != nullptr; cur = cur->next) {
        if (cur->data.phone == phone) return &cur->data;
    }
    return nullptr;
}

void PatientList::forEach(const std::function<void(Patient&)>& fn) {
    for (ListNode* cur = head_; cur != nullptr; cur = cur->next) fn(cur->data);
}

void PatientList::forEachConst(const std::function<void(const Patient&)>& fn) const {
    for (const ListNode* cur = head_; cur != nullptr; cur = cur->next) fn(cur->data);
}

bool PatientList::add(const Patient& p) {
    if (search(p.id) != nullptr) return false;  // IDs must be unique

    ListNode* node = new ListNode(p);
    if (head_ == nullptr) {          // empty list
        head_ = tail_ = node;
    } else {                         // append after the tail
        tail_->next = node;
        tail_ = node;
    }
    ++count_;
    return true;
}

Patient* PatientList::search(int id) {
    for (ListNode* cur = head_; cur != nullptr; cur = cur->next) {
        if (cur->data.id == id) return &cur->data;
    }
    return nullptr;
}

const Patient* PatientList::search(int id) const {
    for (const ListNode* cur = head_; cur != nullptr; cur = cur->next) {
        if (cur->data.id == id) return &cur->data;
    }
    return nullptr;
}

bool PatientList::remove(int id) {
    ListNode* prev = nullptr;
    ListNode* cur  = head_;

    while (cur != nullptr && cur->data.id != id) {
        prev = cur;
        cur  = cur->next;
    }
    if (cur == nullptr) return false;   // not found

    if (prev == nullptr) {              // deleting the head
        head_ = cur->next;
    } else {                            // deleting a middle/last node
        prev->next = cur->next;
    }
    if (cur == tail_) tail_ = prev;     // keep tail valid

    delete cur;
    --count_;
    return true;
}

void PatientList::displayAll() const {
    printTableHeader();
    for (const ListNode* cur = head_; cur != nullptr; cur = cur->next) {
        printPatientRow(cur->data);
    }
    printTableFooter();
    std::cout << "Total patients: " << count_ << "\n";
}

std::vector<Patient> PatientList::toVector() const {
    std::vector<Patient> all;
    for (const ListNode* cur = head_; cur != nullptr; cur = cur->next) {
        all.push_back(cur->data);
    }
    return all;
}

bool PatientList::isEmpty() const { return head_ == nullptr; }

int PatientList::size() const { return count_; }
