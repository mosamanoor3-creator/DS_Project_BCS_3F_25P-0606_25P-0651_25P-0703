#ifndef CORE_ENTITIES_H
#define CORE_ENTITIES_H

#include <string>

// ============================================================================
// CORE GAME ENTITIES (Osama Noor - 25P-0606)
// Shared data structures used across Modules 1-4 and the simulation engine.
// ============================================================================

struct Flight {
    std::string callsign;
    std::string aircraftType;
    std::string airline;
    std::string origin;
    std::string destination;
    int passengerCount;
    int fuelRemaining;      // measured in ticks
    std::string currentSector;
    std::string plannedRunway;   // initial target runway displayed on radar
    std::string assignedRunway;  // active cleared runway (empty until CRO clears/reroutes)
    int arrivalTick;
    int priorityLevel;      // 1=War, 2=Hijack, 3=Cyber, 4=Missing, 5=Fuel, 6=Medical, 7=Weather, 8=Mechanical, 9=Normal
    std::string status;
    int ticksInEmergency;

    Flight() {
        passengerCount = 0;
        fuelRemaining = 10;
        arrivalTick = 0;
        priorityLevel = 9;
        status = "Active";
        ticksInEmergency = 0;
    }
};

struct CrewMember {
    std::string employeeID;
    std::string name;
    std::string role;
    std::string assignedCallsign;
};

struct MissingFlight {
    std::string flightName;
    std::string lastKnownSector;
    int tickWindow;
    int credibilityThreshold;
    int spawnTick;
    bool located;
    MissingFlight* next;

    MissingFlight()
        : tickWindow(9), credibilityThreshold(54), spawnTick(0), located(false), next(nullptr) {}
};

struct CommandSnapshot {
    std::string actionType;
    std::string callsign;
    std::string prevRunway;
    int prevPriority;
    std::string prevSector;
    std::string prevStatus;
    CommandSnapshot* next;

    CommandSnapshot() : prevPriority(9), next(nullptr) {}
};

struct RouteResult {
    std::string path[30];
    int hopCount;
    int totalSeconds;
    bool reachable;

    RouteResult() : hopCount(0), totalSeconds(0), reachable(false) {}
};

#endif // CORE_ENTITIES_H
