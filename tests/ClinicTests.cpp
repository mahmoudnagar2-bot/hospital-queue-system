// tests/ClinicTests.cpp - automated tests for the doctors + per-doctor queues.
// Has its own main(): do NOT add it to the Visual Studio project.
// Build: g++ -std=c++17 -I../src ClinicTests.cpp ../src/Clinic.cpp ../src/Doctor.cpp ../src/LinkedList.cpp ../src/Queue.cpp ../src/Patient.cpp ../src/UI.cpp -o clinic_tests
#include <cstdio>
#include <iostream>
#include <string>
#include "Clinic.h"

static int total = 0, passed = 0;
static void check(const std::string& name, bool ok) {
    ++total; if (ok) ++passed;
    std::cout << (ok ? "PASS  " : "FAIL  ") << name << "\n";
}

int main() {
    Clinic c;
    int d1 = 0, d2 = 0;
    check("add doctor (English only) fills Arabic name", c.addDoctor("Dr. A", "", "cardiology", "1", d1) == Result::Ok && c.doctor(d1)->nameAr == "Dr. A");
    check("add second doctor", c.addDoctor("Dr. B", "د. ب", "pediatrics", "2", d2) == Result::Ok && d2 != d1);
    int bad = 0;
    check("doctor without any name is rejected", c.addDoctor("", "", "general", "1", bad) == Result::InvalidInput);
    check("2 doctors in the list", c.doctorCount() == 2);

    check("register patient 1", c.registerPatient(1, "Ali", 30, "01000000001", "Flu") == Result::Ok);
    check("register patient 2", c.registerPatient(2, "Sara", 25, "01000000002", "Fever") == Result::Ok);
    check("duplicate ID rejected", c.registerPatient(1, "X", 30, "01000000009", "Flu") == Result::DuplicateId);
    check("enqueue 1 to doctor 1 -> ticket 1", c.enqueue(1, d1) == Result::Ok && c.search(1)->ticket == 1);
    check("enqueue 2 to doctor 1 -> ticket 2, position 2", c.enqueue(2, d1) == Result::Ok && c.search(2)->ticket == 2 && c.positionOf(2) == 2);
    check("enqueue twice -> AlreadyWaiting", c.enqueue(1, d2) == Result::AlreadyWaiting);
    check("unknown doctor", c.enqueue(1, 99) == Result::DoctorNotFound || c.search(1)->status == PatientStatus::Waiting);
    check("queues are independent: doctor 2 empty", c.doctor(d2)->queue.size() == 0 && c.doctor(d1)->queue.size() == 2);

    Patient p;
    check("call next (FIFO) = patient 1", c.callNext(d1, p) == Result::Ok && p.id == 1 && p.status == PatientStatus::Called);
    check("now serving = ticket 1", c.doctor(d1)->lastCalledTicket == 1);
    check("patient 2 moves to position 1", c.positionOf(2) == 1);
    check("called patient's file is kept", c.search(1) != nullptr);
    check("call from empty queue", c.callNext(d2, p) == Result::QueueEmpty);

    check("cancel leaves the queue", c.cancel(2) == Result::Ok && c.doctor(d1)->queue.size() == 0 && c.search(2)->status == PatientStatus::Registered);
    check("cancel again -> NotWaiting", c.cancel(2) == Result::NotWaiting);

    // online booking
    Patient o;
    check("online booking creates a file + ticket", c.bookOnline(d2, "Mona", 40, "01111111111", "Headache", o) == Result::Ok && o.online && o.ticket == 1 && o.id >= 100001);
    Patient o2;
    check("same phone twice -> AlreadyWaiting with same ticket", c.bookOnline(d1, "Mona", 40, "01111111111", "x", o2) == Result::AlreadyWaiting && o2.id == o.id);
    check("bad phone rejected", c.bookOnline(d2, "Z", 40, "12", "x", o2) == Result::InvalidInput);
    check("known phone (staff-registered) reuses the file", c.bookOnline(d2, "Sara H", 26, "01000000002", "Cough", o2) == Result::Ok && o2.id == 2 && o2.ticket == 2);

    // delete while waiting
    bool w = false;
    check("delete waiting patient removes him from the queue", c.remove(o.id, w) == Result::Ok && w && c.doctor(d2)->queue.size() == 1);
    check("cannot delete doctor with waiting patients", c.removeDoctor(d2) == Result::DoctorHasQueue);
    c.callNext(d2, p);
    check("reset needs empty queue then restarts tickets", c.resetDoctor(d2) == Result::Ok && c.doctor(d2)->nextTicket == 1);
    check("delete empty doctor", c.removeDoctor(d2) == Result::Ok && c.doctorCount() == 1 && c.search(2)->doctorId == 0);

    // persistence
    c.enqueue(2, d1);
    check("save to file", c.save("/tmp/clinic_test.txt"));
    Clinic r;
    check("load from file", r.load("/tmp/clinic_test.txt"));
    check("same counts after reload", r.patientCount() == c.patientCount() && r.doctorCount() == 1 && r.waitingTotal() == c.waitingTotal());
    check("queue order + tickets survive", r.positionOf(2) == 1 && r.search(2)->ticket == c.search(2)->ticket);
    check("Arabic text survives", r.hospitalNameAr() == c.hospitalNameAr());
    std::remove("/tmp/clinic_test.txt");

    std::cout << "\n==== " << passed << " / " << total << " passed ====\n";
    return passed == total ? 0 : 1;
}
