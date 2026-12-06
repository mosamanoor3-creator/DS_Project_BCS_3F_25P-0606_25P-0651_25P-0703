#include "Module4_BST.h"
#include <iostream>

using namespace std;

// ============================================================================
// BSTflight Implementation
// ============================================================================

BSTNode* BSTflight::insertRec(BSTNode* node, Flight* f) {
    if (!node) return new BSTNode(f);
    if (f->callsign < node->data->callsign) {
        node->left = insertRec(node->left, f);
    } else if (f->callsign > node->data->callsign) {
        node->right = insertRec(node->right, f);
    }
    return node;
}

Flight* BSTflight::searchRec(BSTNode* node, const string& callsign) const {
    if (!node) return nullptr;
    if (callsign == node->data->callsign) return node->data;
    if (callsign < node->data->callsign) return searchRec(node->left, callsign);
    return searchRec(node->right, callsign);
}

BSTNode* BSTflight::findMinNode(BSTNode* node) const {
    while (node && node->left != nullptr) node = node->left;
    return node;
}

BSTNode* BSTflight::removeRec(BSTNode* node, const string& callsign) {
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

void BSTflight::inorderRec(BSTNode* node) const {
    if (!node) return;
    inorderRec(node->left);
    cout << "  " << node->data->callsign << " (" << node->data->airline
         << " | Sector: " << node->data->currentSector << " | P" << node->data->priorityLevel << ")\n";
    inorderRec(node->right);
}

int BSTflight::heightRec(BSTNode* node) const {
    if (!node) return 0;
    int lh = heightRec(node->left);
    int rh = heightRec(node->right);
    return 1 + (lh > rh ? lh : rh);
}

void BSTflight::destroyRec(BSTNode* node) {
    if (!node) return;
    destroyRec(node->left);
    destroyRec(node->right);
    delete node;
}

BSTflight::BSTflight() : root(nullptr) {}

BSTflight::~BSTflight() {
    destroyTree();
}

void BSTflight::insert(Flight* f) {
    if (f) root = insertRec(root, f);
}

void BSTflight::remove(const string& callsign) {
    root = removeRec(root, callsign);
}

Flight* BSTflight::search(const string& callsign) const {
    return searchRec(root, callsign);
}

void BSTflight::inorderTraversal() const {
    cout << "\n--- Ordered Flight Manifest (BST In-Order) ---\n";
    if (!root) {
        cout << "  (Manifest empty)\n";
        return;
    }
    inorderRec(root);
}

int BSTflight::height() const {
    return heightRec(root);
}

void BSTflight::destroyTree() {
    destroyRec(root);
    root = nullptr;
}
