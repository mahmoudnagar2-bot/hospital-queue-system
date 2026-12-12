// Queue.h
// FIFO waiting queue, built manually with nodes and pointers.
// It stores only the patient ID (not a copy of the patient), so the single
// source of truth for patient data stays in the linked list.
#pragma once

#include <vector>

struct QueueNode {
    int        patientId;
    QueueNode* next;

    explicit QueueNode(int id) : patientId(id), next(nullptr) {}
};

class WaitingQueue {
public:
    WaitingQueue();
    ~WaitingQueue();

    WaitingQueue(const WaitingQueue&) = delete;
    WaitingQueue& operator=(const WaitingQueue&) = delete;

    void enqueue(int patientId);        // O(1) - add at the rear
    bool dequeue(int& patientId);       // O(1) - remove from the front
    bool front(int& patientId) const;   // O(1) - peek at the front
    bool isEmpty() const;               // O(1)
    int  size() const;                  // O(1)
    bool contains(int patientId) const; // O(n)
    bool removeById(int patientId);     // O(n) - remove from anywhere
    std::vector<int> toVector() const;  // O(n) - ids from front to rear (for display)

private:
    QueueNode* front_;
    QueueNode* rear_;
    int        count_;
};
