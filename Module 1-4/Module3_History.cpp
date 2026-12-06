#include "Module3_History.h"
#include <iostream>

using namespace std;

// ============================================================================
// CommandHistory Implementation
// ============================================================================

void CommandHistory::clearStack(CommandSnapshot*& top) {
    while (top != nullptr) {
        CommandSnapshot* temp = top;
        top = top->next;
        delete temp;
    }
}

CommandHistory::CommandHistory()
    : logHead(nullptr), logTail(nullptr), undoTop(nullptr), redoTop(nullptr) {}

CommandHistory::~CommandHistory() {
    reset();
}

void CommandHistory::reset() {
    while (logHead != nullptr) {
        LogNode* temp = logHead;
        logHead = logHead->next;
        delete temp;
    }
    logTail = nullptr;
    clearStack(undoTop);
    clearStack(redoTop);
}

void CommandHistory::logCommand(const string& action, const string& callsign, int tick) {
    LogNode* node = new LogNode(action, callsign, tick);
    if (!logHead) {
        logHead = logTail = node;
    } else {
        logTail->next = node;
        node->prev = logTail;
        logTail = node;
    }
}

void CommandHistory::pushSnapshot(Flight* f, const string& actionType) {
    if (!f) return;
    CommandSnapshot* snap = new CommandSnapshot();
    snap->actionType = actionType;
    snap->callsign = f->callsign;
    snap->prevRunway = f->assignedRunway;
    snap->prevPriority = f->priorityLevel;
    snap->prevSector = f->currentSector;
    snap->prevStatus = f->status;
    snap->next = undoTop;
    undoTop = snap;
    clearStack(redoTop);
}

bool CommandHistory::undo(Registration& registry, EmergencyLanding& dispatch, int currentTick) {
    if (!undoTop) {
        cout << "[ATC Error] Nothing to undo.\n";
        return false;
    }
    CommandSnapshot* snap = undoTop;
    undoTop = undoTop->next;
    Flight* f = registry.findFlight(snap->callsign);
    if (!f) {
        cout << "[ATC Error] Flight " << snap->callsign << " is no longer active; cannot restore snapshot.\n";
        delete snap;
        return false;
    }
    CommandSnapshot* redoSnap = new CommandSnapshot();
    redoSnap->actionType = snap->actionType;
    redoSnap->callsign = f->callsign;
    redoSnap->prevRunway = f->assignedRunway;
    redoSnap->prevPriority = f->priorityLevel;
    redoSnap->prevSector = f->currentSector;
    redoSnap->prevStatus = f->status;
    redoSnap->next = redoTop;
    redoTop = redoSnap;

    f->assignedRunway = snap->prevRunway;
    f->priorityLevel = snap->prevPriority;
    f->currentSector = snap->prevSector;
    f->status = snap->prevStatus;
    dispatch.syncFlightPlacement(f);

    logCommand("UNDO: " + snap->actionType, snap->callsign, currentTick);
    cout << "[ATC] Undid '" << snap->actionType << "' on flight " << snap->callsign << ".\n";
    delete snap;
    return true;
}

bool CommandHistory::redo(Registration& registry, EmergencyLanding& dispatch, int currentTick) {
    if (!redoTop) {
        cout << "[ATC Error] Nothing to redo.\n";
        return false;
    }
    CommandSnapshot* snap = redoTop;
    redoTop = redoTop->next;
    Flight* f = registry.findFlight(snap->callsign);
    if (!f) {
        delete snap;
        return false;
    }
    CommandSnapshot* undoSnap = new CommandSnapshot();
    undoSnap->actionType = snap->actionType;
    undoSnap->callsign = f->callsign;
    undoSnap->prevRunway = f->assignedRunway;
    undoSnap->prevPriority = f->priorityLevel;
    undoSnap->prevSector = f->currentSector;
    undoSnap->prevStatus = f->status;
    undoSnap->next = undoTop;
    undoTop = undoSnap;

    f->assignedRunway = snap->prevRunway;
    f->priorityLevel = snap->prevPriority;
    f->currentSector = snap->prevSector;
    f->status = snap->prevStatus;
    dispatch.syncFlightPlacement(f);

    logCommand("REDO: " + snap->actionType, snap->callsign, currentTick);
    cout << "[ATC] Redid '" << snap->actionType << "' on flight " << snap->callsign << ".\n";
    delete snap;
    return true;
}

void CommandHistory::displayHistory(int count) const {
    cout << "\n--- Recent Command Log ---\n";
    LogNode* curr = logTail;
    int printed = 0;
    while (curr != nullptr && printed < count) {
        cout << "  [Tick " << curr->tickNumber << "] " << curr->actionDescription
             << " (" << curr->callsign << ")\n";
        curr = curr->prev;
        printed++;
    }
    if (printed == 0) cout << "  (No commands logged yet)\n";
}

void CommandHistory::displayLastCommand() const {
    if (!logTail) {
        cout << "[ATC Info] No commands issued yet.\n";
        return;
    }
    cout << "Last Command: [Tick " << logTail->tickNumber << "] "
         << logTail->actionDescription << " -> " << logTail->callsign << "\n";
}
