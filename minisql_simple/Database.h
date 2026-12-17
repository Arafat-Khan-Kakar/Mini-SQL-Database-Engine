// ============================================================
// Database.h  -  the engine: tables, indexes, running commands,
//                saving/loading, benchmark
// ============================================================
#ifndef DATABASE_H
#define DATABASE_H

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include "Value.h"
#include "Stack.h"
#include "LinkedList.h"
#include "HashTable.h"
#include "AVL.h"
#include "Heap.h"
#include "Parser.h"
using namespace std;

// ---------------- one table ----------------
struct Table {
    string name;
    vector<string> cols;           // column names
    vector<int> types;             // column types
    RowList rows;                  // all rows (linked list)
    HashTable* pk;                 // hash index on the FIRST column (primary key)
    vector<AVLTree*> idx;          // AVL index per column (NULL = no index)
    int nextId;

    Table() {
        pk = new HashTable(100003);
        nextId = 1;
    }
    ~Table() {
        delete pk;
        for (unsigned int k = 0; k < idx.size(); k++) delete idx[k];
    }
    int colIndex(string c) {
        for (unsigned int k = 0; k < cols.size(); k++) {
            if (cols[k] == c) return (int)k;
        }
        return -1;
    }
};

// describes HOW a query will find its rows (shown by EXPLAIN)
struct AccessPlan {
    Expr* expr;           // the condition that can use an index (or NULL)
    bool usePK;           // true = hash lookup, false = AVL range scan
    string description;
    AccessPlan() {
        expr = NULL;
        usePK = false;
    }
};

class Database {
private:
    HashTable* catalog;        // table name -> Table*   (HASH TABLE)
    UndoStack undo;            // history for ROLLBACK   (STACK)
    int groupCounter;
    bool optimized;            // false = ignore indexes and top-k (used by BENCHMARK)
    bool quiet;                // true = do not print results (used by BENCHMARK)
    int lastCount;
    string dbPath;

    // ======================= small helpers =======================
    Table* getTable(string name) {
        Table* t = (Table*)catalog->find(name);
        if (t == NULL) throw "Table '" + name + "' does not exist";
        return t;
    }

    void say(string text) {
        if (!quiet) cout << text << endl;
    }

    // make a value fit the column type (INT is allowed in a FLOAT column)
    Value coerceValue(int colType, Value v, string colName) {
        if (colType == v.type) return v;
        if (colType == TYPE_FLOAT && v.type == TYPE_INT) return makeFloat((double)v.i);
        throw "Type mismatch for column '" + colName + "': expected " + typeName(colType);
    }

    // ======================= row operations =======================
    // add a row to the list, the hash index and every AVL index
    Row* insertRow(Table* t, vector<Value> vals) {
        if (vals.size() != t->cols.size()) {
            throw "Table '" + t->name + "' has " + intToString((int)t->cols.size()) +
                  " columns but " + intToString((int)vals.size()) + " values were given";
        }
        for (unsigned int c = 0; c < vals.size(); c++) {
            vals[c] = coerceValue(t->types[c], vals[c], t->cols[c]);
        }
        string key = valueToString(vals[0]);
        if (t->pk->find(key) != NULL) throw "Duplicate primary key '" + key + "'";

        Row* r = t->rows.addRow(t->nextId, vals);
        t->nextId++;
        t->pk->insert(key, r);
        for (unsigned int c = 0; c < t->idx.size(); c++) {
            if (t->idx[c] != NULL) t->idx[c]->insert(r->v[c], r);
        }
        return r;
    }

    // remove a row from the hash index, the AVL indexes and the list
    void removeRow(Table* t, Row* r) {
        t->pk->remove(valueToString(r->v[0]));
        for (unsigned int c = 0; c < t->idx.size(); c++) {
            if (t->idx[c] != NULL) t->idx[c]->remove(r->v[c], r);
        }
        t->rows.removeRow(r);
    }

    // change the values of a row and keep the AVL indexes correct
    void setRow(Table* t, Row* r, vector<Value> newVals) {
        for (unsigned int c = 0; c < t->idx.size(); c++) {
            if (t->idx[c] != NULL && compareValues(r->v[c], newVals[c]) != 0) {
                t->idx[c]->remove(r->v[c], r);
                t->idx[c]->insert(newVals[c], r);
            }
        }
        r->v = newVals;
    }

