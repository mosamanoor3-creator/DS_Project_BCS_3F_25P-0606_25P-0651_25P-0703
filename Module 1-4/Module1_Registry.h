#ifndef MODULE1_REGISTRY_H
#define MODULE1_REGISTRY_H

#include <string>
#include "CoreEntities.h"

// ============================================================================
// MODULE 1: AIRCRAFT & CREW REGISTRY (SINGLY-LINKED LIST + LINEAR PROBING HASH)
// Author: Osama Noor (25P-0606)
// ============================================================================

struct FlightNode {
    Flight* data;
    FlightNode* next;
    FlightNode(Flight* f) : data(f), next(nullptr) {}
};

struct CrewNode {
    CrewMember data;
    CrewNode* next;
    CrewNode(const CrewMember& c) : data(c), next(nullptr) {}
};

class CallsignHashTable {
private:
    static const int TABLE_SIZE = 101; // Prime size for linear probing

    struct HashSlot {
        std::string key;
        Flight* value;
        int state; // 0 = EMPTY, 1 = OCCUPIED, 2 = TOMBSTONE
        HashSlot() : key(""), value(nullptr), state(0) {}
    };

    HashSlot hanger[TABLE_SIZE];
    int activeCount;
    int totalCollisions;

    // Computes djb2 hash modulo TABLE_SIZE
    int computeHash(const std::string& key) const;

public:
    CallsignHashTable();

    // Inserts or updates a flight pointer by callsign using linear probing
    bool insert(const std::string& callsign, Flight* flightPtr);

    // Finds a flight pointer by callsign in expected O(1) time
    Flight* find(const std::string& callsign) const;

    // Marks a slot as TOMBSTONE so probe chains remain intact
    bool remove(const std::string& callsign);

    // Prints active entries, load factor, total collisions, and longest probe run
    void displayStats() const;

    // Resets all slots and counters
    void clear();
};

class Registration {
private:
    FlightNode* flightHead;
    FlightNode* flightTail;
    CrewNode* crewHead;
    CrewNode* crewTail;
    CallsignHashTable lookupTable;
    int flightCount;

public:
    Registration();
    ~Registration();

    // Frees all flight and crew nodes and clears the hash table
    void clearAll();

    // Appends a unique flight to the singly-linked list and indexes it in the hash table
    bool addFlight(Flight* newFlight);

    // Removes a flight from the linked list, hash table, and frees its memory
    bool removeFlight(const std::string& callsign);

    // Looks up a flight by callsign via the hash table
    Flight* findFlight(const std::string& callsign) const;

    FlightNode* getHead() const;
    int getFlightCount() const;

    // Appends a crew member record to the crew singly-linked list
    void addCrew(const CrewMember& member);

    // Displays all registered flights in tabular form
    void displayAllFlights() const;

    // Displays all registered crew members
    void displayAllCrew() const;

    // Displays hash table diagnostic statistics
    void showHashStats() const;
};

#endif // MODULE1_REGISTRY_H
