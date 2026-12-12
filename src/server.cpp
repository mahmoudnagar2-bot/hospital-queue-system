// server.cpp
// Tiny HTTP server (raw sockets, no external libraries) that exposes the C++ Clinic
// (Doctor Linked List + one Queue per doctor + Patient Linked List) as a JSON API.
//
// Staff pages / API (only the computer that runs the program may use them):
//   GET  /                   dashboard           GET  /api/state
//   POST /api/hospital       set the hospital name
//   POST /api/doctor/add | /api/doctor/delete | /api/doctor/reset
//   POST /api/register | /api/update | /api/delete | /api/enqueue | /api/cancel | /api/call
//   POST /api/sample | /api/shutdown
// Public pages / API (patients on their phones):
//   GET  /book (or / from another device)   booking page
//   GET  /api/public/doctors      GET /api/public/ticket?id=&phone=
//   POST /api/public/book         POST /api/public/cancel
//
// POST bodies are application/x-www-form-urlencoded.

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #pragma comment(lib, "ws2_32.lib")   // Visual Studio links Winsock automatically
  using sock_t = SOCKET;
  using sock_len_t = int;
  static const sock_t kBadSocket = INVALID_SOCKET;
  #ifndef MSG_NOSIGNAL
  #define MSG_NOSIGNAL 0
  #endif
#else
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <netinet/in.h>
  #include <signal.h>
  #include <sys/socket.h>
  #include <sys/time.h>
  #include <unistd.h>
  using sock_t = int;
  using sock_len_t = socklen_t;
  static const sock_t kBadSocket = -1;
#endif

#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "Clinic.h"

// embedded_pages.h is generated from public/*.html (tools/make_embedded.py).
#if defined(__has_include)
  #if __has_include("embedded_pages.h")
    #include "embedded_pages.h"
    #define HAS_EMBEDDED_PAGE 1
  #endif
#endif
#ifndef HAS_EMBEDDED_PAGE
  #define HAS_EMBEDDED_PAGE 0
#endif

namespace {

// ---------------------------------------------------------------- platform helpers
void closeSocket(sock_t s) {
#ifdef _WIN32
    ::closesocket(s);
#else
    ::close(s);
#endif
}

long recvSome(sock_t fd, char* buf, std::size_t n) {
#ifdef _WIN32
    return ::recv(fd, buf, static_cast<int>(n), 0);
#else
    return static_cast<long>(::recv(fd, buf, n, 0));
#endif
}

long sendSome(sock_t fd, const char* buf, std::size_t n) {
#ifdef _WIN32
    return ::send(fd, buf, static_cast<int>(n), 0);
#else
    return static_cast<long>(::send(fd, buf, n, MSG_NOSIGNAL));
#endif
}

// Do not wait forever for slow or silent clients.
void setTimeouts(sock_t fd, int seconds) {
#ifdef _WIN32
    DWORD ms = static_cast<DWORD>(seconds) * 1000;   // Windows wants milliseconds
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{};
    tv.tv_sec = seconds;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

// true when the other end of the connection is this very computer (127.x.x.x).
bool peerIsLocal(sock_t fd) {
    sockaddr_in peer{};
    sock_len_t len = sizeof peer;
    if (::getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &len) != 0) return false;
    if (peer.sin_family != AF_INET) return false;
    return (ntohl(peer.sin_addr.s_addr) >> 24) == 127;
}

// IPv4 addresses of this computer that other devices on the same Wi-Fi can reach.
std::vector<std::string> lanAddresses() {
    std::vector<std::string> ips;
    auto add = [&ips](const in_addr& a) {
        char text[INET_ADDRSTRLEN] = {0};
        if (!inet_ntop(AF_INET, &a, text, sizeof text)) return;
        std::string s(text);
        if (s.rfind("127.", 0) == 0 || s.rfind("169.254.", 0) == 0 || s == "0.0.0.0") return;
        for (const std::string& e : ips) if (e == s) return;
        ips.push_back(s);
    };
    // 1) the address the operating system would use to reach the network (nothing is sent)
    sock_t u = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (u != kBadSocket) {
        sockaddr_in target{};
        target.sin_family = AF_INET;
        target.sin_port = htons(9);
        inet_pton(AF_INET, "192.0.2.1", &target.sin_addr);
        if (::connect(u, reinterpret_cast<sockaddr*>(&target), sizeof target) == 0) {
            sockaddr_in me{};
            sock_len_t len = sizeof me;
            if (::getsockname(u, reinterpret_cast<sockaddr*>(&me), &len) == 0) add(me.sin_addr);
        }
        closeSocket(u);
    }
    // 2) every address registered for this computer's name
    char name[256] = {0};
    if (::gethostname(name, sizeof name - 1) == 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        if (::getaddrinfo(name, nullptr, &hints, &res) == 0) {
            for (addrinfo* p = res; p != nullptr; p = p->ai_next)
                add(reinterpret_cast<sockaddr_in*>(p->ai_addr)->sin_addr);
            ::freeaddrinfo(res);
        }
    }
    return ips;
}

// Environment variable, or "" when it is not set.
std::string envVar(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&value, &len, name) != 0 || value == nullptr) return std::string();
    std::string result(value);
    std::free(value);
    return result;
