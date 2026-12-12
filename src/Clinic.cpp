// Clinic.cpp
#include "Clinic.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {
bool validDoctorText(const std::string& s) { return s.size() <= 100; }
}

// ------------------------------------------------------------------ hospital name
Result Clinic::setHospital(const std::string& name, const std::string& nameAr) {
    std::string n = trim(name), a = trim(nameAr);
    if ((n.empty() && a.empty()) || n.size() > 80 || a.size() > 80) return Result::InvalidInput;
    hospName_ = n.empty() ? a : n;
    hospNameAr_ = a.empty() ? n : a;
    return Result::Ok;
}

// ------------------------------------------------------------------ doctors
Result Clinic::addDoctor(const std::string& name, const std::string& nameAr,
                         const std::string& specialty, const std::string& room, int& newId) {
    std::string n = trim(name), a = trim(nameAr), r = trim(room), s = trim(specialty);
    if ((n.empty() && a.empty()) || !validDoctorText(n) || !validDoctorText(a) ||
        s.empty() || s.size() > 30 || r.size() > 30) {
        return Result::InvalidInput;
    }
    // Fill the missing language with the other one so both pages always show a name.
    if (n.empty()) n = a;
    if (a.empty()) a = n;
    newId = nextDoctorId_++;
    doctors_.add(newId, n, a, s, r);
    return Result::Ok;
}

Result Clinic::removeDoctor(int id) {
    Doctor* d = doctors_.search(id);
    if (d == nullptr) return Result::DoctorNotFound;
    if (!d->queue.isEmpty()) return Result::DoctorHasQueue;
    archive_.forEach([id](Patient& p) { if (p.doctorId == id) p.doctorId = 0; });
    doctors_.remove(id);
    return Result::Ok;
}

Result Clinic::resetDoctor(int id) {
    Doctor* d = doctors_.search(id);
    if (d == nullptr) return Result::DoctorNotFound;
    if (!d->queue.isEmpty()) return Result::DoctorHasQueue;
    d->nextTicket = 1;
    d->lastCalledId = 0;
    d->lastCalledTicket = 0;
    return Result::Ok;
}

// ------------------------------------------------------------------ patients
Result Clinic::registerPatient(int id, const std::string& name, int age,
                               const std::string& phone, const std::string& diagnosis) {
    if (!isValidId(id) || !isValidName(name) || !isValidAge(age) ||
        !isValidPhone(phone) || !isValidDiagnosis(diagnosis)) {
        return Result::InvalidInput;
    }
    Patient p;
    p.id = id;
    p.name = trim(name);
    p.age = age;
    p.phone = phone;
    p.diagnosis = trim(diagnosis);
    p.status = PatientStatus::Registered;
    return archive_.add(p) ? Result::Ok : Result::DuplicateId;
}

Result Clinic::update(int id, const std::string& name, int age,
                      const std::string& phone, const std::string& diagnosis) {
    Patient* p = archive_.search(id);
    if (p == nullptr) return Result::NotFound;
    if (!isValidName(name) || !isValidAge(age) || !isValidPhone(phone) ||
        !isValidDiagnosis(diagnosis)) {
        return Result::InvalidInput;
    }
    p->name = trim(name);
    p->age = age;
    p->phone = phone;
    p->diagnosis = trim(diagnosis);
    return Result::Ok;
}

Result Clinic::remove(int id, bool& wasWaiting) {
    wasWaiting = false;
    Patient* p = archive_.search(id);
    if (p == nullptr) return Result::NotFound;
    if (p->status == PatientStatus::Waiting) {
        Doctor* d = doctors_.search(p->doctorId);
        if (d != nullptr) d->queue.removeById(id);
        wasWaiting = true;
    }
    archive_.remove(id);
    return Result::Ok;
}

