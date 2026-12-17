// ============================================================
// Stack.h  -  DATA STRUCTURE 2: STACK (linked list, LIFO)
// We need three stacks:
//   ExprStack - operands while converting WHERE into a tree
//   CharStack - operators ( AND / OR / '(' ) for the same job
//   UndoStack - history of changes, used by ROLLBACK
// ============================================================
#ifndef STACK_H
#define STACK_H

#include <string>
#include <vector>
#include <cstddef>
#include "Value.h"
using namespace std;

struct Expr;   // defined in Parser.h (we only need pointers here)

// ---------------- stack of expression-tree pointers ----------------
struct ExprNode {
    Expr* data;
    ExprNode* next;
};

class ExprStack {
private:
    ExprNode* topNode;
    int itemCount;

public:
    ExprStack() {
        topNode = NULL;
        itemCount = 0;
    }
    ~ExprStack() {
        while (!isEmpty()) pop();
    }
    void push(Expr* e) {
        ExprNode* n = new ExprNode;
        n->data = e;
        n->next = topNode;
        topNode = n;
        itemCount++;
    }
    Expr* pop() {
        ExprNode* old = topNode;
        Expr* e = old->data;
        topNode = old->next;
        delete old;
        itemCount--;
        return e;
    }
    bool isEmpty() { return topNode == NULL; }
    int size() { return itemCount; }
};

// ---------------- stack of characters ----------------
struct CharNode {
    char data;
    CharNode* next;
};

class CharStack {
private:
    CharNode* topNode;

public:
    CharStack() { topNode = NULL; }
    ~CharStack() {
        while (!isEmpty()) pop();
    }
    void push(char c) {
        CharNode* n = new CharNode;
        n->data = c;
        n->next = topNode;
        topNode = n;
    }
    char pop() {
        CharNode* old = topNode;
        char c = old->data;
        topNode = old->next;
        delete old;
        return c;
    }
    char top() { return topNode->data; }
    bool isEmpty() { return topNode == NULL; }
};

// ---------------- stack of undo records (for ROLLBACK) ----------------
const int UNDO_INSERT = 0;   // a row was inserted -> undo = delete it
const int UNDO_DELETE = 1;   // a row was deleted  -> undo = insert it back
const int UNDO_UPDATE = 2;   // a row was changed  -> undo = restore old values

struct UndoEntry {
    int kind;
    string table;
    vector<Value> vals;   // the row values needed to undo the change
    int group;            // all changes made by one command share a group number
    UndoEntry* next;
};

class UndoStack {
private:
    UndoEntry* topNode;

public:
    UndoStack() { topNode = NULL; }
    ~UndoStack() {
        while (topNode != NULL) {
            UndoEntry* e = pop();
            delete e;
        }
    }
    void push(int kind, string table, vector<Value> vals, int group) {
        UndoEntry* e = new UndoEntry;
        e->kind = kind;
        e->table = table;
        e->vals = vals;
        e->group = group;
        e->next = topNode;
        topNode = e;
    }
    UndoEntry* pop() {            // caller must delete the returned entry
        UndoEntry* e = topNode;
        topNode = e->next;
        return e;
    }
    int topGroup() { return topNode->group; }
    bool isEmpty() { return topNode == NULL; }
};

#endif