#else
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
#endif
}

// Folder that contains the running program ("" when unknown).
std::string exeDir() {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return std::string();
    std::string path(buf, n);
    std::size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
#else
    return std::string();
#endif
}

// ---------------------------------------------------------------- shared state
Clinic      g_clinic;      // the one and only system (Linked Lists + Queues)
std::mutex  g_mutex;       // every request locks it before touching g_clinic
std::string g_adminHtml;   // public/index.html
std::string g_bookHtml;    // public/book.html
std::string g_dataPath = "hospital_data.txt";   // where the data is kept between runs
int         g_port = 8080;
std::vector<std::string> g_lanIps;               // addresses a phone can use (when HOST=0.0.0.0)
bool        g_phoneMode = false;                 // listening for other devices on the network

const std::size_t kMaxHeader = 16 * 1024;
const std::size_t kMaxBody   = 16 * 1024;
const int         kMaxConnections = 256;
std::atomic<int>  g_connections{0};

struct Response {
    int         status = 200;
    std::string type   = "application/json; charset=utf-8";
    std::string body;
};

// ---------------------------------------------------------------- small helpers
std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

std::string q(const std::string& s) { return "\"" + jsonEscape(s) + "\""; }

std::string urlDecode(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out += ' ';
        } else if (s[i] == '%' && i + 2 < s.size() &&
                   std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
                   std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::map<std::string, std::string> parseForm(const std::string& text) {
    std::map<std::string, std::string> form;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('&', start);
        if (end == std::string::npos) end = text.size();
        std::string pair = text.substr(start, end - start);
        std::size_t eq = pair.find('=');
        if (eq != std::string::npos) {
            form[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
        }
        start = end + 1;
    }
    return form;
}

// Value of a form field. Control characters (tab, new line ...) become spaces so a
// value can never break the one-line-per-record data file.
std::string field(const std::map<std::string, std::string>& form, const std::string& key) {
    auto it = form.find(key);
    if (it == form.end()) return std::string();
    std::string v = it->second;
    for (char& c : v) {
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = ' ';
    }
    return v;
}

// Whole number made only of digits (1..maxDigits of them). false otherwise.
bool parseDigits(const std::string& raw, std::size_t maxDigits, int& out) {
    std::string t = trim(raw);
    if (t.empty() || t.size() > maxDigits) return false;
    for (char c : t) {
        if (c < '0' || c > '9') return false;
    }
    out = std::stoi(t);
    return true;
}


// ---------------------------------------------------------------- JSON builders
const int kMinutesPerPatient = 10;   // rough estimate shown to patients

std::string patientJson(const Patient& p) {
    std::ostringstream o;
    o << "{\"id\":" << p.id << ",\"name\":" << q(p.name) << ",\"age\":" << p.age
      << ",\"phone\":" << q(p.phone) << ",\"diagnosis\":" << q(p.diagnosis)
      << ",\"status\":" << q(statusToString(p.status)) << ",\"doctorId\":" << p.doctorId
      << ",\"ticket\":" << p.ticket << ",\"online\":" << (p.online ? "true" : "false") << "}";
    return o.str();
}

// withQueue = staff view (patients of the queue, front first). Public view has only numbers.
std::string doctorJson(const Doctor& d, bool withQueue) {
    std::ostringstream o;
    o << "{\"id\":" << d.id << ",\"name\":" << q(d.name) << ",\"nameAr\":" << q(d.nameAr)
      << ",\"specialty\":" << q(d.specialty) << ",\"room\":" << q(d.room)
      << ",\"waiting\":" << d.queue.size() << ",\"nextTicket\":" << d.nextTicket
      << ",\"nowServing\":" << d.lastCalledTicket;
    if (withQueue) {
        o << ",\"queue\":[";
        bool first = true;
        for (int id : d.queue.toVector()) {                 // walks this doctor's queue
            const Patient* p = g_clinic.search(id);
            if (p == nullptr) continue;
            if (!first) o << ",";
            first = false;
            o << patientJson(*p);
        }
        o << "]";
    }
    o << "}";
    return o.str();
}

std::string urlsJson() {
    std::ostringstream o;
    o << "[";
    for (std::size_t i = 0; i < g_lanIps.size(); ++i) {
        if (i) o << ",";
        o << q("http://" + g_lanIps[i] + ":" + std::to_string(g_port) + "/");
    }
    o << "]";
    return o.str();
}

std::string hospitalJson() {
    return "\"hospital\":{\"name\":" + q(g_clinic.hospitalName()) + ",\"nameAr\":" +
           q(g_clinic.hospitalNameAr()) + "}";
}

// Caller must hold g_mutex.
std::string stateJson() {
    std::ostringstream o;
    o << "{" << hospitalJson() << ",\"doctors\":[";
    bool first = true;
    for (const Doctor* d : g_clinic.doctors()) {            // walks the doctor linked list
        if (!first) o << ",";
        first = false;
        o << doctorJson(*d, true);
    }
    o << "],\"patients\":[";
    std::vector<Patient> all = g_clinic.allPatients();      // walks the patient linked list
    int online = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (i) o << ",";
        o << patientJson(all[i]);
        if (all[i].online) ++online;
    }
    o << "],\"counts\":{\"patients\":" << g_clinic.patientCount()
      << ",\"waiting\":" << g_clinic.waitingTotal() << ",\"doctors\":" << g_clinic.doctorCount()
      << ",\"online\":" << online << "},\"phoneMode\":" << (g_phoneMode ? "true" : "false")
      << ",\"port\":" << g_port << ",\"urls\":" << urlsJson() << "}";
    return o.str();
}

