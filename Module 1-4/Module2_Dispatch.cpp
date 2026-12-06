#include "Module2_Dispatch.h"
#include <iostream>

using namespace std;

// ============================================================================
// EmergencyLanding Implementation
// ============================================================================

bool EmergencyLanding::hasHigherUrgency(Flight* a, Flight* b) const {
    if (a->priorityLevel != b->priorityLevel) {
        return a->priorityLevel < b->priorityLevel;
    }
    return a->arrivalTick < b->arrivalTick;
}

void EmergencyLanding::heapifyUp(int index) {
    while (index > 0) {
        int parent = (index - 1) / 2;
        if (hasHigherUrgency(emergencyHeap[index], emergencyHeap[parent])) {
            Flight* temp = emergencyHeap[index];
            emergencyHeap[index] = emergencyHeap[parent];
            emergencyHeap[parent] = temp;
            index = parent;
        } else {
            break;
        }
    }
}

void EmergencyLanding::heapifyDown(int index) {
    while (true) {
        int left = 2 * index + 1;
        int right = 2 * index + 2;
        int smallest = index;
        if (left < heapSize && hasHigherUrgency(emergencyHeap[left], emergencyHeap[smallest])) {
            smallest = left;
        }
        if (right < heapSize && hasHigherUrgency(emergencyHeap[right], emergencyHeap[smallest])) {
            smallest = right;
        }
        if (smallest != index) {
            Flight* temp = emergencyHeap[index];
            emergencyHeap[index] = emergencyHeap[smallest];
            emergencyHeap[smallest] = temp;
            index = smallest;
        } else {
            break;
        }
    }
}

EmergencyLanding::EmergencyLanding() : qFront(0), qRear(-1), qSize(0), heapSize(0) {}

void EmergencyLanding::reset() {
    qFront = 0;
    qRear = -1;
    qSize = 0;
    heapSize = 0;
}

bool EmergencyLanding::enqueueNormal(Flight* f) {
    if (!f || qSize >= QUEUE_CAP) return false;
    qRear = (qRear + 1) % QUEUE_CAP;
    normalQueue[qRear] = f;
    qSize++;
    return true;
}

Flight* EmergencyLanding::dequeueNormal() {
    if (qSize == 0) return nullptr;
    Flight* f = normalQueue[qFront];
    qFront = (qFront + 1) % QUEUE_CAP;
    qSize--;
    return f;
}

Flight* EmergencyLanding::frontNormal() const {
    return (qSize == 0) ? nullptr : normalQueue[qFront];
}

bool EmergencyLanding::isEmptyNormal() const {
    return qSize == 0;
}

bool EmergencyLanding::insertEmergency(Flight* f) {
    if (!f || heapSize >= HEAP_CAP) return false;
    emergencyHeap[heapSize] = f;
    heapifyUp(heapSize);
    heapSize++;
    return true;
}

Flight* EmergencyLanding::extractMin() {
    if (heapSize == 0) return nullptr;
    Flight* top = emergencyHeap[0];
    emergencyHeap[0] = emergencyHeap[heapSize - 1];
    heapSize--;
    if (heapSize > 0) heapifyDown(0);
    return top;
}

Flight* EmergencyLanding::peekMin() const {
    return (heapSize == 0) ? nullptr : emergencyHeap[0];
}

bool EmergencyLanding::isEmptyHeap() const {
    return heapSize == 0;
}

int EmergencyLanding::getEmergencyCount() const {
    return heapSize;
}

void EmergencyLanding::rebuildHeap() {
    for (int i = (heapSize / 2) - 1; i >= 0; i--) {
        heapifyDown(i);
    }
}

void EmergencyLanding::removeFlightReference(const string& callsign) {
    if (qSize > 0) {
        Flight* temp[QUEUE_CAP];
        int newCount = 0;
        for (int i = 0; i < qSize; i++) {
            Flight* curr = normalQueue[(qFront + i) % QUEUE_CAP];
            if (curr->callsign != callsign) {
                temp[newCount++] = curr;
            }
        }
        qFront = 0;
        qRear = newCount - 1;
        qSize = newCount;
        for (int i = 0; i < newCount; i++) normalQueue[i] = temp[i];
    }
    for (int i = 0; i < heapSize; i++) {
        if (emergencyHeap[i]->callsign == callsign) {
            emergencyHeap[i] = emergencyHeap[heapSize - 1];
            heapSize--;
            rebuildHeap();
            break;
        }
    }
}

void EmergencyLanding::syncFlightPlacement(Flight* f) {
    if (!f) return;
    removeFlightReference(f->callsign);
    if (f->priorityLevel == 9) {
        enqueueNormal(f);
    } else {
        insertEmergency(f);
    }
}

void EmergencyLanding::displayNormalQueue() const {
    cout << "\n--- Normal Landing Queue (FIFO) ---\n";
    if (qSize == 0) {
        cout << "  (Empty)\n";
        return;
    }
    for (int i = 0; i < qSize; i++) {
        Flight* f = normalQueue[(qFront + i) % QUEUE_CAP];
        cout << "  " << (i + 1) << ". " << f->callsign << " | Sector: " << f->currentSector
             << " | Fuel: " << f->fuelRemaining << "\n";
    }
}

void EmergencyLanding::displayHeap() const {
    cout << "\n--- Emergency Dispatch Priority Heap ---\n";
    if (heapSize == 0) {
        cout << "  (No active emergencies in dispatch heap)\n";
        return;
    }
    for (int i = 0; i < heapSize; i++) {
        Flight* f = emergencyHeap[i];
        cout << "  [P" << f->priorityLevel << "] " << f->callsign
             << " | Arrived Tick: " << f->arrivalTick
             << " | Fuel: " << f->fuelRemaining
             << " | Sector: " << f->currentSector << "\n";
    }
}