// ------------------------------------------------------------------ queues
Result Clinic::enqueue(int patientId, int doctorId) {
    Patient* p = archive_.search(patientId);
    if (p == nullptr) return Result::NotFound;
    Doctor* d = doctors_.search(doctorId);
    if (d == nullptr) return Result::DoctorNotFound;
    if (p->status == PatientStatus::Waiting) return Result::AlreadyWaiting;

    p->ticket = d->nextTicket++;
    p->doctorId = doctorId;
    p->status = PatientStatus::Waiting;
    d->queue.enqueue(patientId);
    return Result::Ok;
}

Result Clinic::callNext(int doctorId, Patient& called) {
    Doctor* d = doctors_.search(doctorId);
    if (d == nullptr) return Result::DoctorNotFound;
    int id = 0;
    if (!d->queue.dequeue(id)) return Result::QueueEmpty;
    Patient* p = archive_.search(id);
    if (p == nullptr) return Result::NotFound;   // should never happen
    p->status = PatientStatus::Called;
    d->lastCalledId = id;
    d->lastCalledTicket = p->ticket;
    called = *p;
    return Result::Ok;
}

Result Clinic::cancel(int patientId) {
    Patient* p = archive_.search(patientId);
    if (p == nullptr) return Result::NotFound;
    if (p->status != PatientStatus::Waiting) return Result::NotWaiting;
    Doctor* d = doctors_.search(p->doctorId);
    if (d != nullptr) d->queue.removeById(patientId);
    p->status = PatientStatus::Registered;
    p->ticket = 0;
    return Result::Ok;
}

int Clinic::positionOf(int patientId) const {
    const Patient* p = archive_.search(patientId);
    if (p == nullptr || p->status != PatientStatus::Waiting) return 0;
    const Doctor* d = doctors_.search(p->doctorId);
    if (d == nullptr) return 0;
    int pos = 1;
    for (int id : d->queue.toVector()) {
        if (id == patientId) return pos;
        ++pos;
    }
    return 0;
}

int Clinic::waitingTotal() const {
    int total = 0;
    for (const Doctor* d : doctors_.toVector()) total += d->queue.size();
    return total;
}

// ------------------------------------------------------------------ public booking
Result Clinic::bookOnline(int doctorId, const std::string& name, int age,
                          const std::string& phone, const std::string& reason, Patient& out) {
    if (doctors_.search(doctorId) == nullptr) return Result::DoctorNotFound;
    if (!isValidName(name) || !isValidAge(age) || !isValidPhone(phone) ||
        !isValidDiagnosis(reason)) {
        return Result::InvalidInput;
    }
    Patient* existing = archive_.searchByPhone(phone);
    if (existing != nullptr && existing->status == PatientStatus::Waiting) {
        out = *existing;
        return Result::AlreadyWaiting;
    }
    int id;
    if (existing != nullptr) {
        id = existing->id;                 // known patient: refresh his file
        existing->name = trim(name);
        existing->age = age;
        existing->diagnosis = trim(reason);
    } else {
        while (archive_.search(nextOnlineId_) != nullptr) ++nextOnlineId_;
        id = nextOnlineId_++;
        Result r = registerPatient(id, name, age, phone, reason);
        if (r != Result::Ok) return r;
    }
    archive_.search(id)->online = true;
    Result r = enqueue(id, doctorId);
    if (r != Result::Ok) return r;
    out = *archive_.search(id);
    return Result::Ok;
}

// ------------------------------------------------------------------ sample data
void Clinic::loadSample() {
    if (doctors_.size() == 0) {
        int a, b, c;
        addDoctor("Dr. Mohamed Hassan", "د. محمد حسن", "internal", "101", a);
        addDoctor("Dr. Nour El-Sayed", "د. نور السيد", "pediatrics", "102", b);
        addDoctor("Dr. Karim Adel", "د. كريم عادل", "cardiology", "201", c);
    }
    registerPatient(101, "Ahmed Ali", 30, "01012345678", "Flu");
    registerPatient(102, "Sara Hassan", 25, "01122334455", "Fever");
    registerPatient(103, "Omar Khaled", 60, "01233445566", "Diabetes");
    const Doctor* first = doctors_.toVector().empty() ? nullptr : doctors_.toVector()[0];
    if (first != nullptr) {
        enqueue(101, first->id);
        enqueue(102, first->id);
    }
}