    // undo every change that belongs to one command (used by ROLLBACK)
    int undoGroup(int group) {
        int count = 0;
        while (!undo.isEmpty() && undo.topGroup() == group) {
            UndoEntry* e = undo.pop();
            Table* t = (Table*)catalog->find(e->table);
            if (t != NULL) {
                if (e->kind == UNDO_INSERT) {
                    Row* r = (Row*)t->pk->find(valueToString(e->vals[0]));
                    if (r != NULL) removeRow(t, r);
                }
                else if (e->kind == UNDO_DELETE) {
                    insertRow(t, e->vals);
                }
                else {
                    Row* r = (Row*)t->pk->find(valueToString(e->vals[0]));
                    if (r != NULL) setRow(t, r, e->vals);
                }
                count++;
            }
            delete e;
        }
        return count;
    }

    // ======================= WHERE handling =======================
    // check column names and types in the WHERE tree, remember column numbers
    void validate(Table* t, Expr* e) {
        if (e == NULL) return;
        if (e->kind != EXPR_CMP) {
            validate(t, e->left);
            validate(t, e->right);
            return;
        }
        e->colIndex = t->colIndex(e->col);
        if (e->colIndex < 0) throw "Unknown column '" + e->col + "'";
        bool columnIsText = (t->types[e->colIndex] == TYPE_TEXT);
        bool valueIsText = (e->lit.type == TYPE_TEXT);
        if (columnIsText != valueIsText)
            throw "Type mismatch: column '" + e->col + "' is " + typeName(t->types[e->colIndex]);
    }

    // does this row satisfy the WHERE tree?  (recursive walk of the tree)
    bool evaluate(Expr* e, Row* r) {
        if (e->kind == EXPR_AND) return evaluate(e->left, r) && evaluate(e->right, r);
        if (e->kind == EXPR_OR) return evaluate(e->left, r) || evaluate(e->right, r);
        int c = compareValues(r->v[e->colIndex], e->lit);
        if (e->op == OP_EQ) return c == 0;
        if (e->op == OP_NE) return c != 0;
        if (e->op == OP_LT) return c < 0;
        if (e->op == OP_LE) return c <= 0;
        if (e->op == OP_GT) return c > 0;
        return c >= 0;
    }

    // can the primary-key hash index answer this comparison?
    bool pkUsable(Table* t, Expr* e) {
        if (e->colIndex != 0 || e->op != OP_EQ) return false;
        return t->types[0] == e->lit.type || t->types[0] == TYPE_FLOAT;
    }

    // look for a comparison we can answer with an index.
    // We only walk through AND nodes (an OR cannot use a single index).
    Expr* findIndexable(Table* t, Expr* e) {
        if (e->kind == EXPR_CMP) {
            if (e->op == OP_NE) return NULL;
            if (pkUsable(t, e)) return e;
            if (t->idx[e->colIndex] != NULL) return e;
            return NULL;
        }
        if (e->kind == EXPR_AND) {
            Expr* x = findIndexable(t, e->left);
            if (x != NULL) return x;
            return findIndexable(t, e->right);
        }
        return NULL;
    }

    // the "query optimizer": choose hash lookup, AVL scan or full scan
    AccessPlan choosePlan(Table* t, Expr* where) {
        AccessPlan plan;
        if (optimized && where != NULL) {
            plan.expr = findIndexable(t, where);
            if (plan.expr != NULL) {
                if (pkUsable(t, plan.expr)) {
                    plan.usePK = true;
                    plan.description = "Hash index lookup on primary key '" + t->cols[0] + "'  [O(1)]";
                } else {
                    plan.description = "AVL index range scan on '" + plan.expr->col + "'  [O(log n + k)]";
                }
            }
        }
        if (plan.expr == NULL) plan.description = "Full table scan  [O(n)]";
        return plan;
    }