void persist() { g_clinic.save(g_dataPath); }   // caller holds g_mutex

// extra = already formatted JSON members (may be empty), e.g. "\"patient\":{...}".
// A successful answer that carries the state means data changed, so it is saved to the file.
Response reply(int status, bool ok, const std::string& code, const std::string& message,
               const std::string& extra = "", bool withState = true) {
    if (ok && withState) persist();
    std::ostringstream o;
    o << "{\"ok\":" << (ok ? "true" : "false") << ",\"code\":" << q(code)
      << ",\"message\":" << q(message);
    if (!extra.empty()) o << "," << extra;
    if (withState) o << ",\"state\":" << stateJson();
    o << "}";
    Response r;
    r.status = status;
    r.body = o.str();
    return r;
}

std::string errorsJson(const std::map<std::string, std::string>& errors) {
    std::ostringstream o;
    o << "\"errors\":{";
    bool first = true;
    for (const auto& kv : errors) {
        if (!first) o << ",";
        first = false;
        o << q(kv.first) << ":" << q(kv.second);
    }
    o << "}";
    return o.str();
}

// What a patient sees about his own ticket. Caller holds g_mutex.
std::string ticketJson(const Patient& p) {
    const Doctor* d = g_clinic.doctor(p.doctorId);
    int pos = g_clinic.positionOf(p.id);
    std::ostringstream o;
    o << "{\"id\":" << p.id << ",\"name\":" << q(p.name) << ",\"status\":" << q(statusToString(p.status))
      << ",\"ticket\":" << p.ticket << ",\"position\":" << pos
      << ",\"ahead\":" << (pos > 0 ? pos - 1 : 0)
      << ",\"minutes\":" << (pos > 0 ? (pos - 1) * kMinutesPerPatient : 0);
    if (d != nullptr) {
        o << ",\"doctor\":{\"id\":" << d->id << ",\"name\":" << q(d->name) << ",\"nameAr\":" << q(d->nameAr)
          << ",\"specialty\":" << q(d->specialty) << ",\"room\":" << q(d->room)
          << "},\"nowServing\":" << d->lastCalledTicket;
    } else {
        o << ",\"doctor\":null,\"nowServing\":0";
    }
    o << "}";
    return o.str();
}

// ---------------------------------------------------------------- field checks
// Error values are short codes; the web pages translate them to Arabic / English.
struct PatientInput {
    bool idOk = false;  int id = 0;
    bool ageOk = false; int age = 0;
    std::string name, phone, diagnosis;
};

PatientInput readInput(const std::map<std::string, std::string>& form, const char* diagKey = "diagnosis") {
    PatientInput in;
    in.idOk = parseDigits(field(form, "id"), 9, in.id);
    in.ageOk = parseDigits(field(form, "age"), 3, in.age);
    in.name = field(form, "name");
    in.phone = trim(field(form, "phone"));
    std::string compact;                       // "0101 234 5678" -> "01012345678"
    for (char c : in.phone) if (c != ' ' && c != '-') compact += c;
    in.phone = compact;
    in.diagnosis = field(form, diagKey);
    return in;
}

