// ============================================================
// Heap.h  -  DATA STRUCTURE 6: HEAP (binary heap in an array)
// Used for ORDER BY ... LIMIT k.
//   worstOnTop = true : the root is the WORST row kept so far.
//                       We keep only k rows, so we do O(n log k) work
//                       instead of sorting all n rows.
//   worstOnTop = false: the root is the BEST row (plain heap sort).
// ============================================================
#ifndef HEAP_H
#define HEAP_H

#include <vector>
#include <algorithm>
#include "Value.h"
#include "LinkedList.h"
using namespace std;

class RowHeap {
private:
    vector<Row*> a;     // the heap array
    int col;            // column we sort by
    bool desc;          // true = largest first
    bool worstOnTop;

    // is row x better than row y for the requested ordering?
    bool better(Row* x, Row* y) {
        int c = compareValues(x->v[col], y->v[col]);
        if (desc) return c > 0;
        return c < 0;
    }

    // must x sit closer to the root than y?
    bool above(Row* x, Row* y) {
        if (worstOnTop) return better(y, x);
        return better(x, y);
    }

    void siftUp(int i) {
        while (i > 0) {
            int parent = (i - 1) / 2;
            if (!above(a[i], a[parent])) break;
            swap(a[i], a[parent]);
            i = parent;
        }
    }

    void siftDown(int i) {
        int n = (int)a.size();
        while (true) {
            int left = 2 * i + 1;
            int right = 2 * i + 2;
            int best = i;
            if (left < n && above(a[left], a[best])) best = left;
            if (right < n && above(a[right], a[best])) best = right;
            if (best == i) break;
            swap(a[i], a[best]);
            i = best;
        }
    }

public:
    RowHeap(int column, bool descending, bool keepWorstOnTop) {
        col = column;
        desc = descending;
        worstOnTop = keepWorstOnTop;
    }

    void push(Row* r) {                       // O(log n)
        a.push_back(r);
        siftUp((int)a.size() - 1);
    }

    Row* top() { return a[0]; }               // O(1)

    void pop() {                              // O(log n)
        a[0] = a[a.size() - 1];
        a.pop_back();
        if (!a.empty()) siftDown(0);
    }

    int size() { return (int)a.size(); }
    bool empty() { return a.empty(); }
    bool betterThan(Row* x, Row* y) { return better(x, y); }
};

#endif