    // Combine ALL conditions on one column into one range.
    // Example: val >= 5 AND val <= 10  ->  lo = 5, hi = 10
    void gatherBounds(Expr* e, int colIndex, bool& hasLo, Value& lo, bool& loInc,
                      bool& hasHi, Value& hi, bool& hiInc) {
        if (e->kind == EXPR_AND) {
            gatherBounds(e->left, colIndex, hasLo, lo, loInc, hasHi, hi, hiInc);
            gatherBounds(e->right, colIndex, hasLo, lo, loInc, hasHi, hi, hiInc);
            return;
        }
        if (e->kind != EXPR_CMP || e->colIndex != colIndex || e->op == OP_NE) return;

        bool isLow = (e->op == OP_GT || e->op == OP_GE || e->op == OP_EQ);
        bool isHigh = (e->op == OP_LT || e->op == OP_LE || e->op == OP_EQ);
        bool inclusive = (e->op == OP_GE || e->op == OP_LE || e->op == OP_EQ);

        if (isLow) {
            if (!hasLo) {
                hasLo = true; lo = e->lit; loInc = inclusive;
            } else {
                int c = compareValues(e->lit, lo);
                if (c > 0 || (c == 0 && !inclusive)) { lo = e->lit; loInc = inclusive; }
            }
        }
        if (isHigh) {
            if (!hasHi) {
                hasHi = true; hi = e->lit; hiInc = inclusive;
            } else {
                int c = compareValues(e->lit, hi);
                if (c < 0 || (c == 0 && !inclusive)) { hi = e->lit; hiInc = inclusive; }
            }
        }
    }

    // find all rows that match the WHERE condition (using an index if possible)
    vector<Row*> collect(Table* t, Expr* where, AccessPlan& plan) {
        vector<Row*> result;
        plan = choosePlan(t, where);

        if (plan.expr != NULL && plan.usePK) {
            // hash lookup
            Value key = plan.expr->lit;
            if (t->types[0] == TYPE_FLOAT) key = makeFloat(numberOf(key));
            Row* r = (Row*)t->pk->find(valueToString(key));
            if (r != NULL && evaluate(where, r)) result.push_back(r);
        }
        else if (plan.expr != NULL) {
            // AVL range scan, then check the full WHERE on the candidates
            bool hasLo = false, loInc = false, hasHi = false, hiInc = false;
            Value lo, hi;
            gatherBounds(where, plan.expr->colIndex, hasLo, lo, loInc, hasHi, hi, hiInc);
            vector<Row*> candidates;
            t->idx[plan.expr->colIndex]->range(hasLo, lo, loInc, hasHi, hi, hiInc, candidates);
            for (unsigned int k = 0; k < candidates.size(); k++) {
                if (evaluate(where, candidates[k])) result.push_back(candidates[k]);
            }
        }
        else {
            // full table scan: walk the whole linked list
            for (Row* r = t->rows.first(); r != NULL; r = r->next) {
                if (where == NULL || evaluate(where, r)) result.push_back(r);
            }
        }
        return result;
    }

    // ======================= printing =======================
    void printLine(vector<int>& w) {
        cout << "+";
        for (unsigned int i = 0; i < w.size(); i++) {
            for (int k = 0; k < w[i] + 2; k++) cout << "-";
            cout << "+";
        }
        cout << endl;
    }

    void printRow(vector<string>& cells, vector<int>& w) {
        cout << "|";
        for (unsigned int i = 0; i < cells.size(); i++) {
            cout << " " << cells[i];
            for (int k = (int)cells[i].size(); k < w[i]; k++) cout << " ";
            cout << " |";
        }
        cout << endl;
    }

    void printTable(vector<string>& headers, vector< vector<string> >& rows) {
        vector<int> w;
        for (unsigned int i = 0; i < headers.size(); i++) w.push_back((int)headers[i].size());
        for (unsigned int r = 0; r < rows.size(); r++) {
            for (unsigned int i = 0; i < rows[r].size(); i++) {
                if ((int)rows[r][i].size() > w[i]) w[i] = (int)rows[r][i].size();
            }
        }
        printLine(w);
        printRow(headers, w);
        printLine(w);
        for (unsigned int r = 0; r < rows.size(); r++) printRow(rows[r], w);
        printLine(w);
    }

    // ======================= commands =======================
    void doCreateTable(Statement* st) {
        if (catalog->find(st->table) != NULL) throw "Table '" + st->table + "' already exists";
        for (unsigned int i = 0; i < st->colNames.size(); i++) {
            for (unsigned int j = i + 1; j < st->colNames.size(); j++) {
                if (st->colNames[i] == st->colNames[j])
                    throw "Duplicate column name '" + st->colNames[i] + "'";
            }
        }
        Table* t = new Table();
        t->name = st->table;
        t->cols = st->colNames;
        t->types = st->colTypes;
        for (unsigned int c = 0; c < t->cols.size(); c++) t->idx.push_back(NULL);
        catalog->insert(t->name, t);
        say("Table '" + t->name + "' created (primary key: " + t->cols[0] + ")");
    }