std::map<std::string, std::string> validate(const PatientInput& in, bool withId) {
    std::map<std::string, std::string> e;
    if (withId && (!in.idOk || !isValidId(in.id))) e["id"] = "invalid";
    if (!isValidName(in.name)) e["name"] = "invalid";
    if (!in.ageOk || !isValidAge(in.age)) e["age"] = "invalid";
    if (!isValidPhone(in.phone)) e["phone"] = "invalid";
    if (!isValidDiagnosis(in.diagnosis)) e["diagnosis"] = "invalid";
    return e;
}

bool readId(const std::map<std::string, std::string>& form, const char* key, int& out) {
    return parseDigits(field(form, key), 9, out) && isValidId(out);
}

bool validSpecialty(const std::string& s) {
    if (s.empty() || s.size() > 30) return false;
    for (char c : s) if (!(c >= 'a' && c <= 'z') && c != '_') return false;
    return true;
}

// ---------------------------------------------------------------- staff handlers
Response apiHospital(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_clinic.setHospital(field(form, "name"), field(form, "nameAr")) != Result::Ok)
        return reply(400, false, "InvalidInput", "Enter the hospital name.");
    return reply(200, true, "Ok", "Hospital name saved.");
}

Response apiDoctorAdd(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::map<std::string, std::string> errors;
    std::string name = trim(field(form, "name")), nameAr = trim(field(form, "nameAr"));
    std::string spec = trim(field(form, "specialty")), room = trim(field(form, "room"));
    if (name.empty() && nameAr.empty()) errors["name"] = "invalid";
    if (name.size() > 100) errors["name"] = "invalid";
    if (nameAr.size() > 100) errors["nameAr"] = "invalid";
    if (!validSpecialty(spec)) errors["specialty"] = "invalid";
    if (room.size() > 30) errors["room"] = "invalid";
    if (!errors.empty()) return reply(400, false, "InvalidInput", "Doctor was not added.", errorsJson(errors));
    int id = 0;
    if (g_clinic.addDoctor(name, nameAr, spec, room, id) != Result::Ok)
        return reply(400, false, "InvalidInput", "Doctor was not added.");
    return reply(200, true, "Ok", "Doctor added.", "\"doctorId\":" + std::to_string(id));
}

Response apiDoctorDelete(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int id = 0;
    if (!readId(form, "id", id)) return reply(400, false, "InvalidInput", "Bad doctor ID.");
    Result r = g_clinic.removeDoctor(id);
    if (r == Result::DoctorNotFound) return reply(404, false, "DoctorNotFound", "No such doctor.");
    if (r == Result::DoctorHasQueue)
        return reply(409, false, "DoctorHasQueue", "This doctor still has waiting patients.");
    return reply(200, true, "Ok", "Doctor deleted.");
}

Response apiDoctorReset(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int id = 0;
    if (!readId(form, "id", id)) return reply(400, false, "InvalidInput", "Bad doctor ID.");
    Result r = g_clinic.resetDoctor(id);
    if (r == Result::DoctorNotFound) return reply(404, false, "DoctorNotFound", "No such doctor.");
    if (r == Result::DoctorHasQueue)
        return reply(409, false, "DoctorHasQueue", "This doctor still has waiting patients.");
    return reply(200, true, "Ok", "Tickets restarted from 1.");
}

Response apiRegister(const std::map<std::string, std::string>& form) {
    PatientInput in = readInput(form);
    auto errors = validate(in, true);
    std::lock_guard<std::mutex> lock(g_mutex);
    bool dup = false;
    if (errors.empty() && g_clinic.search(in.id) != nullptr) { errors["id"] = "duplicate"; dup = true; }
    if (!errors.empty())
        return reply(dup ? 409 : 400, false, dup ? "DuplicateId" : "InvalidInput",
                     "The patient was not registered.", errorsJson(errors));
    if (g_clinic.registerPatient(in.id, in.name, in.age, in.phone, in.diagnosis) != Result::Ok)
        return reply(400, false, "InvalidInput", "Invalid data. Nothing was saved.");
    // optional: join a doctor's queue right away
    int doctorId = 0;
    std::string extra = "\"patient\":" + patientJson(*g_clinic.search(in.id));
    if (readId(form, "doctorId", doctorId)) {
        Result r = g_clinic.enqueue(in.id, doctorId);
        if (r == Result::Ok) extra = "\"queued\":true," + std::string("\"patient\":") + patientJson(*g_clinic.search(in.id));
    }
    return reply(200, true, "Ok", "Patient registered.", extra);
}

