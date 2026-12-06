#include "Module1_Registry.h"
#include <iostream>
#include <iomanip>

using namespace std;

// ============================================================================
// CallsignHashTable Implementation
// ============================================================================

int CallsignHashTable::computeHash(const string& key) const {
    unsigned long hash = 5381;
    for (size_t i = 0; i < key.length(); i++) {
        hash = ((hash << 5) + hash) + static_cast<unsigned char>(key[i]);
    }
    return static_cast<int>(hash % TABLE_SIZE);
}

CallsignHashTable::CallsignHashTable() : activeCount(0), totalCollisions(0) {}

bool CallsignHashTable::insert(const string& callsign, Flight* flightPtr) {
    if (activeCount >= TABLE_SIZE - 1) return false;
    int idx = computeHash(callsign);
    int firstTombstone = -1;

    for (int step = 0; step < TABLE_SIZE; step++) {
        int probe = (idx + step) % TABLE_SIZE;
        if (hanger[probe].state == 1 && hanger[probe].key == callsign) {
            hanger[probe].value = flightPtr;
            return true;
        }
        if (hanger[probe].state == 2 && firstTombstone == -1) {
            firstTombstone = probe;
        }
        if (hanger[probe].state == 0) {
            int target = (firstTombstone != -1) ? firstTombstone : probe;
            hanger[target].key = callsign;
            hanger[target].value = flightPtr;
            hanger[target].state = 1;
            activeCount++;
            if (step > 0) totalCollisions++;
            return true;
        }
    }
    return false;
}

Flight* CallsignHashTable::find(const string& callsign) const {
    int idx = computeHash(callsign);
    for (int step = 0; step < TABLE_SIZE; step++) {
        int probe = (idx + step) % TABLE_SIZE;
        if (hanger[probe].state == 0) return nullptr;
        if (hanger[probe].state == 1 && hanger[probe].key == callsign) {
            return hanger[probe].value;
        }
    }
    return nullptr;
}

bool CallsignHashTable::remove(const string& callsign) {
    int idx = computeHash(callsign);
    for (int step = 0; step < TABLE_SIZE; step++) {
        int probe = (idx + step) % TABLE_SIZE;
        if (hanger[probe].state == 0) return false;
        if (hanger[probe].state == 1 && hanger[probe].key == callsign) {
            hanger[probe].state = 2; // Tombstone preserves probe chain
            hanger[probe].value = nullptr;
            activeCount--;
            return true;
        }
    }
    return false;
}

void CallsignHashTable::displayStats() const {
    int longestChain = 0;
    for (int i = 0; i < TABLE_SIZE; i++) {
        if (hanger[i].state == 1) {
            int chain = 0;
            int probe = i;
            while (hanger[probe].state != 0 && chain < TABLE_SIZE) {
                chain++;
                probe = (probe + 1) % TABLE_SIZE;
            }
            if (chain > longestChain) longestChain = chain;
        }
    }
    double loadFactor = static_cast<double>(activeCount) / TABLE_SIZE;
    cout << "\n--- Hash Table Diagnostics ---\n";
    cout << "Active Entries    : " << activeCount << " / " << TABLE_SIZE << "\n";
    cout << "Load Factor       : " << fixed << setprecision(2) << loadFactor << "\n";
    cout << "Total Collisions  : " << totalCollisions << "\n";
    cout << "Longest Probe Run : " << longestChain << "\n";
}

void CallsignHashTable::clear() {
    for (int i = 0; i < TABLE_SIZE; i++) {
        hanger[i].key = "";
        hanger[i].value = nullptr;
        hanger[i].state = 0;
    }
    activeCount = 0;
    totalCollisions = 0;
}

// ============================================================================
// Registration Implementation
// ============================================================================

Registration::Registration()
    : flightHead(nullptr), flightTail(nullptr), crewHead(nullptr), crewTail(nullptr), flightCount(0) {}

Registration::~Registration() {
    clearAll();
}