    void doDrop(string name) {
        Table* t = getTable(name);
        catalog->remove(name);
        delete t;
        say("Table '" + name + "' dropped");
    }

    void doInsert(Statement* st) {
        Table* t = getTable(st->table);
        groupCounter++;
        int group = groupCounter;
        try {
            for (unsigned int k = 0; k < st->rows.size(); k++) {
                Row* r = insertRow(t, st->rows[k]);
                undo.push(UNDO_INSERT, t->name, r->v, group);
            }
        } catch (string e) {
            undoGroup(group);          // if one row fails, remove the rows already added
            throw e;
        }
        say(intToString((int)st->rows.size()) + " row(s) inserted");
    }

    void doCreateIndex(Statement* st) {
        Table* t = getTable(st->table);
        int c = t->colIndex(st->indexCol);
        if (c < 0) throw "Unknown column '" + st->indexCol + "'";
        if (t->idx[c] != NULL) throw "Index on '" + st->indexCol + "' already exists";
        AVLTree* tree = new AVLTree();
        for (Row* r = t->rows.first(); r != NULL; r = r->next) tree->insert(r->v[c], r);
        t->idx[c] = tree;
        say("AVL index created on " + t->name + "(" + st->indexCol + ")");
    }

    void doSelect(Statement* st) {
        Table* t = getTable(st->table);
        validate(t, st->where);

        // which columns to show?
        vector<int> shown;
        vector<string> headers;
        int aggColumn = -1;
        if (st->agg != "") {
            if (st->aggCol != "*") {
                aggColumn = t->colIndex(st->aggCol);
                if (aggColumn < 0) throw "Unknown column '" + st->aggCol + "'";
                if ((st->agg == "SUM" || st->agg == "AVG") && t->types[aggColumn] == TYPE_TEXT)
                    throw st->agg + " needs a numeric column";
            } else if (st->agg != "COUNT") {
                throw st->agg + "(*) is not allowed; name a column";
            }
        }
        else if (st->star) {
            for (unsigned int c = 0; c < t->cols.size(); c++) {
                shown.push_back((int)c);
                headers.push_back(t->cols[c]);
            }
        }
        else {
            for (unsigned int k = 0; k < st->selCols.size(); k++) {
                int c = t->colIndex(st->selCols[k]);
                if (c < 0) throw "Unknown column '" + st->selCols[k] + "'";
                shown.push_back(c);
                headers.push_back(st->selCols[k]);
            }
        }
        int orderCol = -1;
        if (st->hasOrder) {
            orderCol = t->colIndex(st->orderCol);
            if (orderCol < 0) throw "Unknown column '" + st->orderCol + "'";
        }

        // EXPLAIN: only show the plan, do not run the query
        if (st->explain) {
            AccessPlan plan = choosePlan(t, st->where);
            cout << "Plan:" << endl;
            cout << "  Access : " << plan.description << endl;
            if (st->where != NULL && plan.expr != NULL)
                cout << "  Filter : the full WHERE condition is checked on each candidate row" << endl;
            if (st->hasOrder) {
                if (st->limit >= 0 && optimized)
                    cout << "  Sort   : heap of size " << st->limit << " (top-k)  [O(n log k)]" << endl;
                else
                    cout << "  Sort   : heap sort of all matching rows  [O(n log n)]" << endl;
            }
            return;
        }

        // 1) find the matching rows
        AccessPlan plan;
        vector<Row*> rows = collect(t, st->where, plan);

        // 2) aggregate functions give ONE result
        if (st->agg != "") {
            string label = st->agg + "(" + st->aggCol + ")";
            string result;
            if (st->agg == "COUNT") {
                result = intToString((int)rows.size());
            }
            else if (rows.empty()) {
                if (st->agg == "SUM") result = "0";
                else result = "NULL";
            }
            else if (st->agg == "SUM" || st->agg == "AVG") {
                double sum = 0;
                for (unsigned int k = 0; k < rows.size(); k++) sum = sum + numberOf(rows[k]->v[aggColumn]);
                if (st->agg == "AVG") result = valueToString(makeFloat(sum / rows.size()));
                else if (t->types[aggColumn] == TYPE_INT) result = doubleToString(sum, "%.0f");
                else result = valueToString(makeFloat(sum));
            }
            else {
                Row* best = rows[0];
                for (unsigned int k = 1; k < rows.size(); k++) {
                    int c = compareValues(rows[k]->v[aggColumn], best->v[aggColumn]);
                    if (st->agg == "MIN" && c < 0) best = rows[k];
                    if (st->agg == "MAX" && c > 0) best = rows[k];
                }
                result = valueToString(best->v[aggColumn]);
            }
            lastCount = 1;
            if (!quiet) {
                vector<string> h;
                h.push_back(label);
                vector< vector<string> > out;
                vector<string> line;
                line.push_back(result);
                out.push_back(line);
                printTable(h, out);
                cout << "(" << plan.description << ")" << endl;
            }
            return;
        }

        // 3) ORDER BY using a HEAP
        if (st->hasOrder) {
            vector<Row*> sorted;
            if (st->limit >= 0 && optimized) {
                // keep only the best k rows; the heap root is the WORST of them
                int k = st->limit;
                RowHeap heap(orderCol, st->desc, true);
                if (k > 0) {
                    for (unsigned int i = 0; i < rows.size(); i++) {
                        if (heap.size() < k) {
                            heap.push(rows[i]);
                        } else if (heap.betterThan(rows[i], heap.top())) {
                            heap.pop();
                            heap.push(rows[i]);
                        }
                    }
                }
                while (!heap.empty()) {          // worst comes out first, so reverse after
                    sorted.push_back(heap.top());
                    heap.pop();
                }
                for (unsigned int i = 0; i < sorted.size() / 2; i++) {
                    swap(sorted[i], sorted[sorted.size() - 1 - i]);
                }
            } else {
                // heap sort of everything (the root is the BEST row)
                RowHeap heap(orderCol, st->desc, false);
                for (unsigned int i = 0; i < rows.size(); i++) heap.push(rows[i]);
                while (!heap.empty()) {
                    sorted.push_back(heap.top());
                    heap.pop();
                }
                if (st->limit >= 0 && sorted.size() > (unsigned int)st->limit) sorted.resize(st->limit);
            }
            rows = sorted;
        }
        else if (st->limit >= 0 && rows.size() > (unsigned int)st->limit) {
            rows.resize(st->limit);
        }

        lastCount = (int)rows.size();
        if (quiet) return;

        // 4) print
        vector< vector<string> > out;
        for (unsigned int r = 0; r < rows.size(); r++) {
            vector<string> line;
            for (unsigned int k = 0; k < shown.size(); k++) line.push_back(valueToString(rows[r]->v[shown[k]]));
            out.push_back(line);
        }
        printTable(headers, out);
        cout << "(" << rows.size() << " row(s) | " << plan.description << ")" << endl;
    }