Response apiUpdate(const std::map<std::string, std::string>& form) {
    PatientInput in = readInput(form);
    auto errors = validate(in, true);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!errors.empty())
        return reply(400, false, "InvalidInput", "Update failed.", errorsJson(errors));
    Result r = g_clinic.update(in.id, in.name, in.age, in.phone, in.diagnosis);
    if (r == Result::NotFound) return reply(404, false, "NotFound", "No such patient.");
    if (r != Result::Ok) return reply(400, false, "InvalidInput", "Update failed.");
    return reply(200, true, "Ok", "Patient information updated.");
}

Response apiDelete(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int id = 0;
    if (!readId(form, "id", id)) return reply(400, false, "InvalidInput", "Bad patient ID.");
    bool wasWaiting = false;
    if (g_clinic.remove(id, wasWaiting) != Result::Ok)
        return reply(404, false, "NotFound", "No such patient.");
    return reply(200, true, "Ok", "Patient record deleted.",
                 std::string("\"wasWaiting\":") + (wasWaiting ? "true" : "false"));
}

Response apiEnqueue(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int id = 0, doctorId = 0;
    if (!readId(form, "id", id) || !readId(form, "doctorId", doctorId))
        return reply(400, false, "InvalidInput", "Choose a patient and a doctor.");
    Result r = g_clinic.enqueue(id, doctorId);
    if (r == Result::NotFound) return reply(404, false, "NotFound", "No such patient.");
    if (r == Result::DoctorNotFound) return reply(404, false, "DoctorNotFound", "No such doctor.");
    if (r == Result::AlreadyWaiting) return reply(409, false, "AlreadyWaiting", "Patient is already waiting.");
    return reply(200, true, "Ok", "Added to the queue.",
                 "\"patient\":" + patientJson(*g_clinic.search(id)));
}

Response apiCancel(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int id = 0;
    if (!readId(form, "id", id)) return reply(400, false, "InvalidInput", "Bad patient ID.");
    Result r = g_clinic.cancel(id);
    if (r == Result::NotFound) return reply(404, false, "NotFound", "No such patient.");
    if (r == Result::NotWaiting) return reply(409, false, "NotWaiting", "Patient is not waiting.");
    return reply(200, true, "Ok", "Removed from the queue.");
}

Response apiCall(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    int doctorId = 0;
    if (!readId(form, "doctorId", doctorId)) return reply(400, false, "InvalidInput", "Choose a doctor.");
    Patient called;
    Result r = g_clinic.callNext(doctorId, called);        // Queue::dequeue of that doctor
    if (r == Result::DoctorNotFound) return reply(404, false, "DoctorNotFound", "No such doctor.");
    if (r == Result::QueueEmpty) return reply(409, false, "QueueEmpty", "The queue is empty.");
    if (r != Result::Ok) return reply(500, false, "Error", "Could not call the next patient.");
    return reply(200, true, "Ok", "Calling the next patient.", "\"patient\":" + patientJson(called));
}

Response apiSample() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_clinic.loadSample();
    return reply(200, true, "Ok", "Sample data loaded.");
}

// "Exit": stops the program. Only the computer that runs it may do this.
Response apiShutdown() {
    Response r = reply(200, true, "Ok", "The server is stopping.", "", false);
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(400));   // let the answer reach the page
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            persist();
        }
        std::cout << "\nServer stopped from the web page (Exit). Goodbye." << std::endl;
        std::_Exit(0);
    }).detach();
    return r;
}

// ---------------------------------------------------------------- public handlers
Response apiPublicDoctors() {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::ostringstream o;
    o << "{\"ok\":true," << hospitalJson() << ",\"minutesPerPatient\":" << kMinutesPerPatient << ",\"doctors\":[";
    bool first = true;
    for (const Doctor* d : g_clinic.doctors()) {
        if (!first) o << ",";
        first = false;
        o << doctorJson(*d, false);
    }
    o << "]}";
    Response r;
    r.body = o.str();
    return r;
}

Response publicReply(int status, bool ok, const std::string& code, const std::string& extra = "") {
    return reply(status, ok, code, ok ? "ok" : code, extra, false);
}

Response apiPublicBook(const std::map<std::string, std::string>& form) {
    PatientInput in = readInput(form, "reason");
    auto errors = validate(in, false);
    int doctorId = 0;
    if (!readId(form, "doctorId", doctorId)) errors["doctorId"] = "invalid";
    if (!errors.empty()) return publicReply(400, false, "InvalidInput", errorsJson(errors));
    std::lock_guard<std::mutex> lock(g_mutex);
    Patient out;
    Result r = g_clinic.bookOnline(doctorId, in.name, in.age, in.phone, in.diagnosis, out);
    if (r == Result::DoctorNotFound) return publicReply(404, false, "DoctorNotFound");
    if (r == Result::AlreadyWaiting)
        return publicReply(409, false, "AlreadyWaiting", "\"ticket\":" + ticketJson(out));
    if (r != Result::Ok) return publicReply(400, false, "InvalidInput");
    persist();
    return publicReply(200, true, "Ok", "\"ticket\":" + ticketJson(out));
}

