// ============================================================
// AVL.h  -  DATA STRUCTURE 5: AVL TREE (self-balancing BST)
// A column index. Each node holds (column value, row pointer).
// Two rows can have the same column value, so nodes are ordered by
// (value, row id) - that keeps every node unique.
// Range queries (gpa > 3.0) walk the tree in order: O(log n + k).
// ============================================================
#ifndef AVL_H
#define AVL_H

#include <vector>
#include <cstddef>
#include "Value.h"
#include "LinkedList.h"
using namespace std;

struct AVLNode {
    Value key;
    int id;           // id of the row (tie-breaker)
    Row* row;
    AVLNode* left;
    AVLNode* right;
    int height;
};

class AVLTree {
private:
    AVLNode* root;

    int height(AVLNode* n) {
        if (n == NULL) return 0;
        return n->height;
    }

    void updateHeight(AVLNode* n) {
        int hl = height(n->left);
        int hr = height(n->right);
        if (hl > hr) n->height = 1 + hl;
        else n->height = 1 + hr;
    }

    AVLNode* rotateRight(AVLNode* y) {
        AVLNode* x = y->left;
        y->left = x->right;
        x->right = y;
        updateHeight(y);
        updateHeight(x);
        return x;
    }

    AVLNode* rotateLeft(AVLNode* x) {
        AVLNode* y = x->right;
        x->right = y->left;
        y->left = x;
        updateHeight(x);
        updateHeight(y);
        return y;
    }

    // fix the balance of node n (4 cases: LL, LR, RR, RL)
    AVLNode* rebalance(AVLNode* n) {
        updateHeight(n);
        int balance = height(n->left) - height(n->right);
        if (balance > 1) {
            if (height(n->left->left) < height(n->left->right))
                n->left = rotateLeft(n->left);          // LR case
            return rotateRight(n);                      // LL case
        }
        if (balance < -1) {
            if (height(n->right->right) < height(n->right->left))
                n->right = rotateRight(n->right);       // RL case
            return rotateLeft(n);                       // RR case
        }
        return n;
    }

    int compareEntries(const Value& k1, int id1, const Value& k2, int id2) {
        int c = compareValues(k1, k2);
        if (c != 0) return c;
        if (id1 < id2) return -1;
        if (id1 > id2) return 1;
        return 0;
    }

    AVLNode* insertNode(AVLNode* n, const Value& key, Row* row) {
        if (n == NULL) {
            AVLNode* nn = new AVLNode;
            nn->key = key;
            nn->id = row->id;
            nn->row = row;
            nn->left = NULL;
            nn->right = NULL;
            nn->height = 1;
            return nn;
        }
        int c = compareEntries(key, row->id, n->key, n->id);
        if (c < 0) n->left = insertNode(n->left, key, row);
        else if (c > 0) n->right = insertNode(n->right, key, row);
        else return n;
        return rebalance(n);
    }

    AVLNode* minNode(AVLNode* n) {
        while (n->left != NULL) n = n->left;
        return n;
    }

    AVLNode* removeNode(AVLNode* n, const Value& key, int id) {
        if (n == NULL) return NULL;
        int c = compareEntries(key, id, n->key, n->id);
        if (c < 0) {
            n->left = removeNode(n->left, key, id);
        } else if (c > 0) {
            n->right = removeNode(n->right, key, id);
        } else {
            // found the node to delete
            if (n->left == NULL || n->right == NULL) {
                AVLNode* child;
                if (n->left != NULL) child = n->left;
                else child = n->right;
                delete n;
                return child;
            }
            // two children: replace with the smallest node of the right side
            AVLNode* s = minNode(n->right);
            n->key = s->key;
            n->id = s->id;
            n->row = s->row;
            n->right = removeNode(n->right, n->key, n->id);
        }
        return rebalance(n);
    }

    // in-order walk that only visits keys inside [lo, hi]
    void rangeNode(AVLNode* n, bool hasLo, const Value& lo, bool loInc,
                   bool hasHi, const Value& hi, bool hiInc, vector<Row*>& out) {
        if (n == NULL) return;

        // the left side can only help if lo <= this key
        if (!hasLo || compareValues(lo, n->key) <= 0)
            rangeNode(n->left, hasLo, lo, loInc, hasHi, hi, hiInc, out);

        bool aboveLo = true;
        if (hasLo) {
            int c = compareValues(n->key, lo);
            if (loInc) aboveLo = (c >= 0);
            else aboveLo = (c > 0);
        }
        bool belowHi = true;
        if (hasHi) {
            int c = compareValues(n->key, hi);
            if (hiInc) belowHi = (c <= 0);
            else belowHi = (c < 0);
        }
        if (aboveLo && belowHi) out.push_back(n->row);

        // the right side can only help if this key <= hi
        if (!hasHi || compareValues(n->key, hi) <= 0)
            rangeNode(n->right, hasLo, lo, loInc, hasHi, hi, hiInc, out);
    }

    void destroy(AVLNode* n) {
        if (n == NULL) return;
        destroy(n->left);
        destroy(n->right);
        delete n;
    }

public:
    AVLTree() { root = NULL; }
    ~AVLTree() { destroy(root); }

    void insert(const Value& key, Row* row) {          // O(log n)
        root = insertNode(root, key, row);
    }

    void remove(const Value& key, Row* row) {          // O(log n)
        root = removeNode(root, key, row->id);
    }

    // put every row whose key is between lo and hi into 'out'
    void range(bool hasLo, const Value& lo, bool loInc,
               bool hasHi, const Value& hi, bool hiInc, vector<Row*>& out) {
        rangeNode(root, hasLo, lo, loInc, hasHi, hi, hiInc, out);
    }
};

#endif
