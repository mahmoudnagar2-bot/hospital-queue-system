// Clinic.h
// Glue layer: owns the patient Linked List and the Doctor Linked List (each doctor
// owns a FIFO Queue of patient IDs) and keeps them consistent.
#pragma once

#include <string>
#include <vector>

#include "Doctor.h"
#include "LinkedList.h"
#include "Patient.h"

enum class Result {
    Ok,
    InvalidInput,     // a field failed validation
    DuplicateId,      // ID already registered
    NotFound,         // no patient with this ID
    AlreadyWaiting,   // patient is already in a queue
    QueueEmpty,       // nothing to call
    DoctorNotFound,   // no doctor with this ID
    DoctorHasQueue,   // cannot delete a doctor while patients are waiting
    NotWaiting        // patient is not in any queue
};

class Clinic {
public:
    // ---- hospital name (shown on both pages) ----
    Result setHospital(const std::string& name, const std::string& nameAr);
    const std::string& hospitalName() const { return hospName_; }
    const std::string& hospitalNameAr() const { return hospNameAr_; }

    // ---- doctors ----
    Result addDoctor(const std::string& name, const std::string& nameAr,
                     const std::string& specialty, const std::string& room, int& newId);
    Result removeDoctor(int id);       // refused while his queue is not empty
    Result resetDoctor(int id);        // new day: tickets start from 1 again (queue must be empty)
    const Doctor* doctor(int id) const { return doctors_.search(id); }
    std::vector<const Doctor*> doctors() const { return doctors_.toVector(); }
    int doctorCount() const { return doctors_.size(); }

    // ---- patients (staff) ----
    Result registerPatient(int id, const std::string& name, int age,
                           const std::string& phone, const std::string& diagnosis);
    Result update(int id, const std::string& name, int age,
                  const std::string& phone, const std::string& diagnosis);
    Result remove(int id, bool& wasWaiting);   // also leaves the doctor's queue
    const Patient* search(int id) const { return archive_.search(id); }
    const Patient* findByPhone(const std::string& phone) const { return archive_.searchByPhone(phone); }
    std::vector<Patient> allPatients() const { return archive_.toVector(); }
    int patientCount() const { return archive_.size(); }

    // ---- queues ----
    Result enqueue(int patientId, int doctorId);          // ticket = doctor's next ticket
    Result callNext(int doctorId, Patient& called);       // dequeue; file stays (status Called)
    Result cancel(int patientId);                         // leave the queue, file stays
    int    positionOf(int patientId) const;               // 1 = next in line, 0 = not waiting
    int    waitingTotal() const;

    // ---- public booking (from the patient's phone) ----
    // Creates the file when the phone number is new, then takes a ticket. When the
    // phone already waits somewhere, returns AlreadyWaiting and 'out' is that patient.
    Result bookOnline(int doctorId, const std::string& name, int age,
                      const std::string& phone, const std::string& reason, Patient& out);

    // ---- sample data + file storage ----
    void loadSample();
    bool save(const std::string& path) const;
    bool load(const std::string& path);

private:
    PatientList  archive_;
    DoctorList   doctors_;
    int          nextDoctorId_ = 1;
    int          nextOnlineId_ = 100001;
    std::string  hospName_   = "Al Noor Hospital";
    std::string  hospNameAr_ = "مستشفى النور";
};
