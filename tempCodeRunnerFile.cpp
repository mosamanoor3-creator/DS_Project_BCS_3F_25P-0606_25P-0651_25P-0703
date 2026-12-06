#include <iostream>
#include <fstream>
#include <string>
#include <iomanip>
#include <ctime>
#include <cstdlib>

using namespace std;

// ============================================================================
// CORE GAME ENTITIES
// ============================================================================

struct Flight {
    string callsign;
    string aircraftType;
    string airline;
    string origin;
    string destination;
    int passengerCount;
    int fuelRemaining;      // measured in ticks
    string currentSector;
    string plannedRunway;   // initial target runway displayed on radar
    string assignedRunway;  // active cleared runway (empty until CRO clears/reroutes)
    int arrivalTick;
    int priorityLevel;      // 1=War, 2=Hijack, 3=Cyber, 4=Missing, 5=Fuel, 6=Medical, 7=Weather, 8=Mechanical, 9=Normal
    string status;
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
    string employeeID;
    string name;
    string role;
    string assignedCallsign;
};

struct MissingFlight {
    string flightName;
    string lastKnownSector;
    int tickWindow;
    int credibilityThreshold;
    int spawnTick;
    bool located;
    MissingFlight* next;

    MissingFlight()
        : tickWindow(9), credibilityThreshold(54), spawnTick(0), located(false), next(nullptr) {}
};

struct CommandSnapshot {
    string actionType;
    string callsign;
    string prevRunway;
    int prevPriority;
    string prevSector;
    string prevStatus;
    CommandSnapshot* next;

    CommandSnapshot() : prevPriority(9), next(nullptr) {}
};

struct RouteResult {
    string path[30];
    int hopCount;
    int totalSeconds;
    bool reachable;

    RouteResult() : hopCount(0), totalSeconds(0), reachable(false) {}
};

// ============================================================================
// MODULE 1: AIRCRAFT & CREW REGISTRY (SINGLY-LINKED LIST + LINEAR PROBING HASH)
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
        string key;
        Flight* value;
        int state; // 0 = EMPTY, 1 = OCCUPIED, 2 = TOMBSTONE
        HashSlot() : key(""), value(nullptr), state(0) {}
    };

    HashSlot hanger[TABLE_SIZE];
    int activeCount;
    int totalCollisions;

    int computeHash(const string& key) const {
        unsigned long hash = 5381;
        for (size_t i = 0; i < key.length(); i++) {
            hash = ((hash << 5) + hash) + static_cast<unsigned char>(key[i]);
        }
        return static_cast<int>(hash % TABLE_SIZE);
    }

