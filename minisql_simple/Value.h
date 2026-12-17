// ============================================================
// Value.h  -  one cell of a table (INT, FLOAT or TEXT)
// ============================================================
#ifndef VALUE_H
#define VALUE_H

#include <iostream>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cctype>
using namespace std;

// The three column types we support
const int TYPE_INT = 0;
const int TYPE_FLOAT = 1;
const int TYPE_TEXT = 2;

string typeName(int t) {
    if (t == TYPE_INT) return "INT";
    if (t == TYPE_FLOAT) return "FLOAT";
    return "TEXT";
}

// A Value stores ONE piece of data. Only the field that matches 'type' is used.
struct Value {
    int type;
    int i;        // used when type == TYPE_INT
    double f;     // used when type == TYPE_FLOAT
    string s;     // used when type == TYPE_TEXT

    Value() {
        type = TYPE_INT;
        i = 0;
        f = 0;
        s = "";
    }
};

Value makeInt(int x) {
    Value v;
    v.type = TYPE_INT;
    v.i = x;
    return v;
}

Value makeFloat(double x) {
    Value v;
    v.type = TYPE_FLOAT;
    v.f = x;
    return v;
}

Value makeText(string x) {
    Value v;
    v.type = TYPE_TEXT;
    v.s = x;
    return v;
}

// ----- small helper functions used everywhere -----

string intToString(int x) {
    char buffer[32];
    sprintf(buffer, "%d", x);
    return string(buffer);
}

string doubleToString(double x, const char* format) {
    char buffer[64];
    sprintf(buffer, format, x);
    return string(buffer);
}

string toLower(string s) {
    for (unsigned int k = 0; k < s.size(); k++) s[k] = tolower(s[k]);
    return s;
}

string toUpper(string s) {
    for (unsigned int k = 0; k < s.size(); k++) s[k] = toupper(s[k]);
    return s;
}

bool isNumber(const Value& v) {
    return v.type != TYPE_TEXT;
}

double numberOf(const Value& v) {
    if (v.type == TYPE_INT) return (double)v.i;
    return v.f;
}

// Convert a value to text for printing (and for hash keys)
string valueToString(const Value& v) {
    if (v.type == TYPE_INT) return intToString(v.i);
    if (v.type == TYPE_TEXT) return v.s;
    string r = doubleToString(v.f, "%.10g");
    if (r.find('.') == string::npos && r.find('e') == string::npos) r = r + ".0";
    return r;
}

// Compare two values: returns -1 if a<b, 0 if equal, 1 if a>b
int compareValues(const Value& a, const Value& b) {
    if (isNumber(a) && isNumber(b)) {
        double x = numberOf(a);
        double y = numberOf(b);
        if (x < y) return -1;
        if (x > y) return 1;
        return 0;
    }
    if (a.type == TYPE_TEXT && b.type == TYPE_TEXT) {
        if (a.s < b.s) return -1;
        if (a.s > b.s) return 1;
        return 0;
    }
    throw string("Cannot compare a number with text");
}

#endif