// ------------------------------------------------------------------ file storage
// Plain text, one record per line, TAB separated:
//   H hospitalName hospitalNameAr
//   N nextDoctorId nextOnlineId
//   D id name nameAr specialty room nextTicket lastCalledId lastCalledTicket
//   P id name age phone diagnosis status doctorId ticket online
//   Q doctorId patientId          (in queue order, front first)
bool Clinic::save(const std::string& path) const {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp.c_str(), std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << "H\t" << hospName_ << "\t" << hospNameAr_ << "\n";
        out << "N\t" << nextDoctorId_ << "\t" << nextOnlineId_ << "\n";
        for (const Doctor* d : doctors_.toVector()) {
            out << "D\t" << d->id << "\t" << d->name << "\t" << d->nameAr << "\t" << d->specialty
                << "\t" << d->room << "\t" << d->nextTicket << "\t" << d->lastCalledId
                << "\t" << d->lastCalledTicket << "\n";
        }
        archive_.forEachConst([&out](const Patient& p) {
            out << "P\t" << p.id << "\t" << p.name << "\t" << p.age << "\t" << p.phone << "\t"
                << p.diagnosis << "\t" << static_cast<int>(p.status) << "\t" << p.doctorId
                << "\t" << p.ticket << "\t" << (p.online ? 1 : 0) << "\n";
        });
        for (const Doctor* d : doctors_.toVector()) {
            for (int pid : d->queue.toVector()) out << "Q\t" << d->id << "\t" << pid << "\n";
        }
        if (!out) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);   // replaces the old file (also on Windows)
    return !ec;
}

bool Clinic::load(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f;
        std::string cell;
        std::istringstream ls(line);
        while (std::getline(ls, cell, '\t')) f.push_back(cell);
        if (!line.empty() && line.back() == '\t') f.push_back("");
        if (f.empty()) continue;
        try {
            if (f[0] == "H" && f.size() >= 3) {
                hospName_ = f[1];
                hospNameAr_ = f[2];
            } else if (f[0] == "N" && f.size() >= 3) {
                nextDoctorId_ = std::stoi(f[1]);
                nextOnlineId_ = std::stoi(f[2]);
            } else if (f[0] == "D" && f.size() >= 9) {
                Doctor* d = doctors_.add(std::stoi(f[1]), f[2], f[3], f[4], f[5]);
                d->nextTicket = std::stoi(f[6]);
                d->lastCalledId = std::stoi(f[7]);
                d->lastCalledTicket = std::stoi(f[8]);
            } else if (f[0] == "P" && f.size() >= 10) {
                Patient p;
                p.id = std::stoi(f[1]);
                p.name = f[2];
                p.age = std::stoi(f[3]);
                p.phone = f[4];
                p.diagnosis = f[5];
                int st = std::stoi(f[6]);
                p.status = st == 1 ? PatientStatus::Waiting
                         : st == 2 ? PatientStatus::Called : PatientStatus::Registered;
                p.doctorId = std::stoi(f[7]);
                p.ticket = std::stoi(f[8]);
                p.online = f[9] == "1";
                archive_.add(p);
            } else if (f[0] == "Q" && f.size() >= 3) {
                Doctor* d = doctors_.search(std::stoi(f[1]));
                int pid = std::stoi(f[2]);
                const Patient* p = archive_.search(pid);
                if (d != nullptr && p != nullptr && p->status == PatientStatus::Waiting)
                    d->queue.enqueue(pid);
            }
        } catch (...) {
            // skip a damaged line, keep the rest
        }
    }
    return true;
}