    void doUpdate(Statement* st) {
        Table* t = getTable(st->table);
        validate(t, st->where);

        vector<int> setCols;
        vector<Value> setVals;
        for (unsigned int k = 0; k < st->sets.size(); k++) {
            int c = t->colIndex(st->sets[k].col);
            if (c < 0) throw "Unknown column '" + st->sets[k].col + "'";
            if (c == 0) throw "Cannot update the primary key column '" + st->sets[k].col + "'";
            setCols.push_back(c);
            setVals.push_back(coerceValue(t->types[c], st->sets[k].val, st->sets[k].col));
        }

        AccessPlan plan;
        vector<Row*> rows = collect(t, st->where, plan);
        groupCounter++;
        for (unsigned int r = 0; r < rows.size(); r++) {
            undo.push(UNDO_UPDATE, t->name, rows[r]->v, groupCounter);   // remember old values
            vector<Value> newVals = rows[r]->v;
            for (unsigned int k = 0; k < setCols.size(); k++) newVals[setCols[k]] = setVals[k];
            setRow(t, rows[r], newVals);
        }
        say(intToString((int)rows.size()) + " row(s) updated");
    }

    void doDelete(Statement* st) {
        Table* t = getTable(st->table);
        validate(t, st->where);
        AccessPlan plan;
        vector<Row*> rows = collect(t, st->where, plan);
        groupCounter++;
        for (unsigned int r = 0; r < rows.size(); r++) {
            undo.push(UNDO_DELETE, t->name, rows[r]->v, groupCounter);
            removeRow(t, rows[r]);
        }
        say(intToString((int)rows.size()) + " row(s) deleted");
    }

