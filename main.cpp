#include <iostream>
#include <string>
using namespace std;

// Stores the information of one flight
struct Flight {
    string callsign;
    string aircraftType;
    string airline;
    string origin;
    string destination;
    int passengerCount;
    int fuelRemaining;
    string currentSector;
    string assignedRunway;
    int arrivalTick;
    int priorityLevel;
};
class Node{
    public:
    Flight data;
    Node* next;
};
class registration{
    private:
    Node* head;
    Node* tail;
    public:
    void addflight(Flight f){
        Node*newnode= new Node(f);
        if(head== NULL){
            head=tail=newnode;
        }
        else{
            tail->next=newnode;
            tail=newnode;
        }
    }
    void displayAllFlights(){
        Node* temp = head;
        if (head == NULL) {
            cout << "No flights registered.\n";
            return;
        }
        while (temp != NULL) {
            cout << "Callsign: " << temp->data.callsign << endl;
            cout << "Aircraft: " << temp->data.aircraftType << endl;
            cout << "Fuel: " << temp->data.fuelRemaining << endl;
            cout<<"NO. of people: "<<temp->data.passengerCount<<endl;
            cout<<"Priorty Level : "<<temp->data.priorityLevel<<endl;
            cout<<"Sector: "<<temp->data.currentSector<<endl;
            cout<<"Origin: "<<temp->data.origin<<endl;
            cout<<"Destination: "<<temp->data.destination<<endl;
            
            cout << "-------------------\n";
            temp = temp->next;
        }
    }
        ~registration() {
        Node* temp;
        while (head != NULL) {
            temp = head;
            head = head->next;
            delete temp;
        }
        tail = NULL;
    }
};
int main(){
    registration r;
    Flight f;
    f.aircraftType = "BOMBER";
    f.airline = "PIA";
    f.arrivalTick = 1;
    f.assignedRunway = "R1";
    f.callsign = "BA404";
    f.currentSector = "Punjab";
    f.destination = "Peshawar";
    f.fuelRemaining = 20;
    f.origin = "Faisalabad";
    f.passengerCount = 50;
    f.priorityLevel = 1;
    r.addflight(f);
    r.displayAllFlights();
    return 0;
}