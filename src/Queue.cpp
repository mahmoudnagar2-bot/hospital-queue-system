// Queue.cpp
#include "Queue.h"

WaitingQueue::WaitingQueue() : front_(nullptr), rear_(nullptr), count_(0) {}

WaitingQueue::~WaitingQueue() {
    while (front_ != nullptr) {
        QueueNode* nextNode = front_->next;
        delete front_;
        front_ = nextNode;
    }
}

void WaitingQueue::enqueue(int patientId) {
    QueueNode* node = new QueueNode(patientId);
    if (rear_ == nullptr) {          // empty queue
        front_ = rear_ = node;
    } else {
        rear_->next = node;
        rear_ = node;
    }
    ++count_;
}

bool WaitingQueue::dequeue(int& patientId) {
    if (front_ == nullptr) return false;   // empty queue

    QueueNode* old = front_;
    patientId = old->patientId;
    front_ = old->next;
    if (front_ == nullptr) rear_ = nullptr;  // queue became empty

    delete old;
    --count_;
    return true;
}

bool WaitingQueue::front(int& patientId) const {
    if (front_ == nullptr) return false;
    patientId = front_->patientId;
    return true;
}

bool WaitingQueue::isEmpty() const { return front_ == nullptr; }

int WaitingQueue::size() const { return count_; }

bool WaitingQueue::contains(int patientId) const {
    for (const QueueNode* cur = front_; cur != nullptr; cur = cur->next) {
        if (cur->patientId == patientId) return true;
    }
    return false;
}

bool WaitingQueue::removeById(int patientId) {
    QueueNode* prev = nullptr;
    QueueNode* cur  = front_;

    while (cur != nullptr && cur->patientId != patientId) {
        prev = cur;
        cur  = cur->next;
    }
    if (cur == nullptr) return false;

    if (prev == nullptr) {
        front_ = cur->next;          // removing the front
    } else {
        prev->next = cur->next;
    }
    if (cur == rear_) rear_ = prev;  // removing the rear

    delete cur;
    --count_;
    return true;
}

std::vector<int> WaitingQueue::toVector() const {
    std::vector<int> ids;
    for (const QueueNode* cur = front_; cur != nullptr; cur = cur->next) {
        ids.push_back(cur->patientId);
    }
    return ids;
}
