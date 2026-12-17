// ============================================================
// Mini SQL Database Engine - main program (the interactive shell)
// Compile:  g++ main.cpp -o minisql
// ============================================================
#include <iostream>
#include <string>
#include <ctime>
#include "Database.h"
using namespace std;

// remove spaces from both ends of a string
string trim(string s) {
    unsigned int a = 0;
    while (a < s.size() && isspace(s[a])) a++;
    unsigned int b = s.size();
    while (b > a && isspace(s[b - 1])) b--;
    return s.substr(a, b - a);
}

int main(int argc, char* argv[]) {
    cout << "Mini SQL Database Engine (C++)  -  type HELP for commands" << endl;

    string path = "data/minisql.db";
    if (argc > 1) path = argv[1];
    Database db(path);

    string buffer = "";    // collects lines until we see a ';'
    string line;

    while (true) {
        if (buffer == "") cout << "minisql> ";
        else cout << "      -> ";

        if (!getline(cin, line)) break;           // end of input

        if (buffer == "") buffer = trim(line);
        else buffer = buffer + " " + trim(line);

        string text = trim(buffer);
        if (text == "") {
            buffer = "";
            continue;
        }

        // a command is complete when it ends with ';' (or is a one-word command)
        string up = toUpper(text);
        bool ready = (text[text.size() - 1] == ';') ||
                     up == "EXIT" || up == "QUIT" || up == "HELP" || up == "ROLLBACK" || up == "SAVE";
        if (!ready) continue;
        buffer = "";

        try {
            Parser parser;
            Statement* st = parser.parse(text);

            clock_t start = clock();
            bool keepGoing = db.execute(st);
            double ms = (double)(clock() - start) * 1000.0 / CLOCKS_PER_SEC;

            if (st->kind == ST_SELECT && !st->explain) cout << "Time: " << ms << " ms" << endl;
            delete st;
            if (!keepGoing) break;
        }
        catch (string message) {
            cout << "Error: " << message << endl;
        }
    }

    try {
        db.save();
    }
    catch (string message) {
        cout << "Error: " << message << endl;
    }
    cout << "Bye." << endl;
    return 0;
}