    void doRollback() {
        if (undo.isEmpty()) throw string("Nothing to roll back");
        int n = undoGroup(undo.topGroup());
        say("Rolled back the last change (" + intToString(n) + " row(s) restored)");
    }

    void doShowTables() {
        vector<string> headers;
        headers.push_back("table");
        headers.push_back("rows");
        headers.push_back("AVL indexes");
        vector< vector<string> > out;
        for (int b = 0; b < catalog->getBucketCount(); b++) {
            for (HashNode* n = catalog->getBucket(b); n != NULL; n = n->next) {
                Table* t = (Table*)n->value;
                string ix = "";
                for (unsigned int c = 0; c < t->idx.size(); c++) {
                    if (t->idx[c] != NULL) {
                        if (ix != "") ix = ix + ", ";
                        ix = ix + t->cols[c];
                    }
                }
                if (ix == "") ix = "-";
                vector<string> line;
                line.push_back(t->name);
                line.push_back(intToString(t->rows.size()));
                line.push_back(ix);
                out.push_back(line);
            }
        }
        if (out.empty()) {
            cout << "No tables yet. Try: CREATE TABLE students (id INT, name TEXT, gpa FLOAT);" << endl;
            return;
        }
        printTable(headers, out);
    }

    void doDescribe(string name) {
        Table* t = getTable(name);
        vector<string> headers;
        headers.push_back("column");
        headers.push_back("type");
        headers.push_back("notes");
        vector< vector<string> > out;
        for (unsigned int c = 0; c < t->cols.size(); c++) {
            string note = "";
            if (c == 0) note = "PRIMARY KEY (hash index)";
            if (t->idx[c] != NULL) {
                if (note != "") note = note + ", ";
                note = note + "AVL index";
            }
            vector<string> line;
            line.push_back(t->cols[c]);
            line.push_back(typeName(t->types[c]));
            line.push_back(note);
            out.push_back(line);
        }
        printTable(headers, out);
    }

    // ======================= saving and loading =======================
    void saveToFile() {
        // make sure the folder (for example "data") exists
        size_t slash = dbPath.find_last_of("/\\");
        if (slash != string::npos) {
            string dir = dbPath.substr(0, slash);
#ifdef _WIN32
            _mkdir(dir.c_str());
#else
            mkdir(dir.c_str(), 0755);
#endif
        }
        ofstream f(dbPath.c_str());
        if (!f) throw "Cannot write the file " + dbPath;

        for (int b = 0; b < catalog->getBucketCount(); b++) {
            for (HashNode* n = catalog->getBucket(b); n != NULL; n = n->next) {
                Table* t = (Table*)n->value;
                f << "TABLE " << t->name << "\n";
                f << "COLUMNS " << t->cols.size() << "\n";
                for (unsigned int c = 0; c < t->cols.size(); c++) f << t->cols[c] << " " << t->types[c] << "\n";
                int indexCount = 0;
                for (unsigned int c = 0; c < t->idx.size(); c++) if (t->idx[c] != NULL) indexCount++;
                f << "INDEXES " << indexCount << "\n";
                for (unsigned int c = 0; c < t->idx.size(); c++) if (t->idx[c] != NULL) f << c << "\n";
                f << "ROWS " << t->rows.size() << "\n";
                for (Row* r = t->rows.first(); r != NULL; r = r->next) {
                    for (unsigned int c = 0; c < r->v.size(); c++) f << valueToString(r->v[c]) << "\n";
                }
            }
        }
    }