// id + phone together act as the ticket's key: nobody can look at somebody else's ticket.
const Patient* ownTicket(const std::map<std::string, std::string>& form) {
    int id = 0;
    if (!readId(form, "id", id)) return nullptr;
    std::string phone;
    for (char c : trim(field(form, "phone"))) if (c != ' ' && c != '-') phone += c;
    const Patient* p = g_clinic.search(id);
    if (p == nullptr || p->phone != phone) return nullptr;
    return p;
}

Response apiPublicTicket(const std::string& query) {
    auto form = parseForm(query);
    std::lock_guard<std::mutex> lock(g_mutex);
    const Patient* p = ownTicket(form);
    if (p == nullptr) return publicReply(404, false, "NotFound");
    return publicReply(200, true, "Ok", "\"ticket\":" + ticketJson(*p));
}

Response apiPublicCancel(const std::map<std::string, std::string>& form) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const Patient* p = ownTicket(form);
    if (p == nullptr) return publicReply(404, false, "NotFound");
    int id = p->id;
    Result r = g_clinic.cancel(id);
    if (r == Result::NotWaiting) return publicReply(409, false, "NotWaiting", "\"ticket\":" + ticketJson(*g_clinic.search(id)));
    persist();
    return publicReply(200, true, "Ok", "\"ticket\":" + ticketJson(*g_clinic.search(id)));
}

// ---------------------------------------------------------------- routing
Response notFound() {
    Response r;
    r.status = 404;
    r.body = "{\"ok\":false,\"code\":\"NotFound\",\"message\":\"Unknown address.\"}";
    return r;
}

Response htmlPage(const std::string& html) {
    Response r;
    r.type = "text/html; charset=utf-8";
    r.body = html;
    return r;
}

// fromLocal = the request comes from this computer (the hospital staff).
Response route(const std::string& method, const std::string& target, const std::string& body,
               bool fromLocal) {
    std::string path = target, query;
    std::size_t qm = target.find('?');
    if (qm != std::string::npos) { path = target.substr(0, qm); query = target.substr(qm + 1); }

    const bool isGet = (method == "GET" || method == "HEAD");

    // ----- pages
    if (path == "/" || path == "/index.html") {
        if (!isGet) return reply(405, false, "MethodNotAllowed", "Use GET.", "", false);
        return htmlPage(fromLocal ? g_adminHtml : g_bookHtml);   // other devices land on the booking page
    }
    if (path == "/book" || path == "/book.html") {
        if (!isGet) return reply(405, false, "MethodNotAllowed", "Use GET.", "", false);
        return htmlPage(g_bookHtml);
    }
    if (path == "/healthz") {
        Response r;
        r.type = "text/plain; charset=utf-8";
        r.body = "ok";
        return r;
    }
    if (path == "/favicon.ico") {
        Response r;
        r.status = 204;
        return r;
    }

    // ----- public API (patients' phones)
    if (path == "/api/public/doctors") {
        if (!isGet) return reply(405, false, "MethodNotAllowed", "Use GET.", "", false);
        return apiPublicDoctors();
    }
    if (path == "/api/public/ticket") {
        if (!isGet) return reply(405, false, "MethodNotAllowed", "Use GET.", "", false);
        return apiPublicTicket(query);
    }
    if (path == "/api/public/book" || path == "/api/public/cancel") {
        if (method != "POST") return reply(405, false, "MethodNotAllowed", "Use POST.", "", false);
        auto form = parseForm(body);
        return path == "/api/public/book" ? apiPublicBook(form) : apiPublicCancel(form);
    }

    // ----- staff API: only from this computer
    if (path.rfind("/api/", 0) == 0) {
        if (!fromLocal)
            return reply(403, false, "Forbidden", "Staff functions work only on the hospital computer.", "", false);
        if (path == "/api/state") {
            if (!isGet) return reply(405, false, "MethodNotAllowed", "Use GET.", "", false);
            std::lock_guard<std::mutex> lock(g_mutex);
            Response r;
            r.body = stateJson();
            return r;
        }
        if (method != "POST") return reply(405, false, "MethodNotAllowed", "Use POST.", "", false);
        auto form = parseForm(body);
        if (path == "/api/hospital")       return apiHospital(form);
        if (path == "/api/doctor/add")     return apiDoctorAdd(form);
        if (path == "/api/doctor/delete")  return apiDoctorDelete(form);
        if (path == "/api/doctor/reset")   return apiDoctorReset(form);
        if (path == "/api/register")       return apiRegister(form);
        if (path == "/api/update")         return apiUpdate(form);
        if (path == "/api/delete")         return apiDelete(form);
        if (path == "/api/enqueue")        return apiEnqueue(form);
        if (path == "/api/cancel")         return apiCancel(form);
        if (path == "/api/call")           return apiCall(form);
        if (path == "/api/sample")         return apiSample();
        if (path == "/api/shutdown")       return apiShutdown();
    }
    return notFound();
}