public:
    CallsignHashTable() : activeCount(0), totalCollisions(0) {}

    bool insert(const string& callsign, Flight* flightPtr) {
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

    Flight* find(const string& callsign) const {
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

    bool remove(const string& callsign) {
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

    void displayStats() const {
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

    void clear() {
        for (int i = 0; i < TABLE_SIZE; i++) {
            hanger[i].key = "";
            hanger[i].value = nullptr;
            hanger[i].state = 0;
        }
        activeCount = 0;
        totalCollisions = 0;
    }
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
    Registration()
        : flightHead(nullptr), flightTail(nullptr), crewHead(nullptr), crewTail(nullptr), flightCount(0) {}

    ~Registration() {
        clearAll();
    }

    void clearAll() {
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

    bool addFlight(Flight* newFlight) {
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

    bool removeFlight(const string& callsign) {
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

    Flight* findFlight(const string& callsign) const {
        return lookupTable.find(callsign);
    }

    FlightNode* getHead() const { return flightHead; }
    int getFlightCount() const { return flightCount; }

    void addCrew(const CrewMember& member) {
        CrewNode* node = new CrewNode(member);
        if (!crewHead) {
            crewHead = crewTail = node;
        } else {
            crewTail->next = node;
            crewTail = node;
        }
    }

    void displayAllFlights() const {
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

    void displayAllCrew() const {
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

    void showHashStats() const {
        lookupTable.displayStats();
    }
};

// ============================================================================
// MODULE 2: LANDING & EMERGENCY DISPATCH (CIRCULAR QUEUE + MIN-HEAP)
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

    bool hasHigherUrgency(Flight* a, Flight* b) const {
        if (a->priorityLevel != b->priorityLevel) {
            return a->priorityLevel < b->priorityLevel;
        }
        return a->arrivalTick < b->arrivalTick;
    }

    void heapifyUp(int index) {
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

    void heapifyDown(int index) {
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

public:
    EmergencyLanding() : qFront(0), qRear(-1), qSize(0), heapSize(0) {}

    void reset() {
        qFront = 0;
        qRear = -1;
        qSize = 0;
        heapSize = 0;
    }

    bool enqueueNormal(Flight* f) {
        if (!f || qSize >= QUEUE_CAP) return false;
        qRear = (qRear + 1) % QUEUE_CAP;
        normalQueue[qRear] = f;
        qSize++;
        return true;
    }

    Flight* dequeueNormal() {
        if (qSize == 0) return nullptr;
        Flight* f = normalQueue[qFront];
        qFront = (qFront + 1) % QUEUE_CAP;
        qSize--;
        return f;
    }

    Flight* frontNormal() const {
        return (qSize == 0) ? nullptr : normalQueue[qFront];
    }

    bool isEmptyNormal() const { return qSize == 0; }

    bool insertEmergency(Flight* f) {
        if (!f || heapSize >= HEAP_CAP) return false;
        emergencyHeap[heapSize] = f;
        heapifyUp(heapSize);
        heapSize++;
        return true;
    }

    Flight* extractMin() {
        if (heapSize == 0) return nullptr;
        Flight* top = emergencyHeap[0];
        emergencyHeap[0] = emergencyHeap[heapSize - 1];
        heapSize--;
        if (heapSize > 0) heapifyDown(0);
        return top;
    }

    Flight* peekMin() const {
        return (heapSize == 0) ? nullptr : emergencyHeap[0];
    }

    bool isEmptyHeap() const { return heapSize == 0; }
    int getEmergencyCount() const { return heapSize; }

    void rebuildHeap() {
        for (int i = (heapSize / 2) - 1; i >= 0; i--) {
            heapifyDown(i);
        }
    }

    void removeFlightReference(const string& callsign) {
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

    void syncFlightPlacement(Flight* f) {
        if (!f) return;
        removeFlightReference(f->callsign);
        if (f->priorityLevel == 9) {
            enqueueNormal(f);
        } else {
            insertEmergency(f);
        }
    }

    void displayNormalQueue() const {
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

    void displayHeap() const {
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
};

// ============================================================================
// MODULE 3: COMMAND HISTORY, UNDO & REDO (DOUBLY-LINKED LIST + STACKS)
// ============================================================================

struct LogNode {
    string actionDescription;
    string callsign;
    int tickNumber;
    LogNode* prev;
    LogNode* next;
    LogNode(const string& act, const string& cs, int tick)
        : actionDescription(act), callsign(cs), tickNumber(tick), prev(nullptr), next(nullptr) {}
};

class CommandHistory {
private:
    LogNode* logHead;
    LogNode* logTail;
    CommandSnapshot* undoTop;
    CommandSnapshot* redoTop;

    void clearStack(CommandSnapshot*& top) {
        while (top != nullptr) {
            CommandSnapshot* temp = top;
            top = top->next;
            delete temp;
        }
    }

public:
    CommandHistory() : logHead(nullptr), logTail(nullptr), undoTop(nullptr), redoTop(nullptr) {}

    ~CommandHistory() {
        reset();
    }

    void reset() {
        while (logHead != nullptr) {
            LogNode* temp = logHead;
            logHead = logHead->next;
            delete temp;
        }
        logTail = nullptr;
        clearStack(undoTop);
        clearStack(redoTop);
    }

    void logCommand(const string& action, const string& callsign, int tick = 0) {
        LogNode* node = new LogNode(action, callsign, tick);
        if (!logHead) {
            logHead = logTail = node;
        } else {
            logTail->next = node;
            node->prev = logTail;
            logTail = node;
        }
    }

    void pushSnapshot(Flight* f, const string& actionType) {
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

    bool undo(Registration& registry, EmergencyLanding& dispatch, int currentTick) {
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

    bool redo(Registration& registry, EmergencyLanding& dispatch, int currentTick) {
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

    void displayHistory(int count = 10) const {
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

    void displayLastCommand() const {
        if (!logTail) {
            cout << "[ATC Info] No commands issued yet.\n";
            return;
        }
        cout << "Last Command: [Tick " << logTail->tickNumber << "] "
             << logTail->actionDescription << " -> " << logTail->callsign << "\n";
    }
};

// ============================================================================
// MODULE 4: BST FLIGHT MANIFEST
// ============================================================================

struct BSTNode {
    Flight* data;
    BSTNode* left;
    BSTNode* right;
    BSTNode(Flight* f) : data(f), left(nullptr), right(nullptr) {}
};

class BSTflight {
private:
    BSTNode* root;

    BSTNode* insertRec(BSTNode* node, Flight* f) {
        if (!node) return new BSTNode(f);
        if (f->callsign < node->data->callsign) {
            node->left = insertRec(node->left, f);
        } else if (f->callsign > node->data->callsign) {
            node->right = insertRec(node->right, f);
        }
        return node;
    }

    Flight* searchRec(BSTNode* node, const string& callsign) const {
        if (!node) return nullptr;
        if (callsign == node->data->callsign) return node->data;
        if (callsign < node->data->callsign) return searchRec(node->left, callsign);
        return searchRec(node->right, callsign);
    }

    BSTNode* findMinNode(BSTNode* node) const {
        while (node && node->left != nullptr) node = node->left;
        return node;
    }

    BSTNode* removeRec(BSTNode* node, const string& callsign) {
        if (!node) return nullptr;
        if (callsign < node->data->callsign) {
            node->left = removeRec(node->left, callsign);
        } else if (callsign > node->data->callsign) {
            node->right = removeRec(node->right, callsign);
        } else {
            if (!node->left) {
                BSTNode* temp = node->right;
                delete node;
                return temp;
            } else if (!node->right) {
                BSTNode* temp = node->left;
                delete node;
                return temp;
            }
            BSTNode* successor = findMinNode(node->right);
            node->data = successor->data;
            node->right = removeRec(node->right, successor->data->callsign);
        }
        return node;
    }

    void inorderRec(BSTNode* node) const {
        if (!node) return;
        inorderRec(node->left);
        cout << "  " << node->data->callsign << " (" << node->data->airline
             << " | Sector: " << node->data->currentSector << " | P" << node->data->priorityLevel << ")\n";
        inorderRec(node->right);
    }

    int heightRec(BSTNode* node) const {
        if (!node) return 0;
        int lh = heightRec(node->left);
        int rh = heightRec(node->right);
        return 1 + (lh > rh ? lh : rh);
    }

    void destroyRec(BSTNode* node) {
        if (!node) return;
        destroyRec(node->left);
        destroyRec(node->right);
        delete node;
    }

public:
    BSTflight() : root(nullptr) {}
    ~BSTflight() { destroyTree(); }

    void insert(Flight* f) {
        if (f) root = insertRec(root, f);
    }

    void remove(const string& callsign) {
        root = removeRec(root, callsign);
    }

    Flight* search(const string& callsign) const {
        return searchRec(root, callsign);
    }

    void inorderTraversal() const {
        cout << "\n--- Ordered Flight Manifest (BST In-Order) ---\n";
        if (!root) {
            cout << "  (Manifest empty)\n";
            return;
        }
        inorderRec(root);
    }

    int height() const {
        return heightRec(root);
    }

    void destroyTree() {
        destroyRec(root);
        root = nullptr;
    }
};

// ============================================================================
// MODULE 5: BALANCED AVL FLIGHT INDEX
// ============================================================================

struct AVLNode {
    Flight* data;
    AVLNode* left;
    AVLNode* right;
    int height;
    AVLNode(Flight* f) : data(f), left(nullptr), right(nullptr), height(1) {}
};

class AVLflight {
private:
    AVLNode* root;

    int nodeHeight(AVLNode* n) const {
        return n ? n->height : 0;
    }

    int maxVal(int a, int b) const {
        return (a > b) ? a : b;
    }

    int getBalance(AVLNode* n) const {
        return n ? (nodeHeight(n->left) - nodeHeight(n->right)) : 0;
    }

    AVLNode* rotateRight(AVLNode* y) {
        AVLNode* x = y->left;
        AVLNode* T2 = x->right;

        x->right = y;
        y->left = T2;

        y->height = 1 + maxVal(nodeHeight(y->left), nodeHeight(y->right));
        x->height = 1 + maxVal(nodeHeight(x->left), nodeHeight(x->right));
        return x;
    }

    AVLNode* rotateLeft(AVLNode* x) {
        AVLNode* y = x->right;
        AVLNode* T2 = y->left;

        y->left = x;
        x->right = T2;

        x->height = 1 + maxVal(nodeHeight(x->left), nodeHeight(x->right));
        y->height = 1 + maxVal(nodeHeight(y->left), nodeHeight(y->right));
        return y;
    }

    AVLNode* rotateLeftRight(AVLNode* z) {
        z->left = rotateLeft(z->left);
        return rotateRight(z);
    }

    AVLNode* rotateRightLeft(AVLNode* z) {
        z->right = rotateRight(z->right);
        return rotateLeft(z);
    }

    AVLNode* insertRec(AVLNode* node, Flight* f) {
        if (!node) return new AVLNode(f);

        if (f->callsign < node->data->callsign) {
            node->left = insertRec(node->left, f);
        } else if (f->callsign > node->data->callsign) {
            node->right = insertRec(node->right, f);
        } else {
            return node;
        }

        node->height = 1 + maxVal(nodeHeight(node->left), nodeHeight(node->right));
        int balance = getBalance(node);

        if (balance > 1 && f->callsign < node->left->data->callsign) {
            return rotateRight(node);
        }
        if (balance < -1 && f->callsign > node->right->data->callsign) {
            return rotateLeft(node);
        }
        if (balance > 1 && f->callsign > node->left->data->callsign) {
            return rotateLeftRight(node);
        }
        if (balance < -1 && f->callsign < node->right->data->callsign) {
            return rotateRightLeft(node);
        }

        return node;
    }

    AVLNode* minValueNode(AVLNode* node) const {
        AVLNode* curr = node;
        while (curr && curr->left != nullptr) curr = curr->left;
        return curr;
    }

    AVLNode* removeRec(AVLNode* node, const string& callsign) {
        if (!node) return nullptr;

        if (callsign < node->data->callsign) {
            node->left = removeRec(node->left, callsign);
        } else if (callsign > node->data->callsign) {
            node->right = removeRec(node->right, callsign);
        } else {
            if (!node->left || !node->right) {
                AVLNode* temp = node->left ? node->left : node->right;
                if (!temp) {
                    temp = node;
                    node = nullptr;
                } else {
                    *node = *temp;
                }
                delete temp;
            } else {
                AVLNode* temp = minValueNode(node->right);
                node->data = temp->data;
                node->right = removeRec(node->right, temp->data->callsign);
            }
        }

        if (!node) return nullptr;

        node->height = 1 + maxVal(nodeHeight(node->left), nodeHeight(node->right));
        int balance = getBalance(node);

        if (balance > 1 && getBalance(node->left) >= 0) return rotateRight(node);
        if (balance > 1 && getBalance(node->left) < 0) return rotateLeftRight(node);
        if (balance < -1 && getBalance(node->right) <= 0) return rotateLeft(node);
        if (balance < -1 && getBalance(node->right) > 0) return rotateRightLeft(node);

        return node;
    }

    Flight* searchRec(AVLNode* node, const string& callsign) const {
        if (!node) return nullptr;
        if (callsign == node->data->callsign) return node->data;
        if (callsign < node->data->callsign) return searchRec(node->left, callsign);
        return searchRec(node->right, callsign);
    }

    void inorderRec(AVLNode* node) const {
        if (!node) return;
        inorderRec(node->left);
        cout << "  " << node->data->callsign << " [H:" << node->height << "]\n";
        inorderRec(node->right);
    }

    void destroyRec(AVLNode* node) {
        if (!node) return;
        destroyRec(node->left);
        destroyRec(node->right);
        delete node;
    }

public:
    AVLflight() : root(nullptr) {}
    ~AVLflight() { destroyTree(); }

    void insert(Flight* f) {
        if (f) root = insertRec(root, f);
    }

    void remove(const string& callsign) {
        root = removeRec(root, callsign);
    }

    Flight* search(const string& callsign) const {
        return searchRec(root, callsign);
    }

    void inorderTraversal() const {
        cout << "\n--- Balanced Flight Index (AVL In-Order) ---\n";
        if (!root) {
            cout << "  (AVL Index empty)\n";
            return;
        }
        inorderRec(root);
    }

    int height() const {
        return nodeHeight(root);
    }

    void destroyTree() {
        destroyRec(root);
        root = nullptr;
    }
};

// ============================================================================
// MODULE 6: AIRSPACE NETWORK (ADJACENCY LIST + 2D DYNAMIC ADJACENCY MATRIX)
// ============================================================================

struct EdgeNode {
    int destIndex;
    int weightSeconds;
    bool active;
    EdgeNode* next;
    EdgeNode(int dest, int w) : destIndex(dest), weightSeconds(w), active(true), next(nullptr) {}
};

class SpaceGraph {
private:
    static const int MAX_SECTORS = 30;
    static const int INF_COST = 999999;

    string sectorNames[MAX_SECTORS];
    EdgeNode* adjList[MAX_SECTORS];
    int** adjMatrix;
    int sectorCount;

    void addDirectedEdge(int u, int v, int weight) {
        adjMatrix[u][v] = weight;

        EdgeNode* curr = adjList[u];
        while (curr != nullptr) {
            if (curr->destIndex == v) {
                curr->weightSeconds = weight;
                curr->active = true;
                return;
            }
            curr = curr->next;
        }
        EdgeNode* node = new EdgeNode(v, weight);
        node->next = adjList[u];
        adjList[u] = node;
    }

public:
    SpaceGraph() : sectorCount(0) {
        adjMatrix = new int*[MAX_SECTORS];
        for (int i = 0; i < MAX_SECTORS; i++) {
            adjList[i] = nullptr;
            adjMatrix[i] = new int[MAX_SECTORS];
            for (int j = 0; j < MAX_SECTORS; j++) {
                adjMatrix[i][j] = (i == j) ? 0 : INF_COST;
            }
        }
    }

    ~SpaceGraph() {
        clearGraph();
        for (int i = 0; i < MAX_SECTORS; i++) {
            delete[] adjMatrix[i];
        }
        delete[] adjMatrix;
    }

    void clearGraph() {
        for (int i = 0; i < MAX_SECTORS; i++) {
            EdgeNode* curr = adjList[i];
            while (curr != nullptr) {
                EdgeNode* temp = curr;
                curr = curr->next;
                delete temp;
            }
            adjList[i] = nullptr;
            for (int j = 0; j < MAX_SECTORS; j++) {
                adjMatrix[i][j] = (i == j) ? 0 : INF_COST;
            }
        }
        sectorCount = 0;
    }

    int getSectorIndex(const string& name) const {
        for (int i = 0; i < sectorCount; i++) {
            if (sectorNames[i] == name) return i;
        }
        return -1;
    }

    string getSectorName(int index) const {
        if (index >= 0 && index < sectorCount) return sectorNames[index];
        return "Unknown";
    }

    int addSector(const string& name) {
        int existing = getSectorIndex(name);
        if (existing != -1) return existing;
        if (sectorCount >= MAX_SECTORS) return -1;

        sectorNames[sectorCount] = name;
        return sectorCount++;
    }

    void addCorridor(const string& from, const string& to, int weightSeconds, bool bidirectional = true) {
        int u = addSector(from);
        int v = addSector(to);
        if (u == -1 || v == -1) return;

        addDirectedEdge(u, v, weightSeconds);
        // Restricted Zone connects exclusively via Alpha Tree (South)
        if (bidirectional && from != "Restricted Zone" && to != "Restricted Zone") {
            addDirectedEdge(v, u, weightSeconds);
        } else if (from == "Alpha Tree (South)" && to == "Restricted Zone") {
            addDirectedEdge(v, u, weightSeconds);
        }
    }

    bool disableSectorCorridor(const string& targetSector, string& disabledInfo) {
        int u = getSectorIndex(targetSector);
        if (u != -1) {
            EdgeNode* curr = adjList[u];
            while (curr != nullptr) {
                if (curr->active && sectorNames[curr->destIndex] != "Restricted Zone") {
                    curr->active = false;
                    adjMatrix[u][curr->destIndex] = INF_COST;
                    disabledInfo = sectorNames[u] + " <-> " + sectorNames[curr->destIndex];

                    EdgeNode* rev = adjList[curr->destIndex];
                    while (rev != nullptr) {
                        if (rev->destIndex == u) {
                            rev->active = false;
                            adjMatrix[curr->destIndex][u] = INF_COST;
                            break;
                        }
                        rev = rev->next;
                    }
                    return true;
                }
                curr = curr->next;
            }
        }

        // Fallback: disable any non-tower active corridor
        for (int i = 0; i < sectorCount; i++) {
            EdgeNode* curr = adjList[i];
            while (curr != nullptr) {
                if (curr->active && sectorNames[i] != "Control Tower" && sectorNames[curr->destIndex] != "Restricted Zone") {
                    curr->active = false;
                    adjMatrix[i][curr->destIndex] = INF_COST;
                    disabledInfo = sectorNames[i] + " <-> " + sectorNames[curr->destIndex];
                    return true;
                }
                curr = curr->next;
            }
        }
        return false;
    }

    int getWeight(const string& from, const string& to) const {
        int u = getSectorIndex(from);
        int v = getSectorIndex(to);
        if (u == -1 || v == -1) return INF_COST;
        return adjMatrix[u][v];
    }

    int getWeightByIndex(int u, int v) const {
        if (u < 0 || u >= sectorCount || v < 0 || v >= sectorCount) return INF_COST;
        return adjMatrix[u][v];
    }

    EdgeNode* getNeighbors(int index) const {
        if (index < 0 || index >= sectorCount) return nullptr;
        return adjList[index];
    }

    int getSectorCount() const { return sectorCount; }
    int getInfinity() const { return INF_COST; }

    // Normalizes shorthand runway inputs ("17", "Runway 17", "Runway 17 (South)")
    string resolveRunwayName(const string& input) const {
        if (input == "04" || input == "Runway 04" || input == "Runway 04 (East)") return "Runway 04 (East)";
        if (input == "09" || input == "Runway 09" || input == "Runway 09 (North)") return "Runway 09 (North)";
        if (input == "12" || input == "Runway 12" || input == "Runway 12 (West)") return "Runway 12 (West)";
        if (input == "17" || input == "Runway 17" || input == "Runway 17 (South)") return "Runway 17 (South)";
        return input;
    }

    // Formats graph runway name into concise radar/radio label ("Runway 17 (South)" -> "Runway 17")
    string shortRunwayLabel(const string& fullRunway) const {
        size_t parenPos = fullRunway.find(" (");
        if (parenPos != string::npos) return fullRunway.substr(0, parenPos);
        return fullRunway;
    }

    string shortSectorLabel(const string& fullSector) const {
        size_t parenPos = fullSector.find(" (");
        if (parenPos != string::npos) return fullSector.substr(0, parenPos);
        return fullSector;
    }

    bool isRunway(const string& name) const {
        string resolved = resolveRunwayName(name);
        return resolved.find("Runway") != string::npos && getSectorIndex(resolved) != -1;
    }

    bool isEmergencyRunway(const string& name) const {
        string resolved = resolveRunwayName(name);
        return (resolved == "Runway 09 (North)" || resolved == "Runway 12 (West)");
    }

    void displayAdjacencyList() const {
        cout << "\n--- Airspace Network (Adjacency List) ---\n";
        for (int i = 0; i < sectorCount; i++) {
            cout << "  [" << sectorNames[i] << "] -> ";
            EdgeNode* curr = adjList[i];
            if (!curr) cout << "None";
            while (curr != nullptr) {
                if (curr->active) {
                    cout << sectorNames[curr->destIndex] << "(" << curr->weightSeconds << "t)";
                } else {
                    cout << sectorNames[curr->destIndex] << "[OFFLINE]";
                }
                if (curr->next) cout << " -> ";
                curr = curr->next;
            }
            cout << "\n";
        }
    }

    void displayAdjacencyMatrix() const {
        cout << "\n--- Airspace Cost Matrix (Ticks) ---\n     ";
        for (int i = 0; i < sectorCount; i++) {
            cout << setw(5) << ("S" + to_string(i));
        }
        cout << "\n";
        for (int i = 0; i < sectorCount; i++) {
            cout << "S" << left << setw(3) << i << " ";
            for (int j = 0; j < sectorCount; j++) {
                if (adjMatrix[i][j] >= INF_COST) cout << right << setw(5) << "INF";
                else cout << right << setw(5) << adjMatrix[i][j];
            }
            cout << "  (" << sectorNames[i] << ")\n";
        }
    }
};

// ============================================================================
// MODULE 7: RADAR SWEEP (CUSTOM QUEUE BFS & CUSTOM STACK DFS)
// ============================================================================

class RadarSweep {
private:
    static const int MAX_N = 30;

public:
    int bfsFrom(const SpaceGraph& graph, const string& sourceSector, bool show2HopCheck = true) const {
        int start = graph.getSectorIndex(sourceSector);
        if (start == -1) {
            cout << "[ATC Error] Sector '" << sourceSector << "' not found on radar.\n";
            return 0;
        }

        bool visited[MAX_N] = { false };
        int distance[MAX_N] = { 0 };
        int queue[MAX_N];
        int front = 0, rear = 0;

        visited[start] = true;
        queue[rear++] = start;
        int count = 0;

        cout << "\n--- BFS Radar Sweep from " << sourceSector << " ---\n";
        while (front < rear) {
            int u = queue[front++];
            count++;
            cout << "  Hop " << distance[u] << ": " << graph.getSectorName(u) << "\n";

            EdgeNode* edge = graph.getNeighbors(u);
            while (edge != nullptr) {
                if (edge->active && !visited[edge->destIndex]) {
                    visited[edge->destIndex] = true;
                    distance[edge->destIndex] = distance[u] + 1;
                    queue[rear++] = edge->destIndex;
                }
                edge = edge->next;
            }
        }

        if (show2HopCheck) {
            cout << "Sectors within 2 hops of " << sourceSector << ": ";
            for (int i = 0; i < graph.getSectorCount(); i++) {
                if (visited[i] && distance[i] <= 2) {
                    cout << "[" << graph.getSectorName(i) << "] ";
                }
            }
            cout << "\n";
        }
        return count;
    }

    void dfsFrom(const SpaceGraph& graph, const string& sourceSector) const {
        int start = graph.getSectorIndex(sourceSector);
        if (start == -1) {
            cout << "[ATC Error] Sector '" << sourceSector << "' not found.\n";
            return;
        }

        bool visited[MAX_N] = { false };
        int stack[MAX_N];
        int top = -1;

        stack[++top] = start;
        cout << "\n--- DFS Sector Traversal from " << sourceSector << " ---\n  ";

        bool first = true;
        while (top >= 0) {
            int u = stack[top--];
            if (!visited[u]) {
                visited[u] = true;
                if (!first) cout << " -> ";
                cout << graph.getSectorName(u);
                first = false;

                EdgeNode* edge = graph.getNeighbors(u);
                while (edge != nullptr) {
                    if (edge->active && !visited[edge->destIndex]) {
                        stack[++top] = edge->destIndex;
                    }
                    edge = edge->next;
                }
            }
        }
        cout << "\n";
    }

    bool isReachable(const SpaceGraph& graph, const string& from, const string& to) const {
        int start = graph.getSectorIndex(from);
        int goal = graph.getSectorIndex(to);
        if (start == -1 || goal == -1) return false;

        bool visited[MAX_N] = { false };
        int queue[MAX_N];
        int front = 0, rear = 0;

        visited[start] = true;
        queue[rear++] = start;

        while (front < rear) {
            int u = queue[front++];
            if (u == goal) return true;

            EdgeNode* edge = graph.getNeighbors(u);
            while (edge != nullptr) {
                if (edge->active && !visited[edge->destIndex]) {
                    visited[edge->destIndex] = true;
                    queue[rear++] = edge->destIndex;
                }
                edge = edge->next;
            }
        }
        return false;
    }

    bool searchMissingFlight(const SpaceGraph& graph, const string& lastKnownSector) const {
        int start = graph.getSectorIndex("Control Tower");
        int goal = graph.getSectorIndex(lastKnownSector);
        if (start == -1 || goal == -1) return false;

        bool visited[MAX_N] = { false };
        int parent[MAX_N];
        for (int i = 0; i < MAX_N; i++) parent[i] = -1;

        int queue[MAX_N];
        int front = 0, rear = 0;

        visited[start] = true;
        queue[rear++] = start;

        bool found = false;
        while (front < rear) {
            int u = queue[front++];
            if (u == goal) {
                found = true;
                break;
            }
            EdgeNode* edge = graph.getNeighbors(u);
            while (edge != nullptr) {
                if (edge->active && !visited[edge->destIndex]) {
                    visited[edge->destIndex] = true;
                    parent[edge->destIndex] = u;
                    queue[rear++] = edge->destIndex;
                }
                edge = edge->next;
            }
        }

        if (!found) return false;

        int revPath[MAX_N];
        int len = 0;
        int curr = goal;
        while (curr != -1) {
            revPath[len++] = curr;
            curr = parent[curr];
        }

        cout << "Path: ";
        for (int i = len - 1; i >= 0; i--) {
            cout << graph.getSectorName(revPath[i]);
            if (i > 0) cout << " -> ";
        }
        cout << "\n";
        return true;
    }
};

// ============================================================================
// MODULE 8: FASTEST INTERCEPT ROUTE (DIJKSTRA'S ALGORITHM WITH MIN-HEAP)
// ============================================================================

class RouteFinder {
private:
    struct DistNode {
        int vertex;
        int dist;
    };

    class DijkstraMinHeap {
    private:
        DistNode heap[64];
        int size;
    public:
        DijkstraMinHeap() : size(0) {}
        bool empty() const { return size == 0; }

        void push(int v, int d) {
            heap[size].vertex = v;
            heap[size].dist = d;
            int idx = size++;
            while (idx > 0) {
                int p = (idx - 1) / 2;
                if (heap[idx].dist < heap[p].dist) {
                    DistNode tmp = heap[idx];
                    heap[idx] = heap[p];
                    heap[p] = tmp;
                    idx = p;
                } else break;
            }
        }

        DistNode pop() {
            DistNode top = heap[0];
            heap[0] = heap[--size];
            int idx = 0;
            while (true) {
                int l = 2 * idx + 1, r = 2 * idx + 2, small = idx;
                if (l < size && heap[l].dist < heap[small].dist) small = l;
                if (r < size && heap[r].dist < heap[small].dist) small = r;
                if (small != idx) {
                    DistNode tmp = heap[idx];
                    heap[idx] = heap[small];
                    heap[small] = tmp;
                    idx = small;
                } else break;
            }
            return top;
        }
    };

public:
    RouteResult findFastestRoute(const SpaceGraph& graph, const string& sourceSector, const string& destinationRunway) const {
        RouteResult res;
        int n = graph.getSectorCount();
        int src = graph.getSectorIndex(sourceSector);
        string resolvedDst = graph.resolveRunwayName(destinationRunway);
        int dst = graph.getSectorIndex(resolvedDst);
        int INF = graph.getInfinity();

        if (src == -1 || dst == -1) return res;

        int dist[30];
        int parent[30];
        bool settled[30];

        for (int i = 0; i < n; i++) {
            dist[i] = INF;
            parent[i] = -1;
            settled[i] = false;
        }

        dist[src] = 0;
        DijkstraMinHeap pq;
        pq.push(src, 0);

        while (!pq.empty()) {
            DistNode curr = pq.pop();
            int u = curr.vertex;
            if (settled[u]) continue;
            settled[u] = true;

            if (u == dst) break;

            for (int v = 0; v < n; v++) {
                int w = graph.getWeightByIndex(u, v);
                if (!settled[v] && w < INF && dist[u] + w < dist[v]) {
                    dist[v] = dist[u] + w;
                    parent[v] = u;
                    pq.push(v, dist[v]);
                }
            }
        }

        if (dist[dst] >= INF) return res;

        int reversePath[30];
        int count = 0;
        int crawl = dst;
        while (crawl != -1) {
            reversePath[count++] = crawl;
            crawl = parent[crawl];
        }

        res.reachable = true;
        res.totalSeconds = dist[dst];
        res.hopCount = count;
        for (int i = 0; i < count; i++) {
            res.path[i] = graph.getSectorName(reversePath[count - 1 - i]);
        }
        return res;
    }

    void printRoute(const RouteResult& route) const {
        if (!route.reachable) {
            cout << "[Routing Error] No valid corridor path exists to target runway.\n";
            return;
        }
        cout << "Fastest Route (" << route.totalSeconds << " ticks): ";
        for (int i = 0; i < route.hopCount; i++) {
            cout << route.path[i];
            if (i < route.hopCount - 1) cout << " -> ";
        }
        cout << "\n";
    }
};

// ============================================================================
// MODULE 9: MINIMUM RADAR COVERAGE (KRUSKAL'S MST + MERGE SORT + UNION-FIND)
// ============================================================================

class RadarMST {
private:
    struct CorridorEdge {
        int u;
        int v;
        int weight;
    };

    CorridorEdge mstEdges[30];
    int mstEdgeCount;
    int totalCost;
    int totalNodes;

    void mergeEdges(CorridorEdge arr[], int left, int mid, int right) {
        int n1 = mid - left + 1;
        int n2 = right - mid;
        CorridorEdge* L = new CorridorEdge[n1];
        CorridorEdge* R = new CorridorEdge[n2];

        for (int i = 0; i < n1; i++) L[i] = arr[left + i];
        for (int j = 0; j < n2; j++) R[j] = arr[mid + 1 + j];

        int i = 0, j = 0, k = left;
        while (i < n1 && j < n2) {
            if (L[i].weight <= R[j].weight) arr[k++] = L[i++];
            else arr[k++] = R[j++];
        }
        while (i < n1) arr[k++] = L[i++];
        while (j < n2) arr[k++] = R[j++];

        delete[] L;
        delete[] R;
    }

    void mergeSortEdges(CorridorEdge arr[], int left, int right) {
        if (left < right) {
            int mid = left + (right - left) / 2;
            mergeSortEdges(arr, left, mid);
            mergeSortEdges(arr, mid + 1, right);
            mergeEdges(arr, left, mid, right);
        }
    }

    int findSet(int parent[], int x) const {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }

    void unionSets(int parent[], int rankArr[], int x, int y) const {
        int rx = findSet(parent, x);
        int ry = findSet(parent, y);
        if (rx == ry) return;
        if (rankArr[rx] < rankArr[ry]) parent[rx] = ry;
        else if (rankArr[rx] > rankArr[ry]) parent[ry] = rx;
        else {
            parent[ry] = rx;
            rankArr[rx]++;
        }
    }

public:
    RadarMST() : mstEdgeCount(0), totalCost(0), totalNodes(0) {}

    void computeMST(const SpaceGraph& graph) {
        totalNodes = graph.getSectorCount();
        mstEdgeCount = 0;
        totalCost = 0;

        CorridorEdge allEdges[200];
        int edgeCount = 0;
        int INF = graph.getInfinity();

        for (int i = 0; i < totalNodes; i++) {
            for (int j = i + 1; j < totalNodes; j++) {
                int w1 = graph.getWeightByIndex(i, j);
                int w2 = graph.getWeightByIndex(j, i);
                int w = (w1 < w2) ? w1 : w2;
                if (w < INF) {
                    allEdges[edgeCount].u = i;
                    allEdges[edgeCount].v = j;
                    allEdges[edgeCount].weight = w;
                    edgeCount++;
                }
            }
        }

        if (edgeCount > 0) {
            mergeSortEdges(allEdges, 0, edgeCount - 1);
        }

        int parent[30];
        int rankArr[30];
        for (int i = 0; i < totalNodes; i++) {
            parent[i] = i;
            rankArr[i] = 0;
        }

        for (int i = 0; i < edgeCount; i++) {
            int u = allEdges[i].u;
            int v = allEdges[i].v;
            if (findSet(parent, u) != findSet(parent, v)) {
                unionSets(parent, rankArr, u, v);
                mstEdges[mstEdgeCount++] = allEdges[i];
                totalCost += allEdges[i].weight;
            }
        }
    }

    void displayMST(const SpaceGraph& graph) const {
        cout << "\n--- Minimum Radar Coverage Report (Kruskal's MST) ---\n";
        for (int i = 0; i < mstEdgeCount; i++) {
            cout << "  " << graph.getSectorName(mstEdges[i].u)
                 << " <---> " << graph.getSectorName(mstEdges[i].v)
                 << " [Cost: " << mstEdges[i].weight << "]\n";
        }
        cout << "Total Minimum Radar Relay Cost: " << totalCost << "\n";
    }

    bool verifyConnectivity(const SpaceGraph& graph) const {
        if (mstEdgeCount == 0) return false;
        cout << "\n--- Minimality Proof (Edge Removal Check) ---\n";
        bool allCritical = true;

        for (int skip = 0; skip < mstEdgeCount; skip++) {
            int parent[30];
            int rankArr[30];
            for (int i = 0; i < totalNodes; i++) {
                parent[i] = i;
                rankArr[i] = 0;
            }
            for (int j = 0; j < mstEdgeCount; j++) {
                if (j == skip) continue;
                unionSets(parent, rankArr, mstEdges[j].u, mstEdges[j].v);
            }
            int components = 0;
            for (int i = 0; i < totalNodes; i++) {
                if (parent[i] == i) components++;
            }
            cout << "  Removing (" << graph.getSectorName(mstEdges[skip].u) << " - "
                 << graph.getSectorName(mstEdges[skip].v) << ") -> Connected Components: "
                 << components << (components > 1 ? " [DISCONNECTED]" : " [STILL CONNECTED]") << "\n";
            if (components == 1) allCritical = false;
        }
        return allCritical;
    }
};

// ============================================================================
// MODULE 11: FILE PERSISTENCE & LEADERBOARD
// ============================================================================

struct LeaderEntry {
    string croName;
    string result;
    int credibility;
    int ticks;
    int crashes;
    int hijacks;
    int breaches;
    string dateStr;
};

class LeaderBoard {
private:
    string filename;

    string getCurrentDate() const {
        time_t now = time(0);
        tm ltm;
#ifdef _WIN32
        localtime_s(&ltm, &now);
#else
        ltm = *localtime(&now);
#endif
        char buf[32];
        strftime(buf, sizeof(buf), "%d-%m-%y", &ltm);
        return string(buf);
    }

    bool isBetterEntry(const LeaderEntry& a, const LeaderEntry& b) const {
        if (a.result != b.result) {
            return (a.result == "WIN");
        }
        if (a.credibility != b.credibility) {
            return a.credibility > b.credibility;
        }
        if (a.ticks != b.ticks) {
            return a.ticks > b.ticks;
        }
        return a.dateStr > b.dateStr;
    }

    void sortEntries(LeaderEntry arr[], int count) const {
        for (int i = 0; i < count - 1; i++) {
            for (int j = 0; j < count - i - 1; j++) {
                if (!isBetterEntry(arr[j], arr[j + 1])) {
                    LeaderEntry tmp = arr[j];
                    arr[j] = arr[j + 1];
                    arr[j + 1] = tmp;
                }
            }
        }
    }

    int countExistingRows() const {
        ifstream in(filename.c_str());
        if (!in.is_open()) return 0;
        int rows = 0;
        string line;
        while (getline(in, line)) {
            if (!line.empty() && line[0] != '#') rows++;
        }
        in.close();
        return rows;
    }

public:
    LeaderBoard(const string& file = "leaderboard.txt") : filename(file) {}

    void saveResult(const string& commander, const string& result, int credibility,
                    int ticks, int crashes, int hijacks, int breaches) {
        int existing = countExistingRows();
        bool writeHeader = (existing == 0);

        ofstream out(filename.c_str(), ios::app);
        if (!out.is_open()) {
            cout << "[File Error] Could not open " << filename << " to save score.\n";
            return;
        }
        if (writeHeader) {
            out << "#|CRO|Result|Cred|Ticks|Crash|Hijack|Breach|Date\n";
        }
        out << (existing + 1) << "|" << commander << "|" << result << "|" << credibility << "|"
            << ticks << "|" << crashes << "|" << hijacks << "|"
            << breaches << "|" << getCurrentDate() << "\n";
        out.close();
        cout << "Result saved to leaderboard.\n";
    }

    void displayLeaderboard() const {
        ifstream in(filename.c_str());
        if (!in.is_open()) {
            cout << "\n[Leaderboard] No past mission records found yet.\n";
            return;
        }

        LeaderEntry entries[200];
        int count = 0;
        string line;

        while (getline(in, line) && count < 200) {
            if (line.empty() || line[0] == '#') continue;
            string parts[9];
            int pIdx = 0;
            string token = "";
            for (size_t i = 0; i < line.length(); i++) {
                if (line[i] == '|') {
                    if (pIdx < 9) parts[pIdx++] = token;
                    token = "";
                } else if (line[i] != '\r') {
                    token += line[i];
                }
            }
            if (pIdx < 9) parts[pIdx++] = token;

            int offset = (pIdx == 9) ? 1 : 0;
            if (pIdx >= 8) {
                entries[count].croName = parts[offset + 0];
                entries[count].result = parts[offset + 1];
                entries[count].credibility = atoi(parts[offset + 2].c_str());
                entries[count].ticks = atoi(parts[offset + 3].c_str());
                entries[count].crashes = atoi(parts[offset + 4].c_str());
                entries[count].hijacks = atoi(parts[offset + 5].c_str());
                entries[count].breaches = atoi(parts[offset + 6].c_str());
                entries[count].dateStr = parts[offset + 7];
                count++;
            }
        }
        in.close();

        sortEntries(entries, count);

        cout << "\n+======================================================================+\n";
        cout << "|                       MAYDAY-404 LEADERBOARD                         |\n";
        cout << "+======================================================================+\n";
        cout << "  " << left << setw(4) << "#" << setw(16) << "CRO" << setw(8) << "Result"
             << setw(7) << "Cred" << setw(7) << "Ticks" << setw(7) << "Crash"
             << setw(8) << "Hijack" << setw(8) << "Breach" << "Date\n";
        cout << "  --------------------------------------------------------------------\n";
        for (int i = 0; i < count; i++) {
            cout << "  " << left << setw(4) << (i + 1)
                 << setw(16) << entries[i].croName
                 << setw(8) << entries[i].result
                 << setw(7) << entries[i].credibility
                 << setw(7) << entries[i].ticks
                 << setw(7) << entries[i].crashes
                 << setw(8) << entries[i].hijacks
                 << setw(8) << entries[i].breaches
                 << entries[i].dateStr << "\n";
        }
        cout << "+======================================================================+\n";
    }
};

// ============================================================================
// MODULE 10: GAME LOOP & UI ENGINE
// ============================================================================

struct ScenarioEvent {
    int triggerTick;
    string eventType; // Hijack, Cyber, Fuel, Missing, War, Medical, Weather, Mechanical
    string target;
    bool triggered;
};

class GameEngine {
private:
    Registration registry;
    EmergencyLanding dispatch;
    CommandHistory history;
    BSTflight bstManifest;
    AVLflight avlIndex;
    SpaceGraph airspace;
    RadarSweep radar;
    RouteFinder router;
    RadarMST mstReport;
    LeaderBoard leaderboard;

    MissingFlight* ghostRoster;
    Flight* scheduledFlights[30];
    int scheduledCount;

    ScenarioEvent events[60];
    int eventCount;

    // Rule configuration values loaded from rules.txt
    int maxTicks;
    int startCredibility;
    int wrongCommandPenalty;
    int failedHijackPenalty;
    int failedCyberPenalty;
    int nonEmergencyRunwayPenalty;
    int crashPenalty;
    int hijackCounterGain;
    int cyberCounterGain;
    int warCounterGain;
    int missingFoundGain;
    int safeLandingGain;

    string croName;
    int currentTick;
    int credibility;
    int actionsLeft;
    int flightsLanded;
    int emergenciesResolved;
    int crashCount;
    int hijackCount;
    int breachCount;
    int missingFoundCount;
    int warCounteredCount;

    int cyberActiveTicks;
    string cyberSector;
    bool towerDegraded;
    bool gameOver;
    bool playerWon;
    string failureReason;

    string trimWhitespace(const string& str) const {
        size_t first = 0;
        while (first < str.length() && (str[first] == ' ' || str[first] == '\t' || str[first] == '\r' || str[first] == '\n')) {
            first++;
        }
        if (first == str.length()) return "";
        size_t last = str.length() - 1;
        while (last > first && (str[last] == ' ' || str[last] == '\t' || str[last] == '\r' || str[last] == '\n')) {
            last--;
        }
        return str.substr(first, last - first + 1);
    }

    void splitPipeLine(const string& line, string out[], int maxFields, int& found) const {
        found = 0;
        string token = "";
        for (size_t i = 0; i < line.length(); i++) {
            if (line[i] == '|') {
                if (found < maxFields) out[found++] = trimWhitespace(token);
                token = "";
            } else if (line[i] != '\r') {
                token += line[i];
            }
        }
        if (found < maxFields) out[found++] = trimWhitespace(token);
    }

    void clearGhostRoster() {
        while (ghostRoster != nullptr) {
            MissingFlight* temp = ghostRoster;
            ghostRoster = ghostRoster->next;
            delete temp;
        }
    }

    void clearScheduledFlights() {
        for (int i = 0; i < scheduledCount; i++) {
            delete scheduledFlights[i];
            scheduledFlights[i] = nullptr;
        }
        scheduledCount = 0;
    }

    string getSectorTag(const string& sectorName) const {
        if (sectorName.find("North") != string::npos) return "[North]";
        if (sectorName.find("East") != string::npos) return "[East]";
        if (sectorName.find("South") != string::npos) return "[South]";
        if (sectorName.find("West") != string::npos) return "[West]";
        if (sectorName.find("Delta") != string::npos) return "[Delta]";
        if (sectorName.find("Restricted") != string::npos) return "[Zone]";
        return "[Tower]";
    }

    void getMissingFlightMetadata(const string& callsign, string& outSector, int& outWindow, int& outCred) const {
        if (callsign == "MH370") {
            outSector = "Restricted Zone"; outWindow = 6; outCred = 63;
        } else if (callsign == "PK404") {
            outSector = "Syntax Sector (West)"; outWindow = 9; outCred = 54;
        } else if (callsign == "FT739") {
            outSector = "Cache Fly (East)"; outWindow = 13; outCred = 40;
        } else if (callsign == "GA542") {
            outSector = "Air Segment (North)"; outWindow = 15; outCred = 38;
        } else {
            outSector = "Syntax Sector (West)"; outWindow = 9; outCred = 54;
        }
    }

    void addMissingFlight(const string& name, int tick) {
        string sector;
        int window, credReq;
        getMissingFlightMetadata(name, sector, window, credReq);

        MissingFlight* mf = new MissingFlight();
        mf->flightName = name;
        mf->lastKnownSector = sector;
        mf->tickWindow = window;
        mf->credibilityThreshold = credReq;
        mf->spawnTick = tick;
        mf->next = ghostRoster;
        ghostRoster = mf;

        cout << "+==========================================================+\n";
        cout << "|  *** MISSING FLIGHT ***                                  |\n";
        cout << "|  " << left << setw(56) << (name + " lost radar contact over " + sector + ".") << "|\n";
        cout << "|  " << left << setw(56) << "Last known position recorded." << "|\n";
        cout << "|                                                          |\n";
        cout << "|  " << left << setw(56) << ("BFS search window: " + to_string(window) + " ticks.") << "|\n";
        cout << "|  " << left << setw(56) << ("Credibility threshold: " + to_string(credReq) + "  (current: " + to_string(credibility) + ")") << "|\n";
        cout << "+==========================================================+\n";
    }

    void loadAirspace(const string& filename) {
        airspace.clearGraph();
        ifstream in(filename.c_str());
        if (!in.is_open()) {
            airspace.addCorridor("Control Tower", "Runway 12 (West)", 2);
            airspace.addCorridor("Control Tower", "Air Segment (North)", 2);
            airspace.addCorridor("Control Tower", "Syntax Sector (West)", 2);
            airspace.addCorridor("Control Tower", "Holding Pattern Delta", 1);
            airspace.addCorridor("Air Segment (North)", "Runway 04 (East)", 1);
            airspace.addCorridor("Air Segment (North)", "Cache Fly (East)", 1);
            airspace.addCorridor("Cache Fly (East)", "Runway 09 (North)", 1);
            airspace.addCorridor("Syntax Sector (West)", "Runway 17 (South)", 1);
            airspace.addCorridor("Syntax Sector (West)", "Alpha Tree (South)", 2);
            airspace.addCorridor("Alpha Tree (South)", "Restricted Zone", 3);
            airspace.addCorridor("Holding Pattern Delta", "Alpha Tree (South)", 2);
            return;
        }
        string line;
        while (getline(in, line)) {
            string trimmed = trimWhitespace(line);
            if (trimmed.empty() || trimmed[0] == '#') continue;
            string parts[5];
            int n = 0;
            splitPipeLine(trimmed, parts, 5, n);
            if (n >= 3 && parts[0] != "From") {
                airspace.addCorridor(parts[0], parts[1], atoi(parts[2].c_str()));
            }
        }
        in.close();
    }

    void loadInitialFlights(const string& filename) {
        clearScheduledFlights();
        ifstream in(filename.c_str());
        if (!in.is_open()) return;
        string line;
        while (getline(in, line)) {
            string trimmed = trimWhitespace(line);
            if (trimmed.empty() || trimmed[0] == '#') continue;
            string p[12];
            int n = 0;
            splitPipeLine(trimmed, p, 12, n);
            if (n >= 10 && p[0] != "Callsign") {
                Flight* f = new Flight();
                f->callsign = p[0];
                f->aircraftType = p[1];
                f->airline = p[2];
                f->origin = p[3];
                f->destination = p[4];
                f->passengerCount = atoi(p[5].c_str());
                f->fuelRemaining = atoi(p[6].c_str());
                f->currentSector = p[7];
                f->plannedRunway = (p[8] == "NONE") ? "Unassigned" : p[8];
                f->assignedRunway = ""; // Awaits CRO clearance
                f->priorityLevel = atoi(p[9].c_str());
                f->arrivalTick = (n >= 11) ? atoi(p[10].c_str()) : 0;

                if (f->arrivalTick <= 0) {
                    registerNewFlightInternal(f);
                } else if (scheduledCount < 30) {
                    scheduledFlights[scheduledCount++] = f;
                } else {
                    delete f;
                }
            }
        }
        in.close();
    }

    void loadCrew(const string& filename) {
        ifstream in(filename.c_str());
        if (!in.is_open()) return;
        string line;
        while (getline(in, line)) {
            string trimmed = trimWhitespace(line);
            if (trimmed.empty() || trimmed[0] == '#') continue;
            string p[5];
            int n = 0;
            splitPipeLine(trimmed, p, 5, n);
            if (n >= 4 && p[0] != "EmployeeID") {
                CrewMember cm;
                cm.employeeID = p[0];
                cm.name = p[1];
                cm.role = p[2];
                cm.assignedCallsign = p[3];
                registry.addCrew(cm);
            }
        }
        in.close();
    }

    void loadScenario(const string& filename) {
        eventCount = 0;
        ifstream in(filename.c_str());
        if (!in.is_open()) return;
        string line;
        while (getline(in, line) && eventCount < 60) {
            string trimmed = trimWhitespace(line);
            if (trimmed.empty() || trimmed[0] == '#') continue;
            string p[5];
            int n = 0;
            splitPipeLine(trimmed, p, 5, n);
            if (n >= 3 && p[0] != "Tick") {
                events[eventCount].triggerTick = atoi(p[0].c_str());
                events[eventCount].eventType = p[1];
                events[eventCount].target = p[2];
                events[eventCount].triggered = false;
                eventCount++;
            }
        }
        in.close();
    }

    void loadRulesConfig(const string& filename) {
        maxTicks = 30;
        startCredibility = 100;
        wrongCommandPenalty = 5;
        failedHijackPenalty = 20;
        failedCyberPenalty = 15;
        nonEmergencyRunwayPenalty = 10;
        crashPenalty = 50;
        hijackCounterGain = 20;
        cyberCounterGain = 15;
        warCounterGain = 30;
        missingFoundGain = 20;
        safeLandingGain = 2;

        ifstream in(filename.c_str());
        if (!in.is_open()) {
            credibility = startCredibility;
            return;
        }
        string line;
        while (getline(in, line)) {
            size_t eq = line.find('=');
            if (eq == string::npos) continue;
            string key = trimWhitespace(line.substr(0, eq));
            string valStr = trimWhitespace(line.substr(eq + 1));
            int val = atoi(valStr.c_str());

            if (key == "Max Ticks" && val > 0) maxTicks = val;
            else if (key == "Starting Credibility" && val > 0) startCredibility = val;
            else if (key == "Wrong Command Penalty" && val > 0) wrongCommandPenalty = val;
            else if (key == "Failed Hijack Penalty" && val > 0) failedHijackPenalty = val;
            else if (key == "Failed Cyber Penalty" && val > 0) failedCyberPenalty = val;
            else if (key == "Non Emergency Runway Penalty" && val > 0) nonEmergencyRunwayPenalty = val;
            else if (key == "Crash Penalty" && val > 0) crashPenalty = val;
            else if (key == "Hijack Counter Gain" && val > 0) hijackCounterGain = val;
            else if (key == "Cyber Counter Gain" && val > 0) cyberCounterGain = val;
            else if (key == "War Counter Gain" && val > 0) warCounterGain = val;
            else if (key == "Missing Found Gain" && val > 0) missingFoundGain = val;
            else if (key == "Safe Landing Gain" && val > 0) safeLandingGain = val;
        }
        credibility = startCredibility;
        in.close();
    }

    void registerNewFlightInternal(Flight* f) {
        if (registry.addFlight(f)) {
            bstManifest.insert(f);
            avlIndex.insert(f);
            if (f->priorityLevel == 9) {
                dispatch.enqueueNormal(f);
            } else {
                dispatch.insertEmergency(f);
            }
        }
    }

    void adjustCredibility(int delta) {
        if (delta < 0 && cyberActiveTicks > 0) {
            delta -= 5;
        }
        credibility += delta;
        if (credibility > 200) credibility = 200;
        if (credibility <= 0) {
            credibility = 0;
            gameOver = true;
            playerWon = false;
            failureReason = "CRO Credibility dropped to 0.";
        }
    }

    void completeLanding(Flight* f) {
        string rwyShort = airspace.shortRunwayLabel(f->assignedRunway);
        if (f->priorityLevel < 9 && !airspace.isEmergencyRunway(f->assignedRunway)) {
            adjustCredibility(-nonEmergencyRunwayPenalty);
            cout << f->callsign << " landed on non-emergency " << rwyShort
                 << ". Credibility -" << nonEmergencyRunwayPenalty << " -> " << credibility << ".\n";
        } else {
            adjustCredibility(safeLandingGain);
            cout << f->callsign << " landed safely. Credibility +" << safeLandingGain
                 << " -> " << credibility << ".\n";
            if (f->priorityLevel < 9) emergenciesResolved++;
        }

        string cs = f->callsign;
        flightsLanded++;
        dispatch.removeFlightReference(cs);
        bstManifest.remove(cs);
        avlIndex.remove(cs);
        registry.removeFlight(cs);
    }

    void triggerScenarioEventsForTick(int tick) {
        int warCountThisTick = 0;
        string warCallsigns[10];
        string warSector = "Alpha Tree (South)";

        for (int i = 0; i < eventCount; i++) {
            if (!events[i].triggered && events[i].triggerTick == tick) {
                events[i].triggered = true;

                if (events[i].eventType == "Hijack") {
                    Flight* f = registry.findFlight(events[i].target);
                    if (f) {
                        f->priorityLevel = 2;
                        f->ticksInEmergency = 0;
                        dispatch.syncFlightPlacement(f);
                        cout << "+==========================================================+\n";
                        cout << "|  *** MAYDAY MAYDAY MAYDAY ***                            |\n";
                        cout << "|  " << left << setw(56) << (f->callsign + ": \"Mayday, Mayday, Mayday, this is " + f->callsign + ",") << "|\n";
                        cout << "|  " << left << setw(56) << "           suspected hijack, squawking 7500." << "|\n";
                        cout << "|  " << left << setw(56) << "           Request immediate assistance.\"" << "|\n";
                        cout << "|                                                          |\n";
                        cout << "|  THREAT:    Dangling Jet (Unknown motive)                |\n";
                        cout << "|  PRIORITY:  HIJACK (Level 2)                             |\n";
                        cout << "|  WINDOW:    3 ticks                                      |\n";
                        cout << "+==========================================================+\n";
                        cout << "CRO: \"Roger " << f->callsign << ", vector to Holding Delta, intercept team standby.\"\n";
                        cout << f->callsign << ": \"Wilco.\"\n";
                    }
                } else if (events[i].eventType == "Cyber") {
                    cyberActiveTicks = 1;
                    cyberSector = events[i].target;
                    cout << "+==========================================================+\n";
                    cout << "|  *** CYBER ALERT ***                                     |\n";
                    cout << "|  " << left << setw(56) << ("Radar Relay (" + cyberSector + ") reports") << "|\n";
                    cout << "|  " << left << setw(56) << "intrusion by Phantom Root." << "|\n";
                    cout << "|                                                          |\n";
                    cout << "|  PRIORITY:  CYBER (Level 3)                              |\n";
                    cout << "|  WINDOW:    2 ticks                                      |\n";
                    cout << "|  If not countered: 1 corridor disabled.                  |\n";
                    cout << "+==========================================================+\n";
                } else if (events[i].eventType == "Fuel") {
                    Flight* f = registry.findFlight(events[i].target);
                    if (f) {
                        f->priorityLevel = 5;
                        f->ticksInEmergency = 0;
                        if (f->fuelRemaining > 5) f->fuelRemaining = 5;
                        dispatch.syncFlightPlacement(f);
                        cout << "+==========================================================+\n";
                        cout << "|  *** PAN-PAN PAN-PAN PAN-PAN ***                         |\n";
                        cout << "|  " << left << setw(56) << (f->callsign + ": \"Pan-Pan, Pan-Pan, Pan-Pan, this is " + f->callsign + ",") << "|\n";
                        cout << "|  " << left << setw(56) << "           bingo fuel, requesting immediate landing.\"" << "|\n";
                        cout << "|                                                          |\n";
                        cout << "|  PRIORITY:  FUEL (Level 5)                               |\n";
                        cout << "|  WINDOW:    5 ticks                                      |\n";
                        cout << "+==========================================================+\n";
                    }
                } else if (events[i].eventType == "Missing") {
                    addMissingFlight(events[i].target, tick);
                } else if (events[i].eventType == "War") {
                    // Spawn matching scheduled flight from flights.txt
                    for (int s = 0; s < scheduledCount; s++) {
                        if (scheduledFlights[s] && scheduledFlights[s]->callsign == events[i].target) {
                            Flight* wf = scheduledFlights[s];
                            scheduledFlights[s] = nullptr;
                            wf->arrivalTick = tick;
                            wf->priorityLevel = 1;
                            wf->ticksInEmergency = 0;
                            warSector = wf->currentSector;
                            warCallsigns[warCountThisTick++] = wf->callsign;
                            registerNewFlightInternal(wf);
                            break;
                        }
                    }
                }
            }
        }

        // Spawn any remaining scheduled flights whose arrivalTick matches current tick
        for (int s = 0; s < scheduledCount; s++) {
            if (scheduledFlights[s] && scheduledFlights[s]->arrivalTick == tick) {
                Flight* sf = scheduledFlights[s];
                scheduledFlights[s] = nullptr;
                if (sf->priorityLevel == 1) {
                    warSector = sf->currentSector;
                    warCallsigns[warCountThisTick++] = sf->callsign;
                }
                registerNewFlightInternal(sf);
            }
        }

        if (warCountThisTick > 0) {
            if (warCountThisTick > 1) {
                string listStr = warCallsigns[0];
                for (int k = 1; k < warCountThisTick; k++) listStr += " AND " + warCallsigns[k];
                cout << "+==========================================================+\n";
                cout << "|  *** CHECK SIX - WAR EVENT - FURBALL ***                 |\n";
                cout << "|  BB-176: \"Check six, bandit on your tail.                |\n";
                cout << "|           Winchester, returning to base.\"                |\n";
                cout << "|                                                          |\n";
                cout << "|  " << left << setw(56) << ("THREAT:    NullAir hostiles - " + listStr) << "|\n";
                cout << "|  " << left << setw(56) << ("LOCATION:  " + warSector + " - both in same sector") << "|\n";
                cout << "|  PRIORITY:  WAR (Level 1)                                |\n";
                cout << "|  WINDOW:    2 ticks                                      |\n";
                cout << "|  Failure:   Mission fail if not handled.                 |\n";
                cout << "+==========================================================+\n";
                cout << "CRO: \"Furball, furball - multiple bandits in " << airspace.shortSectorLabel(warSector) << " sector.\"\n";
                cout << "CRO: \"";
                for (int k = 0; k < warCountThisTick; k++) {
                    cout << warCallsigns[k] << (k + 1 < warCountThisTick ? ", " : "");
                }
                cout << ", vector to Holding Delta, interceptors engaged.\"\n";
                for (int k = 0; k < warCountThisTick; k++) {
                    cout << warCallsigns[k] << ": \"Tally, breaking off.\"\n";
                }
            } else {
                cout << "+==========================================================+\n";
                cout << "|  *** CHECK SIX - WAR EVENT ***                           |\n";
                cout << "|  " << left << setw(56) << ("BANDIT:    NullAir hostile " + warCallsigns[0] + " in " + warSector) << "|\n";
                cout << "|  PRIORITY:  WAR (Level 1) | WINDOW: 2 ticks              |\n";
                cout << "+==========================================================+\n";
            }
        }
    }

    void processAutomaticTick() {
        currentTick++;
        cout << "\n--- TICK " << currentTick << " / " << maxTicks << " ---\n";
        cout << "Simulation advance:\n";

        FlightNode* curr = registry.getHead();
        string toRemoveCrash[30];
        int crashRemovalCount = 0;
        string toRemoveLand[30];
        int landRemovalCount = 0;
        bool anyActivity = false;

        while (curr != nullptr) {
            Flight* f = curr->data;
            anyActivity = true;

            int oldFuel = f->fuelRemaining;
            f->fuelRemaining--;
            if (f->priorityLevel < 9) {
                f->ticksInEmergency++;
            }

            // Advance cleared flight one hop along Dijkstra shortest path
            if (!f->assignedRunway.empty()) {
                RouteResult r = router.findFastestRoute(airspace, f->currentSector, f->assignedRunway);
                if (r.reachable && r.hopCount >= 2) {
                    string fromShort = airspace.shortSectorLabel(r.path[0]);
                    string nextShort = airspace.shortSectorLabel(r.path[1]);
                    int stepTicks = airspace.getWeight(r.path[0], r.path[1]);
                    f->currentSector = r.path[1];

                    if (f->currentSector == f->assignedRunway) {
                        cout << "  " << f->callsign << " traversed " << fromShort << " -> " << nextShort
                             << " (" << stepTicks << (stepTicks == 1 ? " tick" : " ticks") << "). LANDED.\n";
                        toRemoveLand[landRemovalCount++] = f->callsign;
                        curr = curr->next;
                        continue;
                    } else {
                        cout << "  " << f->callsign << " traversed " << fromShort << " -> " << nextShort
                             << " (" << stepTicks << (stepTicks == 1 ? " tick" : " ticks") << ").\n";
                    }
                } else if (f->currentSector == f->assignedRunway) {
                    toRemoveLand[landRemovalCount++] = f->callsign;
                    curr = curr->next;
                    continue;
                }
            } else {
                cout << "  " << f->callsign << " fuel " << setw(2) << setfill('0') << oldFuel
                     << " -> " << setw(2) << setfill('0') << f->fuelRemaining << setfill(' ') << "\n";
            }

            if (f->fuelRemaining <= 0) {
                cout << "  [MAYDAY CRASH] " << f->callsign << " ran out of fuel in " << f->currentSector << "!\n";
                history.logCommand("CRASH (Fuel)", f->callsign, currentTick);
                crashCount++;
                adjustCredibility(-crashPenalty);
                toRemoveCrash[crashRemovalCount++] = f->callsign;
                curr = curr->next;
                continue;
            }

            // Escalation window checks
            if (f->priorityLevel == 1 && f->ticksInEmergency >= 2) {
                gameOver = true; playerWon = false;
                failureReason = "Hostile War aircraft " + f->callsign + " breached defense window!";
            } else if (f->priorityLevel == 2 && f->ticksInEmergency >= 3) {
                hijackCount++;
                adjustCredibility(-failedHijackPenalty);
                gameOver = true; playerWon = false;
                failureReason = "Hijacked flight " + f->callsign + " was not intercepted in time!";
            } else if (f->priorityLevel == 5 && f->ticksInEmergency >= 5) {
                cout << "  [CRASH] Low-fuel emergency " << f->callsign << " crashed!\n";
                crashCount++; adjustCredibility(-crashPenalty);
                toRemoveCrash[crashRemovalCount++] = f->callsign;
            } else if (f->priorityLevel == 6 && f->ticksInEmergency >= 4) {
                cout << "  [CASUALTY] Medical emergency on " << f->callsign << " escalated! -15 Credibility.\n";
                adjustCredibility(-15);
            } else if (f->priorityLevel == 7 && f->ticksInEmergency >= 4) {
                cout << "  [CRASH] Weather-diverted flight " << f->callsign << " forced down!\n";
                crashCount++; adjustCredibility(-crashPenalty);
                toRemoveCrash[crashRemovalCount++] = f->callsign;
            } else if (f->priorityLevel == 8 && f->ticksInEmergency >= 5) {
                cout << "  [CRASH] Mechanical failure on " << f->callsign << " caused a crash!\n";
                crashCount++; adjustCredibility(-crashPenalty);
                toRemoveCrash[crashRemovalCount++] = f->callsign;
            }

            curr = curr->next;
        }

        if (!anyActivity) {
            if (currentTick >= maxTicks) {
                cout << "  All flights landed or resolved.\n";
            } else {
                cout << "  No further incidents. All flights resolved.\n";
            }
        }

        for (int i = 0; i < landRemovalCount; i++) {
            Flight* f = registry.findFlight(toRemoveLand[i]);
            if (f) completeLanding(f);
        }
        for (int i = 0; i < crashRemovalCount; i++) {
            string cs = toRemoveCrash[i];
            dispatch.removeFlightReference(cs);
            bstManifest.remove(cs);
            avlIndex.remove(cs);
            registry.removeFlight(cs);
        }

        // Cyber alert escalation (disables 1 corridor after 2 un-countered ticks, degrades tower after 3)
        if (cyberActiveTicks > 0) {
            cyberActiveTicks++;
            if (cyberActiveTicks == 3) {
                string disabled;
                if (airspace.disableSectorCorridor(cyberSector, disabled)) {
                    adjustCredibility(-failedCyberPenalty);
                    cout << "  [CYBER ESCALATION] Un-countered intrusion disabled corridor: " << disabled << "!\n";
                }
            } else if (cyberActiveTicks >= 4) {
                towerDegraded = true;
                cout << "  [CYBER CRITICAL] Control Tower degraded! Routing actions now cost 2 actions!\n";
            }
        }

        // Missing flights Ghost Roster check
        MissingFlight* mf = ghostRoster;
        while (mf != nullptr) {
            if (!mf->located && (currentTick - mf->spawnTick) >= mf->tickWindow) {
                breachCount++;
                gameOver = true;
                playerWon = false;
                failureReason = "Missing flight " + mf->flightName + " breached the Restricted Zone!";
            }
            mf = mf->next;
        }

        // Trigger scenario events & scheduled arrivals for this tick
        triggerScenarioEventsForTick(currentTick);

        if (!gameOver && currentTick >= maxTicks) {
            gameOver = true;
            playerWon = true;
        }
    }

    void displayStatusAndRadar() const {
        int activeCount = registry.getFlightCount();
        int pendingEmergencies = dispatch.getEmergencyCount();
        int totalSeconds = (currentTick - 1) * 30;
        int mins = totalSeconds / 60;
        int secs = totalSeconds % 60;

        ostringstream timeFmt;
        timeFmt << setw(2) << setfill('0') << mins << ":" << setw(2) << setfill('0') << secs;

        string headerLine = "  TICK " + to_string(currentTick) + " / " + to_string(maxTicks) +
                            "   |   Time: " + timeFmt.str() +
                            "   |   Actions: " + to_string(actionsLeft) + "/2";
        string credLine = "  Credibility: " + to_string(credibility) +
                          (cyberActiveTicks > 0 ? "   [CYBER ALERT]" : "");
        string statsLine = "  Active Flights: " + to_string(activeCount) +
                           "     Pending Emergencies: " + to_string(pendingEmergencies);

        cout << "\n+==========================================================+\n";
        cout << "|" << left << setw(58) << headerLine << "|\n";
        cout << "+==========================================================+\n";
        cout << "|" << left << setw(58) << credLine << "|\n";
        cout << "|" << left << setw(58) << statsLine << "|\n";
        cout << "+==========================================================+\n";
        cout << "|  RADAR                                                   |\n";

        FlightNode* curr = registry.getHead();
        if (!curr) {
            cout << "|  (Airspace clear - no active radar contacts)             |\n";
        }
        while (curr != nullptr) {
            Flight* f = curr->data;
            string rwyShown = f->assignedRunway.empty()
                                  ? f->plannedRunway
                                  : airspace.shortRunwayLabel(f->assignedRunway);
            ostringstream row;
            row << "  " << left << setw(9) << getSectorTag(f->currentSector)
                << setw(8) << f->callsign
                << setw(16) << f->aircraftType
                << "-> " << rwyShown;
            cout << "|" << left << setw(58) << row.str() << "|\n";
            curr = curr->next;
        }
        cout << "+==========================================================+\n";
    }

    void displayFileContents(const string& filename, const string& fallbackText) const {
        ifstream in(filename.c_str());
        if (!in.is_open()) {
            cout << fallbackText << "\n";
            return;
        }
        string line;
        while (getline(in, line)) {
            cout << line << "\n";
        }
        in.close();
    }

    void showEndSummaryModal() {
        string resultStr = playerWon ? "WIN" : "LOSE";
        string bannerTitle = playerWon ? "YOU WIN" : "GAME OVER";

        cout << "\n+==========================================================+\n";
        cout << "|                       " << left << setw(35) << bannerTitle << "|\n";
        cout << "+==========================================================+\n";
        cout << "|  CRO:                     " << left << setw(31) << croName << "|\n";
        cout << "|  Final Credibility:       " << left << setw(31) << credibility << "|\n";
        cout << "|  Ticks Used:              " << left << setw(31) << currentTick << "|\n";
        cout << "|  Flights Landed Safely:   " << left << setw(31) << flightsLanded << "|\n";
        cout << "|  Emergencies Resolved:    " << left << setw(31) << emergenciesResolved << "|\n";
        cout << "|  Crashes:                 " << left << setw(31) << crashCount << "|\n";
        cout << "|  Hijacks:                 " << left << setw(31) << hijackCount << "|\n";
        cout << "|  Cyber Breaches:          " << left << setw(31) << breachCount << "|\n";
        cout << "|  Missing Found:           " << left << setw(31) << missingFoundCount << "|\n";
        cout << "|  War Countered:           " << left << setw(31) << warCounteredCount << "|\n";
        if (!playerWon) {
            cout << "|  Failure Reason:          " << left << setw(31) << failureReason.substr(0, 31) << "|\n";
        }
        cout << "+==========================================================+\n";

        leaderboard.saveResult(croName, resultStr, credibility, currentTick, crashCount, hijackCount, breachCount);
    }

    void handleGameMenuChoice(int choice) {
        if (choice == 1) { // [01] Register Aircraft
            Flight* f = new Flight();
            cout << "Callsign: "; cin >> f->callsign;
            cin.ignore(1000, '\n');
            cout << "Aircraft Type: "; getline(cin, f->aircraftType);
            cout << "Airline: "; getline(cin, f->airline);
            cout << "Current Sector: "; getline(cin, f->currentSector);
            cout << "Fuel Remaining (ticks): "; cin >> f->fuelRemaining;
            cout << "Priority (1=War .. 9=Normal): "; cin >> f->priorityLevel;
            if (cin.fail() || f->fuelRemaining <= 0 || f->priorityLevel < 1 || f->priorityLevel > 9) {
                cin.clear();
                cin.ignore(1000, '\n');
                cout << "[ATC Error] Invalid aircraft parameters! -" << wrongCommandPenalty << " Credibility.\n";
                delete f;
                adjustCredibility(-wrongCommandPenalty);
                return;
            }
            f->plannedRunway = "Unassigned";
            f->arrivalTick = currentTick;
            registerNewFlightInternal(f);
            history.logCommand("Register Aircraft", f->callsign, currentTick);
            actionsLeft--;
        } else if (choice == 2) { // [02] Register Crew Member
            CrewMember cm;
            cout << "Employee ID: "; cin >> cm.employeeID;
            cin.ignore(1000, '\n');
            cout << "Crew Name: "; getline(cin, cm.name);
            cout << "Role: "; getline(cin, cm.role);
            cout << "Assigned Callsign: "; cin >> cm.assignedCallsign;
            registry.addCrew(cm);
            history.logCommand("Register Crew", cm.assignedCallsign, currentTick);
            actionsLeft--;
        } else if (choice == 3) { // [03] Search Flight by Call Sign
            string cs;
            cout << "Callsign: "; cin >> cs;
            Flight* f = registry.findFlight(cs);
            if (!f) {
                cout << "[ATC Error] Callsign " << cs << " not found. -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else {
                cout << "[FOUND] " << f->callsign << " | " << f->aircraftType << " | Sector: "
                     << f->currentSector << " | Runway: "
                     << (f->assignedRunway.empty() ? f->plannedRunway : f->assignedRunway)
                     << " | Fuel: " << f->fuelRemaining << " | Priority: P" << f->priorityLevel << "\n";
            }
            registry.showHashStats();
            actionsLeft--;
        } else if (choice == 4 || choice == 5) { // [04] Normal / [05] Emergency Arrival
            Flight* f = new Flight();
            cout << "Callsign: "; cin >> f->callsign;
            f->aircraftType = (choice == 4) ? "Airbus A320neo" : "Fighting Falcon (F-16)";
            f->airline = (choice == 4) ? "BlackBox" : "NullAir";
            cin.ignore(1000, '\n');
            cout << "Sector: "; getline(cin, f->currentSector);
            cout << "Fuel (ticks): "; cin >> f->fuelRemaining;
            if (choice == 4) {
                f->priorityLevel = 9;
                f->plannedRunway = "Runway 04";
            } else {
                cout << "Emergency Priority (1-8): "; cin >> f->priorityLevel;
                f->plannedRunway = "Runway 12";
            }
            if (cin.fail() || f->fuelRemaining <= 0 || f->priorityLevel < 1 || f->priorityLevel > 9) {
                cin.clear();
                cin.ignore(1000, '\n');
                cout << "[ATC Error] Invalid arrival input! -" << wrongCommandPenalty << " Credibility.\n";
                delete f;
                adjustCredibility(-wrongCommandPenalty);
                return;
            }
            f->arrivalTick = currentTick;
            registerNewFlightInternal(f);
            history.logCommand(choice == 4 ? "Add Normal Arrival" : "Add Emergency Arrival", f->callsign, currentTick);
            actionsLeft--;
        } else if (choice == 6) { // [06] Process Next Landing
            Flight* nextF = !dispatch.isEmptyNormal() ? dispatch.dequeueNormal() : dispatch.extractMin();
            if (!nextF) {
                cout << "[ATC Error] No flights waiting in landing queues. -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else if (nextF->assignedRunway.empty()) {
                cout << "[ATC Error] " << nextF->callsign << " has no cleared runway yet! Clear it first. -"
                     << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
                dispatch.syncFlightPlacement(nextF);
            } else {
                string cs = nextF->callsign;
                completeLanding(nextF);
                history.logCommand("Process Landing", cs, currentTick);
            }
            actionsLeft--;
        } else if (choice == 7) { // [07] Clear Flight for Runway
            string cs, rwyInput;
            cout << "Callsign: "; cin >> cs;
            cin.ignore(1000, '\n');
            cout << "Runway: "; getline(cin, rwyInput);

            string resolvedRwy = airspace.resolveRunwayName(trimWhitespace(rwyInput));
            Flight* f = registry.findFlight(cs);

            if (!f || !airspace.isRunway(resolvedRwy)) {
                cout << "[ATC Error] Invalid flight or runway! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else {
                RouteResult route = router.findFastestRoute(airspace, f->currentSector, resolvedRwy);
                if (!route.reachable || route.totalSeconds > f->fuelRemaining) {
                    cout << "[ATC Error] Flight cannot reach " << resolvedRwy
                         << " (unreachable or insufficient fuel)! -" << wrongCommandPenalty << " Credibility.\n";
                    adjustCredibility(-wrongCommandPenalty);
                } else {
                    history.pushSnapshot(f, "Clear Flight for Runway");
                    f->assignedRunway = resolvedRwy;
                    f->plannedRunway = airspace.shortRunwayLabel(resolvedRwy);
                    f->status = "Cleared";

                    string rwyShort = airspace.shortRunwayLabel(resolvedRwy);
                    if (f->priorityLevel == 1) {
                        adjustCredibility(warCounterGain);
                        emergenciesResolved++;
                        warCounteredCount++;
                        cout << "CRO: \"" << cs << ", cleared for forced landing " << rwyShort << ".\"\n";
                        cout << "War threat neutralized. Credibility +" << warCounterGain << " -> " << credibility << ".\n";
                    } else {
                        cout << "CRO: \"" << cs << ", cleared for landing " << rwyShort << ".\"\n";
                        cout << cs << ": \"Wilco, cleared " << rwyShort << ", " << cs << ".\"\n";
                    }
                    history.logCommand("Clear for " + rwyShort, cs, currentTick);
                }
            }
            actionsLeft -= towerDegraded ? 2 : 1;
        } else if (choice == 8) { // [08] Reroute Flight
            string cs, rwyInput;
            cout << "Callsign: "; cin >> cs;
            cin.ignore(1000, '\n');
            cout << "Alternate Runway: "; getline(cin, rwyInput);

            string resolvedRwy = airspace.resolveRunwayName(trimWhitespace(rwyInput));
            Flight* f = registry.findFlight(cs);
            if (!f || !airspace.isRunway(resolvedRwy)) {
                cout << "[ATC Error] Invalid flight or runway! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else {
                RouteResult route = router.findFastestRoute(airspace, f->currentSector, resolvedRwy);
                if (!route.reachable) {
                    cout << "[ATC Error] No active corridor to " << resolvedRwy << "! -" << wrongCommandPenalty << " Credibility.\n";
                    adjustCredibility(-wrongCommandPenalty);
                } else {
                    history.pushSnapshot(f, "Reroute Flight");
                    f->assignedRunway = resolvedRwy;
                    f->plannedRunway = airspace.shortRunwayLabel(resolvedRwy);
                    f->status = "Rerouted";
                    if (f->priorityLevel == 7) {
                        f->priorityLevel = 9;
                        dispatch.syncFlightPlacement(f);
                        emergenciesResolved++;
                    }
                    string rwyShort = airspace.shortRunwayLabel(resolvedRwy);
                    cout << "CRO: \"" << cs << ", rerouted to " << rwyShort << ".\"\n";
                    cout << cs << ": \"Wilco, vectoring " << rwyShort << ", " << cs << ".\"\n";
                    router.printRoute(route);
                    history.logCommand("Reroute to " + rwyShort, cs, currentTick);
                }
            }
            actionsLeft -= towerDegraded ? 2 : 1;
        } else if (choice == 9) { // [09] Intercept Aircraft (supports Callsign OR Furball Sector)
            string target;
            cin.ignore(1000, '\n');
            cout << "Callsign or Sector: "; getline(cin, target);
            target = trimWhitespace(target);

            // Check if target is a sector containing War/Hijack hostiles (Furball support)
            if (airspace.getSectorIndex(target) != -1) {
                int interceptedInSector = 0;
                bool hadWar = false;
                bool hadHijack = false;
                FlightNode* curr = registry.getHead();
                while (curr != nullptr) {
                    Flight* f = curr->data;
                    if (f->currentSector == target && (f->priorityLevel == 1 || f->priorityLevel == 2)) {
                        history.pushSnapshot(f, "Intercept Sector");
                        if (f->priorityLevel == 1) hadWar = true;
                        if (f->priorityLevel == 2) hadHijack = true;
                        f->priorityLevel = 9;
                        f->status = "Intercepted";
                        dispatch.syncFlightPlacement(f);
                        interceptedInSector++;
                    }
                    curr = curr->next;
                }

                if (interceptedInSector == 0) {
                    cout << "[ATC Error] No hostile or hijacked aircraft in " << target
                         << "! -" << wrongCommandPenalty << " Credibility.\n";
                    adjustCredibility(-wrongCommandPenalty);
                } else {
                    if (hadWar) {
                        adjustCredibility(warCounterGain);
                        warCounteredCount++;
                    }
                    if (hadHijack) {
                        adjustCredibility(hijackCounterGain);
                    }
                    emergenciesResolved += interceptedInSector;
                    if (interceptedInSector > 1) {
                        cout << "Both hostiles intercepted in one action. FURBALL countered.\n";
                    } else {
                        cout << "Hostile aircraft intercepted in " << target << ".\n";
                    }
                    cout << "Credibility +" << (hadWar ? warCounterGain : hijackCounterGain)
                         << " -> " << credibility << ".\n";
                    history.logCommand("Intercept Sector", target, currentTick);
                }
            } else {
                Flight* f = registry.findFlight(target);
                if (!f || (f->priorityLevel != 1 && f->priorityLevel != 2)) {
                    cout << "[ATC Error] Invalid target for intercept! -" << wrongCommandPenalty << " Credibility.\n";
                    adjustCredibility(-wrongCommandPenalty);
                } else {
                    history.pushSnapshot(f, "Intercept Aircraft");
                    if (f->priorityLevel == 1) {
                        adjustCredibility(warCounterGain);
                        warCounteredCount++;
                        cout << "Intercept team dispatched. WAR threat countered.\n";
                        cout << "Credibility +" << warCounterGain << " -> " << credibility << ".\n";
                    } else {
                        adjustCredibility(hijackCounterGain);
                        cout << "Intercept team dispatched. HIJACK countered.\n";
                        cout << "Credibility +" << hijackCounterGain << " -> " << credibility << ".\n";
                    }
                    f->priorityLevel = 9;
                    f->status = "Intercepted";
                    emergenciesResolved++;
                    dispatch.syncFlightPlacement(f);
                    history.logCommand("Intercept Aircraft", target, currentTick);
                }
            }
            actionsLeft--;
        } else if (choice == 10) { // [10] Escalate Priority
            string cs;
            int newP;
            cout << "Callsign: "; cin >> cs;
            cout << "New Priority (1-8): "; cin >> newP;
            if (cin.fail()) {
                cin.clear();
                cin.ignore(1000, '\n');
                cout << "[ATC Error] Numeric priority required! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
                return;
            }
            Flight* f = registry.findFlight(cs);
            if (!f || newP < 1 || newP > 8) {
                cout << "[ATC Error] Invalid flight or priority level! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else {
                history.pushSnapshot(f, "Escalate Priority");
                f->priorityLevel = newP;
                f->ticksInEmergency = 0;
                dispatch.syncFlightPlacement(f);
                cout << "Escalated " << cs << " to Priority P" << newP << ".\n";
                history.logCommand("Escalate Priority", cs, currentTick);
            }
            actionsLeft--;
        } else if (choice == 11) { // [11] Counter Cyber Attack
            string sectorInput;
            cin.ignore(1000, '\n');
            cout << "Sector: "; getline(cin, sectorInput);
            sectorInput = trimWhitespace(sectorInput);

            if (cyberActiveTicks == 0) {
                cout << "[ATC Error] No active cyber intrusion to counter! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else if (airspace.getSectorIndex(sectorInput) == -1) {
                cout << "[ATC Error] Unknown sector '" << sectorInput << "'! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else {
                cyberActiveTicks = 0;
                towerDegraded = false;
                adjustCredibility(cyberCounterGain);
                emergenciesResolved++;
                cout << "CRO: \"Counter-cyber protocol engaged on " << airspace.shortSectorLabel(sectorInput) << ".\"\n";
                cout << "Alert resolved. Credibility +" << cyberCounterGain << " -> " << credibility << ".\n";
                history.logCommand("Counter Cyber Attack", sectorInput, currentTick);
            }
            actionsLeft--;
        } else if (choice == 12) { // [12] Undo Last Command
            if (history.undo(registry, dispatch, currentTick)) {
                actionsLeft--;
            }
        } else if (choice == 13) { // [13] Display Pending Arrivals (Free)
            dispatch.displayNormalQueue();
            dispatch.displayHeap();
        } else if (choice == 14) { // [14] Display Crew Members (Free)
            registry.displayAllCrew();
        } else if (choice == 15) { // [15] Display Flight Records (Free)
            registry.displayAllFlights();
            bstManifest.inorderTraversal();
            history.displayHistory(5);
        } else if (choice == 16) { // [16] Display Airspace Network (Free)
            airspace.displayAdjacencyList();
            airspace.displayAdjacencyMatrix();
        } else if (choice == 17) { // [17] BFS Radar Sweep
            string src;
            cin.ignore(1000, '\n');
            cout << "Source Sector: "; getline(cin, src);
            radar.bfsFrom(airspace, trimWhitespace(src));
            actionsLeft--;
        } else if (choice == 18) { // [18] DFS Sector Traversal
            string src;
            cin.ignore(1000, '\n');
            cout << "Source Sector: "; getline(cin, src);
            radar.dfsFrom(airspace, trimWhitespace(src));
            cout << "Reachability Check (Alpha Tree -> Runway 27): "
                 << (radar.isReachable(airspace, "Alpha Tree (South)", "Runway 27") ? "YES" : "NO") << "\n";
            MissingFlight* mf = ghostRoster;
            while (mf != nullptr && mf->located) mf = mf->next;
            if (mf) {
                cout << "Reachability Check (" << mf->lastKnownSector << " -> Restricted Zone): "
                     << (radar.isReachable(airspace, mf->lastKnownSector, "Restricted Zone") ? "YES" : "NO") << "\n";
            }
            actionsLeft--;
        } else if (choice == 19) { // [19] Search for Missing Flight
            string sectorInput;
            cin.ignore(1000, '\n');
            cout << "Last known sector: "; getline(cin, sectorInput);
            sectorInput = trimWhitespace(sectorInput);

            MissingFlight* mf = ghostRoster;
            while (mf != nullptr && mf->located) mf = mf->next;

            if (!mf) {
                cout << "[ATC Error] No missing flights currently on Ghost Roster! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else if (credibility < mf->credibilityThreshold) {
                cout << "[ATC Error] Insufficient credibility (" << credibility << " < "
                     << mf->credibilityThreshold << ") to authorize search! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else if (sectorInput != mf->lastKnownSector) {
                cout << "[ATC Error] Radar sweep in " << sectorInput << " found no trace of "
                     << mf->flightName << "! -" << wrongCommandPenalty << " Credibility.\n";
                adjustCredibility(-wrongCommandPenalty);
            } else {
                cout << "Running BFS from Control Tower...\n";
                if (radar.searchMissingFlight(airspace, mf->lastKnownSector)) {
                    mf->located = true;
                    adjustCredibility(missingFoundGain);
                    emergenciesResolved++;
                    missingFoundCount++;
                    cout << "Flight " << mf->flightName << " located. Credibility +"
                         << missingFoundGain << " -> " << credibility << ".\n";
                    history.logCommand("Locate Missing Flight", mf->flightName, currentTick);
                } else {
                    cout << "[ATC Alert] Radar path to " << mf->lastKnownSector << " is severed!\n";
                }
            }
            actionsLeft--;
        } else if (choice == 20) { // [20] Find Fastest Route to Runway
            string src, rwy;
            cin.ignore(1000, '\n');
            cout << "Source Sector: "; getline(cin, src);
            cout << "Destination Runway: "; getline(cin, rwy);
            RouteResult r = router.findFastestRoute(airspace, trimWhitespace(src), trimWhitespace(rwy));
            router.printRoute(r);
            actionsLeft--;
        } else if (choice == 21) { // [21] Generate Minimum Radar Coverage
            mstReport.computeMST(airspace);
            mstReport.displayMST(airspace);
            mstReport.verifyConnectivity(airspace);
            actionsLeft--;
        } else if (choice == 22) { // [22] Compare BST and AVL Heights (Free)
            cout << "\n--- Tree Height Comparison (BST vs AVL) ---\n";
            cout << "  Current Active BST Height : " << bstManifest.height() << "\n";
            cout << "  Current Active AVL Height : " << avlIndex.height() << "\n";

            BSTflight demoBST;
            AVLflight demoAVL;
            Flight dummy[15];
            for (int i = 0; i < 15; i++) {
                dummy[i].callsign = "BB-" + to_string(100 + i);
                demoBST.insert(&dummy[i]);
                demoAVL.insert(&dummy[i]);
            }
            cout << "  15 Sequential Callsigns -> Unbalanced BST Height: " << demoBST.height()
                 << " | Balanced AVL Height: " << demoAVL.height() << "\n";
        } else if (choice == 23) { // [23] End Turn / Advance Tick
            actionsLeft = 0;
        } else if (choice == 24) { // [24] Exit to Main Menu
            gameOver = true;
            playerWon = false;
            failureReason = "CRO aborted mission early.";
        } else {
            cout << "[ATC Error] Invalid menu option! -" << wrongCommandPenalty << " Credibility.\n";
            adjustCredibility(-wrongCommandPenalty);
        }
    }

public:
    GameEngine()
        : ghostRoster(nullptr), scheduledCount(0), eventCount(0), maxTicks(30),
          startCredibility(100), wrongCommandPenalty(5), failedHijackPenalty(20),
          failedCyberPenalty(15), nonEmergencyRunwayPenalty(10), crashPenalty(50),
          hijackCounterGain(20), cyberCounterGain(15), warCounterGain(30),
          missingFoundGain(20), safeLandingGain(2), currentTick(1), credibility(100),
          actionsLeft(2), flightsLanded(0), emergenciesResolved(0), crashCount(0),
          hijackCount(0), breachCount(0), missingFoundCount(0), warCounteredCount(0),
          cyberActiveTicks(0), towerDegraded(false), gameOver(false), playerWon(false) {
        for (int i = 0; i < 30; i++) scheduledFlights[i] = nullptr;
    }

    ~GameEngine() {
        clearGhostRoster();
        clearScheduledFlights();
    }

    void startNewGame() {
        registry.clearAll();
        dispatch.reset();
        history.reset();
        bstManifest.destroyTree();
        avlIndex.destroyTree();
        clearGhostRoster();
        clearScheduledFlights();

        while (true) {
            cout << "\nEnter CRO name: ";
            getline(cin, croName);
            croName = trimWhitespace(croName);
            bool valid = !croName.empty();
            for (size_t i = 0; i < croName.length(); i++) {
                if (croName[i] == ' ') valid = false;
            }
            if (valid) break;
            cout << "[Input Error] CRO name cannot be empty or contain spaces (use '_' or '.').\n";
        }

        loadRulesConfig("rules.txt");
        loadAirspace("airspace.txt");
        loadInitialFlights("flights.txt");
        loadCrew("crew.txt");
        loadScenario("scenario.txt");

        currentTick = 1;
        flightsLanded = 0;
        emergenciesResolved = 0;
        crashCount = 0;
        hijackCount = 0;
        breachCount = 0;
        missingFoundCount = 0;
        warCounteredCount = 0;
        cyberActiveTicks = 0;
        towerDegraded = false;
        gameOver = false;
        playerWon = false;

        cout << "Loading scenario... " << registry.getFlightCount()
             << " flights active. " << maxTicks << " ticks to survive.\n";

        while (!gameOver) {
            actionsLeft = 2;
            displayStatusAndRadar();

            while (actionsLeft > 0 && !gameOver) {
                int choice;
                cout << "Choice: ";
                if (!(cin >> choice)) {
                    cin.clear();
                    cin.ignore(1000, '\n');
                    cout << "[ATC Error] Numeric choice required! -" << wrongCommandPenalty << " Credibility.\n";
                    adjustCredibility(-wrongCommandPenalty);
                    continue;
                }
                handleGameMenuChoice(choice);
            }

            if (!gameOver) {
                cout << "[End Turn - advancing to next tick]\n";
                processAutomaticTick();
            }
        }

        cin.ignore(1000, '\n');
        showEndSummaryModal();
    }

    void runMainMenu() {
        while (true) {
            cout << "\n+==========================================================+\n";
            cout << "|                 MAYDAY-404 - MAIN MENU                   |\n";
            cout << "+==========================================================+\n";
            cout << "|  [1] New Game                                            |\n";
            cout << "|  [2] View Leaderboard                                    |\n";
            cout << "|  [3] About                                               |\n";
            cout << "|  [4] Rules                                               |\n";
            cout << "|  [5] Exit                                                |\n";
            cout << "+==========================================================+\n";
            cout << "Choice: ";

            int opt;
            if (!(cin >> opt)) {
                cin.clear();
                cin.ignore(1000, '\n');
                cout << "[Input Error] Please enter a number between 1 and 5.\n";
                continue;
            }
            cin.ignore(1000, '\n');

            if (opt == 1) {
                startNewGame();
            } else if (opt == 2) {
                leaderboard.displayLeaderboard();
            } else if (opt == 3) {
                displayFileContents("about.txt",
                    "\nMayDay-404: Custom C++ Data Structures Air Traffic Control Simulation.");
            } else if (opt == 4) {
                displayFileContents("rules.txt",
                    "\nMax Ticks = 30\nStarting Credibility = 100");
            } else if (opt == 5) {
                cout << "Thank you for playing MayDay-404!\n";
                break;
            } else {
                cout << "[Input Error] Invalid option.\n";
            }
        }
    }
};

// ============================================================================
// ENTRY POINT
// ============================================================================

int main() {
    GameEngine simulation;
    simulation.runMainMenu();
    return 0;
}