    void loadFromFile() {
        ifstream f(dbPath.c_str());
        if (!f) return;                       // first run: no file yet
        string line;
        int tableCount = 0, rowCount = 0;

        while (getline(f, line)) {
            if (line.substr(0, 6) != "TABLE ") continue;
            Table* t = new Table();
            t->name = line.substr(6);

            getline(f, line);
            int ncols = atoi(line.substr(8).c_str());           // "COLUMNS n"
            for (int c = 0; c < ncols; c++) {
                getline(f, line);
                size_t sp = line.find_last_of(' ');
                t->cols.push_back(line.substr(0, sp));
                t->types.push_back(atoi(line.substr(sp + 1).c_str()));
                t->idx.push_back(NULL);
            }

            getline(f, line);
            int nidx = atoi(line.substr(8).c_str());            // "INDEXES m"
            for (int k = 0; k < nidx; k++) {
                getline(f, line);
                int c = atoi(line.c_str());
                t->idx[c] = new AVLTree();
            }

            getline(f, line);
            int nrows = atoi(line.substr(5).c_str());           // "ROWS r"
            for (int r = 0; r < nrows; r++) {
                vector<Value> vals;
                for (int c = 0; c < ncols; c++) {
                    getline(f, line);
                    if (t->types[c] == TYPE_INT) vals.push_back(makeInt(atoi(line.c_str())));
                    else if (t->types[c] == TYPE_FLOAT) vals.push_back(makeFloat(atof(line.c_str())));
                    else vals.push_back(makeText(line));
                }
                insertRow(t, vals);
                rowCount++;
            }
            catalog->insert(t->name, t);
            tableCount++;
        }
        if (tableCount > 0)
            cout << "Loaded " << tableCount << " table(s), " << rowCount << " row(s) from " << dbPath << endl;
    }

    // ======================= benchmark =======================
    // random number from 0 to limit-1 (rand() is small on Windows, so we combine two calls)
    int randomNumber(int limit) {
        int a = rand() % 32768;
        int b = rand() % 32768;
        return (a * 32768 + b) % limit;
    }

    // run one SELECT 'reps' times and return the average time in milliseconds
    double timeQuery(Statement* st, int reps) {
        clock_t start = clock();
        for (int k = 0; k < reps; k++) doSelect(st);
        clock_t finish = clock();
        return ((double)(finish - start) * 1000.0 / CLOCKS_PER_SEC) / reps;
    }

    string padRight(string s, int width) {
        while ((int)s.size() < width) s = s + " ";
        return s;
    }
    string padLeft(string s, int width) {
        while ((int)s.size() < width) s = " " + s;
        return s;
    }

    void doBenchmark(int n) {
        string tableName = "bench_tmp";
        if (catalog->find(tableName) != NULL) doDrop(tableName);

        cout << "Building a table with " << n << " rows (AVL indexes on val and score)..." << endl;
        Table* t = new Table();
        t->name = tableName;
        t->cols.push_back("id");    t->types.push_back(TYPE_INT);
        t->cols.push_back("val");   t->types.push_back(TYPE_INT);
        t->cols.push_back("name");  t->types.push_back(TYPE_TEXT);
        t->cols.push_back("score"); t->types.push_back(TYPE_FLOAT);
        for (int c = 0; c < 4; c++) t->idx.push_back(NULL);
        t->idx[1] = new AVLTree();
        t->idx[3] = new AVLTree();
        catalog->insert(tableName, t);

        srand(42);
        int probe = 0;
        clock_t start = clock();
        for (int i = 0; i < n; i++) {
            int val = randomNumber(n);
            if (i == n / 2) probe = val;
            vector<Value> vals;
            vals.push_back(makeInt(i));
            vals.push_back(makeInt(val));
            vals.push_back(makeText("user" + intToString(i)));
            vals.push_back(makeFloat(randomNumber(100000) / 100.0));
            insertRow(t, vals);
        }
        double insertMs = (double)(clock() - start) * 1000.0 / CLOCKS_PER_SEC;
        cout << "Inserted " << n << " rows in " << doubleToString(insertMs, "%.0f")
             << " ms (hash index + 2 AVL indexes kept up to date)" << endl << endl;

        string labels[3];
        string queries[3];
        int fastReps[3];
        int slowReps[3];
        labels[0] = "Primary-key lookup (hash vs scan)";
        queries[0] = "SELECT * FROM bench_tmp WHERE id = " + intToString(n / 2);
        fastReps[0] = 100000; slowReps[0] = 20;
        labels[1] = "Range query on val (AVL vs scan)";
        queries[1] = "SELECT * FROM bench_tmp WHERE val >= " + intToString(probe) +
                     " AND val <= " + intToString(probe + 5);
        fastReps[1] = 100000; slowReps[1] = 20;
        labels[2] = "ORDER BY score DESC LIMIT 5 (heap top-k vs full sort)";
        queries[2] = "SELECT * FROM bench_tmp ORDER BY score DESC LIMIT 5";
        fastReps[2] = 20; slowReps[2] = 3;

        cout << padRight("Test", 56) << padLeft("Optimized", 14) << padLeft("Naive", 14)
             << padLeft("Speedup", 10) << "  Same result" << endl;
        cout << "----------------------------------------------------------------------------------------------------------" << endl;

        quiet = true;
        for (int k = 0; k < 3; k++) {
            Parser parser;
            Statement* st = parser.parse(queries[k]);

            optimized = true;
            double fast = timeQuery(st, fastReps[k]);
            int count1 = lastCount;
            optimized = false;
            double slow = timeQuery(st, slowReps[k]);
            int count2 = lastCount;
            delete st;

            string speed = "huge";
            if (fast > 0) speed = doubleToString(slow / fast, "%.0f") + "x";
            string same = "NO";
            if (count1 == count2) same = "yes";
            cout << padRight(labels[k], 56)
                 << padLeft(doubleToString(fast, "%.4f") + " ms", 14)
                 << padLeft(doubleToString(slow, "%.4f") + " ms", 14)
                 << padLeft(speed, 10) << "  " << same << endl;
        }
        optimized = true;
        quiet = false;
        doDrop(tableName);
    }

public:
    Database(string path) {
        catalog = new HashTable(101);
        groupCounter = 0;
        optimized = true;
        quiet = false;
        lastCount = 0;
        dbPath = path;
        loadFromFile();
    }

