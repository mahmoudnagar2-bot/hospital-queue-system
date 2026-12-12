// Doctor.h
// Doctors are stored in a hand-written singly linked list. Every doctor owns
// his own FIFO waiting queue (the Queue from Queue.h) that holds patient IDs.
#pragma once

#include <string>
#include <vector>

#include "Queue.h"

struct Doctor {
    int         id;
    std::string name;        // English name (may be empty if nameAr is given)
    std::string nameAr;      // Arabic name  (may be empty if name is given)
    std::string specialty;   // key such as "cardiology" (the pages translate it)
    std::string room;
    int         nextTicket = 1;    // ticket number given to the next patient who joins
    int         lastCalledId = 0;      // patient called most recently (0 = nobody yet)
    int         lastCalledTicket = 0;  // his ticket number = "now serving"
    WaitingQueue queue;            // this doctor's waiting line

    Doctor(int id_, const std::string& name_, const std::string& nameAr_,
           const std::string& specialty_, const std::string& room_)
        : id(id_), name(name_), nameAr(nameAr_), specialty(specialty_), room(room_) {}
};

struct DoctorNode {
    Doctor      data;
    DoctorNode* next;

    DoctorNode(int id, const std::string& name, const std::string& nameAr,
               const std::string& specialty, const std::string& room)
        : data(id, name, nameAr, specialty, room), next(nullptr) {}
};

class DoctorList {
public:
    DoctorList();
    ~DoctorList();

    // Doctors own queues that cannot be copied, so the list cannot be copied either.
    DoctorList(const DoctorList&) = delete;
    DoctorList& operator=(const DoctorList&) = delete;

    Doctor* add(int id, const std::string& name, const std::string& nameAr,
                const std::string& specialty, const std::string& room);  // O(1) append at the tail
    Doctor* search(int id);                         // O(d)
    const Doctor* search(int id) const;             // O(d)
    bool remove(int id);                            // O(d)
    std::vector<Doctor*> toVector();                // O(d) head -> tail
    std::vector<const Doctor*> toVector() const;    // O(d)
    int  size() const;                              // O(1)
    void clear();                                   // O(d)

private:
    DoctorNode* head_;
    DoctorNode* tail_;
    int         count_;
};
