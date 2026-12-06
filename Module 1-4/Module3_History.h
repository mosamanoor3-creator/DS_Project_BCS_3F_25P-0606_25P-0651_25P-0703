#ifndef MODULE3_HISTORY_H
#define MODULE3_HISTORY_H

#include <string>
#include "CoreEntities.h"
#include "Module1_Registry.h"
#include "Module2_Dispatch.h"

// ============================================================================
// MODULE 3: COMMAND HISTORY, UNDO & REDO (DOUBLY-LINKED LIST + STACKS)
// Author: Osama Noor (25P-0606)
// ============================================================================

struct LogNode {
    std::string actionDescription;
    std::string callsign;
    int tickNumber;
    LogNode* prev;
    LogNode* next;

    LogNode(const std::string& act, const std::string& cs, int tick)
        : actionDescription(act), callsign(cs), tickNumber(tick), prev(nullptr), next(nullptr) {}
};

class CommandHistory {
private:
    LogNode* logHead;
    LogNode* logTail;
    CommandSnapshot* undoTop;
    CommandSnapshot* redoTop;

    // Pops and deletes all snapshot nodes in a stack
    void clearStack(CommandSnapshot*& top);

public:
    CommandHistory();
    ~CommandHistory();

    // Clears the doubly-linked command log and both undo/redo stacks
    void reset();

    // Appends an action entry to the doubly-linked command log
    void logCommand(const std::string& action, const std::string& callsign, int tick = 0);

    // Saves a flight state snapshot onto the undo stack and clears redo history
    void pushSnapshot(Flight* f, const std::string& actionType);

    // Reverts the last state-modifying command and syncs dispatch structures
    bool undo(Registration& registry, EmergencyLanding& dispatch, int currentTick);

    // Re-applies the last undone command and syncs dispatch structures
    bool redo(Registration& registry, EmergencyLanding& dispatch, int currentTick);

    // Walks backward from logTail to display the most recent commands
    void displayHistory(int count = 10) const;

    // Displays the single most recent command issued
    void displayLastCommand() const;
};

#endif // MODULE3_HISTORY_H
