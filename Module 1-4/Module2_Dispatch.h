#ifndef MODULE2_DISPATCH_H
#define MODULE2_DISPATCH_H

#include <string>
#include "CoreEntities.h"

// ============================================================================
// MODULE 2: LANDING & EMERGENCY DISPATCH (CIRCULAR QUEUE + MIN-HEAP)
// Author: Osama Noor (25P-0606)
// ============================================================================

class EmergencyLanding {
private:
    static const int QUEUE_CAP = 64;
    Flight* normalQueue[QUEUE_CAP];
    int qFront;
    int qRear;
    int qSize;

    static const int HEAP_CAP = 64;
    Flight* emergencyHeap[HEAP_CAP];
    int heapSize;

    // Comparator: lower priorityLevel is higher urgency; ties broken by earlier arrivalTick
    bool hasHigherUrgency(Flight* a, Flight* b) const;

    // Restores min-heap property bottom-up
    void heapifyUp(int index);

    // Restores min-heap property top-down
    void heapifyDown(int index);

public:
    EmergencyLanding();

    // Clears both the circular queue and the emergency min-heap
    void reset();

    // Circular FIFO queue operations for normal (Priority 9) arrivals
    bool enqueueNormal(Flight* f);
    Flight* dequeueNormal();
    Flight* frontNormal() const;
    bool isEmptyNormal() const;

    // Binary min-heap operations for emergency (Priority 1-8) flights
    bool insertEmergency(Flight* f);
    Flight* extractMin();
    Flight* peekMin() const;
    bool isEmptyHeap() const;
    int getEmergencyCount() const;

    // Rebuilds the min-heap in O(n) using Floyd's bottom-up heapify
    void rebuildHeap();

    // Removes all references to a callsign from both the queue and the heap
    void removeFlightReference(const std::string& callsign);

    // Places a flight into the queue (P9) or heap (P1-P8) according to its current priority
    void syncFlightPlacement(Flight* f);

    // Display helpers
    void displayNormalQueue() const;
    void displayHeap() const;
};

#endif // MODULE2_DISPATCH_H