// ---------------------------------------------------------------- HTTP plumbing
const char* statusText(int s) {
    switch (s) {
        case 200: return "OK";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 503: return "Service Unavailable";
        default:  return "Internal Server Error";
    }
}

void sendAll(sock_t fd, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        long n = sendSome(fd, data.data() + sent, data.size() - sent);
        if (n <= 0) return;
        sent += static_cast<std::size_t>(n);
    }
}

void sendResponse(sock_t fd, const Response& r, bool headOnly) {
    std::ostringstream h;
    h << "HTTP/1.1 " << r.status << " " << statusText(r.status) << "\r\n"
      << "Content-Type: " << r.type << "\r\n"
      << "Content-Length: " << r.body.size() << "\r\n"
      << "Cache-Control: no-store\r\n"
      << "X-Content-Type-Options: nosniff\r\n"
      << "Connection: close\r\n\r\n";
    sendAll(fd, h.str());
    if (!headOnly && r.status != 204) sendAll(fd, r.body);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void handleClient(sock_t fd) {
    struct Guard {
        sock_t fd;
        ~Guard() { closeSocket(fd); --g_connections; }
    } guard{fd};

    setTimeouts(fd, 10);
    const bool local = peerIsLocal(fd);

    std::string data;
    char buf[4096];
    std::size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
        if (data.size() > kMaxHeader) {
            Response r = reply(413, false, "TooLarge", "Request too large.", "", false);
            sendResponse(fd, r, false);
            return;
        }
        long n = recvSome(fd, buf, sizeof buf);
        if (n <= 0) return;
        data.append(buf, static_cast<std::size_t>(n));
        headerEnd = data.find("\r\n\r\n");
    }

    std::string head = data.substr(0, headerEnd);
    std::string method, target;
    {
        std::istringstream line(head.substr(0, head.find("\r\n")));
        std::string version;
        line >> method >> target >> version;
    }
    if (method.empty() || target.empty() || target[0] != '/') {
        sendResponse(fd, reply(400, false, "BadRequest", "Bad request.", "", false), false);
        return;
    }

    std::size_t contentLength = 0;
    std::string lowerHead = lower(head);
    std::size_t cl = lowerHead.find("\r\ncontent-length:");
    if (cl != std::string::npos) {
        contentLength = static_cast<std::size_t>(std::strtoul(head.c_str() + cl + 17, nullptr, 10));
    }
    if (contentLength > kMaxBody) {
        sendResponse(fd, reply(413, false, "TooLarge", "Request too large.", "", false), false);
        return;
    }

    std::string body = data.substr(headerEnd + 4);
    while (body.size() < contentLength) {
        long n = recvSome(fd, buf, sizeof buf);
        if (n <= 0) return;
        body.append(buf, static_cast<std::size_t>(n));
    }
    body.resize(contentLength);

    Response res = route(method, target, body, local);
    sendResponse(fd, res, method == "HEAD");
}

bool loadFile(const std::string& path, std::string& out) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Find one web page. Order: PUBLIC_DIR, public/ near the current folder or the
// program, and finally the copy built into the program. Returns where it came from.
std::string loadPage(const std::string& file, std::string& out, const unsigned char* embedded,
                     std::size_t embeddedSize) {
    std::vector<std::string> candidates;
    std::string custom = envVar("PUBLIC_DIR");
    if (!custom.empty()) candidates.push_back(custom + "/" + file);
    const char* rel[] = {"public/", "../public/", "../../public/", "../../../public/"};
    const std::string base[] = {std::string(), exeDir()};
    for (const std::string& b : base) {
        if (&b == &base[1] && b.empty()) continue;
        for (const char* r : rel) candidates.push_back(b + r + file);
    }
    for (const std::string& path : candidates) {
        if (loadFile(path, out)) return path;
    }
    if (embedded != nullptr && embeddedSize > 1) {
        out.assign(reinterpret_cast<const char*>(embedded), embeddedSize - 1);
        return "(built into the program)";
    }
    return std::string();
}

void waitBeforeClosing() {
#ifdef _WIN32
    std::cout << "\nPress any key to close this window..." << std::endl;
    std::system("pause > nul");
#endif
}

