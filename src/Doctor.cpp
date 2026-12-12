// Doctor.cpp
#include "Doctor.h"

DoctorList::DoctorList() : head_(nullptr), tail_(nullptr), count_(0) {}

DoctorList::~DoctorList() { clear(); }

void DoctorList::clear() {
    DoctorNode* current = head_;
    while (current != nullptr) {
        DoctorNode* nextNode = current->next;
        delete current;
        current = nextNode;
    }
    head_ = tail_ = nullptr;
    count_ = 0;
}

Doctor* DoctorList::add(int id, const std::string& name, const std::string& nameAr,
                        const std::string& specialty, const std::string& room) {
    DoctorNode* node = new DoctorNode(id, name, nameAr, specialty, room);
    if (head_ == nullptr) {
        head_ = tail_ = node;
    } else {
        tail_->next = node;
        tail_ = node;
    }
    ++count_;
    return &node->data;
}

Doctor* DoctorList::search(int id) {
    for (DoctorNode* cur = head_; cur != nullptr; cur = cur->next) {
        if (cur->data.id == id) return &cur->data;
    }
    return nullptr;
}

const Doctor* DoctorList::search(int id) const {
    for (const DoctorNode* cur = head_; cur != nullptr; cur = cur->next) {
        if (cur->data.id == id) return &cur->data;
    }
    return nullptr;
}

bool DoctorList::remove(int id) {
    DoctorNode* prev = nullptr;
    DoctorNode* cur  = head_;
    while (cur != nullptr && cur->data.id != id) {
        prev = cur;
        cur  = cur->next;
    }
    if (cur == nullptr) return false;

    if (prev == nullptr) head_ = cur->next; else prev->next = cur->next;
    if (cur == tail_) tail_ = prev;

    delete cur;   // also destroys the doctor's queue
    --count_;
    return true;
}

std::vector<Doctor*> DoctorList::toVector() {
    std::vector<Doctor*> all;
    for (DoctorNode* cur = head_; cur != nullptr; cur = cur->next) all.push_back(&cur->data);
    return all;
}

std::vector<const Doctor*> DoctorList::toVector() const {
    std::vector<const Doctor*> all;
    for (const DoctorNode* cur = head_; cur != nullptr; cur = cur->next) all.push_back(&cur->data);
    return all;
}

int DoctorList::size() const { return count_; }