void Registration::clearAll() {
    while (flightHead != nullptr) {
        FlightNode* temp = flightHead;
        flightHead = flightHead->next;
        delete temp->data;
        delete temp;
    }
    flightTail = nullptr;
    flightCount = 0;

    while (crewHead != nullptr) {
        CrewNode* temp = crewHead;
        crewHead = crewHead->next;
        delete temp;
    }
    crewTail = nullptr;
    lookupTable.clear();
}

bool Registration::addFlight(Flight* newFlight) {
    if (!newFlight) return false;
    if (lookupTable.find(newFlight->callsign) != nullptr) {
        cout << "[ATC Error] Flight " << newFlight->callsign << " is already registered.\n";
        delete newFlight;
        return false;
    }
    FlightNode* node = new FlightNode(newFlight);
    if (!flightHead) {
        flightHead = flightTail = node;
    } else {
        flightTail->next = node;
        flightTail = node;
    }
    lookupTable.insert(newFlight->callsign, newFlight);
    flightCount++;
    return true;
}

bool Registration::removeFlight(const string& callsign) {
    FlightNode* curr = flightHead;
    FlightNode* prev = nullptr;
    while (curr != nullptr) {
        if (curr->data->callsign == callsign) {
            if (prev == nullptr) {
                flightHead = curr->next;
            } else {
                prev->next = curr->next;
            }
            if (curr == flightTail) {
                flightTail = prev;
            }
            lookupTable.remove(callsign);
            delete curr->data;
            delete curr;
            flightCount--;
            return true;
        }
        prev = curr;
        curr = curr->next;
    }
    return false;
}

Flight* Registration::findFlight(const string& callsign) const {
    return lookupTable.find(callsign);
}

FlightNode* Registration::getHead() const {
    return flightHead;
}

int Registration::getFlightCount() const {
    return flightCount;
}

void Registration::addCrew(const CrewMember& member) {
    CrewNode* node = new CrewNode(member);
    if (!crewHead) {
        crewHead = crewTail = node;
    } else {
        crewTail->next = node;
        crewTail = node;
    }
}

void Registration::displayAllFlights() const {
    if (!flightHead) {
        cout << "[ATC Info] No active flights currently in airspace.\n";
        return;
    }
    cout << "\n====================================================================================================\n";
    cout << left << setw(10) << "Callsign" << setw(16) << "Aircraft" << setw(11) << "Airline"
         << setw(22) << "Current Sector" << setw(17) << "Cleared Runway" << setw(7) << "Fuel"
         << setw(9) << "Priority" << "Status\n";
    cout << "----------------------------------------------------------------------------------------------------\n";
    FlightNode* curr = flightHead;
    while (curr != nullptr) {
        Flight* f = curr->data;
        cout << left << setw(10) << f->callsign
             << setw(16) << f->aircraftType
             << setw(11) << f->airline
             << setw(22) << f->currentSector
             << setw(17) << (f->assignedRunway.empty() ? ("(" + f->plannedRunway + ")") : f->assignedRunway)
             << setw(7) << f->fuelRemaining
             << setw(9) << f->priorityLevel
             << f->status << "\n";
        curr = curr->next;
    }
    cout << "====================================================================================================\n";
}

void Registration::displayAllCrew() const {
    if (!crewHead) {
        cout << "[ATC Info] No crew records loaded.\n";
        return;
    }
    cout << "\n--- Registered Flight Crew ---\n";
    cout << left << setw(12) << "EmployeeID" << setw(23) << "Name" << setw(22) << "Role" << "Assigned Flight\n";
    cout << "-------------------------------------------------------------------------\n";
    CrewNode* curr = crewHead;
    while (curr != nullptr) {
        cout << left << setw(12) << curr->data.employeeID
             << setw(23) << curr->data.name
             << setw(22) << curr->data.role
             << curr->data.assignedCallsign << "\n";
        curr = curr->next;
    }
}

void Registration::showHashStats() const {
    lookupTable.displayStats();
}