    ~Database() {
        for (int b = 0; b < catalog->getBucketCount(); b++) {
            for (HashNode* n = catalog->getBucket(b); n != NULL; n = n->next) {
                delete (Table*)n->value;
            }
        }
        delete catalog;
    }

    void save() {
        saveToFile();
        say("Saved to " + dbPath);
    }

    // run one command; returns false when the user wants to exit
    bool execute(Statement* st) {
        if (st->kind == ST_CREATE_TABLE) doCreateTable(st);
        else if (st->kind == ST_DROP_TABLE) doDrop(st->table);
        else if (st->kind == ST_INSERT) doInsert(st);
        else if (st->kind == ST_SELECT) doSelect(st);
        else if (st->kind == ST_UPDATE) doUpdate(st);
        else if (st->kind == ST_DELETE) doDelete(st);
        else if (st->kind == ST_CREATE_INDEX) doCreateIndex(st);
        else if (st->kind == ST_SHOW_TABLES) doShowTables();
        else if (st->kind == ST_DESCRIBE) doDescribe(st->table);
        else if (st->kind == ST_ROLLBACK) doRollback();
        else if (st->kind == ST_SAVE) save();
        else if (st->kind == ST_BENCHMARK) doBenchmark(st->benchN);
        else if (st->kind == ST_HELP) {
            cout << "Commands (end each with ;)" << endl;
            cout << "  CREATE TABLE t (id INT, name TEXT, gpa FLOAT);   first column = primary key" << endl;
            cout << "  INSERT INTO t VALUES (1, 'Ali', 3.4), (2, 'Sara', 3.9);" << endl;
            cout << "  SELECT * | col, col | COUNT(*) | SUM/AVG/MIN/MAX(col) FROM t" << endl;
            cout << "         [WHERE a > 1 AND (b = 'x' OR c <= 2.5)] [ORDER BY col [DESC]] [LIMIT n];" << endl;
            cout << "  UPDATE t SET gpa = 3.8 WHERE id = 1;     DELETE FROM t WHERE id = 2;" << endl;
            cout << "  CREATE INDEX ON t(gpa);                  EXPLAIN SELECT ...;" << endl;
            cout << "  ROLLBACK;  undo the last INSERT/UPDATE/DELETE      SAVE;  write data to disk" << endl;
            cout << "  SHOW TABLES;  DESCRIBE t;  DROP TABLE t;  BENCHMARK 100000;  EXIT" << endl;
        }
        else if (st->kind == ST_EXIT) return false;
        return true;
    }
};

#endif
