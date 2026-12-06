#ifndef MODULE4_BST_H
#define MODULE4_BST_H

#include <string>
#include "CoreEntities.h"

// ============================================================================
// MODULE 4: BST FLIGHT MANIFEST
// Author: Osama Noor (25P-0606)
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

    BSTNode* insertRec(BSTNode* node, Flight* f);
    Flight* searchRec(BSTNode* node, const std::string& callsign) const;
    BSTNode* findMinNode(BSTNode* node) const;
    BSTNode* removeRec(BSTNode* node, const std::string& callsign);
    void inorderRec(BSTNode* node) const;
    int heightRec(BSTNode* node) const;
    void destroyRec(BSTNode* node);

public:
    BSTflight();
    ~BSTflight();

    // Inserts a flight ordered lexicographically by callsign
    void insert(Flight* f);

    // Deletes a flight by callsign using in-order successor replacement
    void remove(const std::string& callsign);

    // Searches for a flight by callsign in O(h) time
    Flight* search(const std::string& callsign) const;

    // Prints all flights in alphabetical callsign order
    void inorderTraversal() const;

    // Computes tree height (1-indexed node count on longest root-to-leaf path)
    int height() const;

    // Frees all BST nodes without deleting underlying Flight objects
    void destroyTree();
};

#endif // MODULE4_BST_H