int failStart(const std::string& message) {
    std::cerr << "\n[Error] " << message << std::endl;
    waitBeforeClosing();
    return 1;
}

}  // namespace

int main() {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return failStart("Could not start Winsock.");
#else
    ::signal(SIGPIPE, SIG_IGN);
#endif

#if HAS_EMBEDDED_PAGE
    const unsigned char* eAdmin = kEmbeddedAdmin; const std::size_t nAdmin = sizeof(kEmbeddedAdmin);
    const unsigned char* eBook = kEmbeddedBook;   const std::size_t nBook = sizeof(kEmbeddedBook);
#else
    const unsigned char* eAdmin = nullptr; const std::size_t nAdmin = 0;
    const unsigned char* eBook = nullptr;  const std::size_t nBook = 0;
#endif
    std::string adminFrom = loadPage("index.html", g_adminHtml, eAdmin, nAdmin);
    std::string bookFrom = loadPage("book.html", g_bookHtml, eBook, nBook);
    if (adminFrom.empty() || bookFrom.empty())
        return failStart("Cannot find public/index.html and public/book.html. Keep the 'public' folder next to the program.");

    // Data file: DATA_FILE, otherwise hospital_data.txt in the current folder.
    std::string dataEnv = envVar("DATA_FILE");
    if (!dataEnv.empty()) g_dataPath = dataEnv;
    bool restored = g_clinic.load(g_dataPath);

    // Default: this computer only. HOST=0.0.0.0 lets phones on the same Wi-Fi open the booking page
    // (the staff pages still answer only to this computer).
    int firstPort = 8080;
    std::string portEnv = envVar("PORT");
    if (!portEnv.empty()) {
        int value = std::atoi(portEnv.c_str());
        if (value > 0 && value < 65536) firstPort = value;
    }
    const int lastPort = portEnv.empty() ? firstPort + 9 : firstPort;   // try 8080..8089 by default
    std::string host = envVar("HOST");
    if (host.empty()) host = "127.0.0.1";
    g_phoneMode = (host != "127.0.0.1");

    sock_t server = kBadSocket;
    int port = firstPort;
    for (; port <= lastPort; ++port) {
        server = ::socket(AF_INET, SOCK_STREAM, 0);
        if (server == kBadSocket) return failStart("Could not create a network socket.");
#ifndef _WIN32
        int yes = 1;
        setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1)
            return failStart("HOST must be an IPv4 address, for example 127.0.0.1");
        addr.sin_port = htons(static_cast<unsigned short>(port));
        if (::bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0 &&
            ::listen(server, 128) == 0) break;
        closeSocket(server);
        server = kBadSocket;
    }
    if (server == kBadSocket)
        return failStart("Could not open port " + std::to_string(firstPort) +
                         (lastPort > firstPort ? " (or the next 9 ports)" : "") +
                         ". Close the other program that uses it and try again.");
    g_port = port;
    if (g_phoneMode) g_lanIps = lanAddresses();

    const std::string url = "http://localhost:" + std::to_string(port) + "/";
    std::cout << "==============================================\n"
              << "  Hospital Queue System (C++ server)\n"
              << "==============================================\n"
              << "  Staff dashboard (this computer):  " << url << "\n"
              << "  Patient booking page:             " << url << "book\n";
    if (g_phoneMode) {
        if (g_lanIps.empty()) {
            std::cout << "  Phones: connect to the same Wi-Fi and open  http://<this-computer-IP>:" << port << "/\n";
        } else {
            for (const std::string& ip : g_lanIps)
                std::cout << "  FOR PHONES (same Wi-Fi):          http://" << ip << ":" << port << "/\n";
        }
    } else {
        std::cout << "  Phones: not enabled (use Run-Phone.bat to allow them)\n";
    }
    std::cout << "  Data file: " << g_dataPath << (restored ? "  (previous data loaded)" : "  (new)") << "\n"
              << "  Stop the server: press Ctrl+C, use Exit in the page, or close this window.\n"
              << "==============================================" << std::endl;

#ifdef _WIN32
    if (envVar("NO_BROWSER").empty()) {
        std::string cmd = "start \"\" \"" + url + "\"";   // opens the default browser
        std::system(cmd.c_str());
    }
#endif

    while (true) {
        sock_t client = ::accept(server, nullptr, nullptr);
        if (client == kBadSocket) continue;
        if (++g_connections > kMaxConnections) {
            Response r = reply(503, false, "Busy", "Server is busy. Try again.", "", false);
            sendResponse(client, r, false);
            closeSocket(client);
            --g_connections;
            continue;
        }
        try {
            std::thread(handleClient, client).detach();
        } catch (...) {
            closeSocket(client);
            --g_connections;
        }
    }
}
