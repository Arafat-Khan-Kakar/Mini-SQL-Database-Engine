// ============================================================
// LinkedList.h  -  DATA STRUCTURE 3: DOUBLY LINKED LIST
// Stores all the rows of a table.
// Adding a row at the end is O(1); removing a known row is O(1).
// ============================================================
#ifndef LINKEDLIST_H
#define LINKEDLIST_H

#include <vector>
#include <cstddef>
#include "Value.h"
using namespace std;

// One row of a table. The row itself is also the list node.
struct Row {
    int id;              // internal unique row number
    vector<Value> v;     // the column values
    Row* prev;
    Row* next;
};

class RowList {
private:
    Row* head;
    Row* tail;
    int itemCount;

public:
    RowList() {
        head = NULL;
        tail = NULL;
        itemCount = 0;
    }

    ~RowList() {
        while (head != NULL) removeRow(head);
    }

    // add a new row at the end
    Row* addRow(int id, vector<Value> values) {
        Row* r = new Row;
        r->id = id;
        r->v = values;
        r->prev = tail;
        r->next = NULL;
        if (tail != NULL) tail->next = r;
        else head = r;
        tail = r;
        itemCount++;
        return r;
    }

    // remove a row (we already have its pointer, so no searching)
    void removeRow(Row* r) {
        if (r->prev != NULL) r->prev->next = r->next;
        else head = r->next;
        if (r->next != NULL) r->next->prev = r->prev;
        else tail = r->prev;
        delete r;
        itemCount--;
    }

    Row* first() { return head; }
    int size() { return itemCount; }
};

#endif
