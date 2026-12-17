// ============================================================
// Parser.h  -  checks the grammar and builds a Statement object
// WHERE conditions are converted to an EXPRESSION TREE using two STACKS
// (the "shunting-yard" method).
// ============================================================
#ifndef PARSER_H
#define PARSER_H

#include <string>
#include <vector>
#include "Queue.h"
#include "Stack.h"
#include "Tokenizer.h"
#include "Value.h"
using namespace std;

// ---------------- expression tree for WHERE ----------------
const int EXPR_AND = 0;
const int EXPR_OR = 1;
const int EXPR_CMP = 2;      // a comparison such as  gpa > 3.5

const int OP_EQ = 0;   // =
const int OP_NE = 1;   // != or <>
const int OP_LT = 2;   // <
const int OP_LE = 3;   // <=
const int OP_GT = 4;   // >
const int OP_GE = 5;   // >=

struct Expr {
    int kind;          // EXPR_AND, EXPR_OR or EXPR_CMP
    int op;            // used when kind == EXPR_CMP
    Expr* left;        // used for AND / OR
    Expr* right;
    string col;        // column name (EXPR_CMP)
    Value lit;         // the value we compare with (EXPR_CMP)
    int colIndex;      // column number, filled in later by the executor

    Expr() {
        kind = EXPR_CMP;
        op = OP_EQ;
        left = NULL;
        right = NULL;
        colIndex = -1;
    }
    ~Expr() {
        delete left;
        delete right;
    }
};

// ---------------- the parsed command ----------------
const int ST_NONE = 0;
const int ST_CREATE_TABLE = 1;
const int ST_DROP_TABLE = 2;
const int ST_INSERT = 3;
const int ST_SELECT = 4;
const int ST_UPDATE = 5;
const int ST_DELETE = 6;
const int ST_CREATE_INDEX = 7;
const int ST_SHOW_TABLES = 8;
const int ST_DESCRIBE = 9;
const int ST_ROLLBACK = 10;
const int ST_SAVE = 11;
const int ST_BENCHMARK = 12;
const int ST_HELP = 13;
const int ST_EXIT = 14;

struct Assign {            // one "column = value" part of UPDATE ... SET
    string col;
    Value val;
};

struct Statement {
    int kind;
    bool explain;                      // EXPLAIN SELECT ...
    string table;
    vector<string> colNames;           // CREATE TABLE
    vector<int> colTypes;
    vector< vector<Value> > rows;      // INSERT (one or more rows)
    vector<string> selCols;            // SELECT col1, col2
    bool star;                         // SELECT *
    string agg;                        // COUNT / SUM / AVG / MIN / MAX (or empty)
    string aggCol;
    Expr* where;                       // WHERE tree (or NULL)
    bool hasOrder;
    string orderCol;
    bool desc;
    int limit;                         // -1 means no LIMIT
    vector<Assign> sets;               // UPDATE
    string indexCol;                   // CREATE INDEX
    int benchN;                        // BENCHMARK

    Statement() {
        kind = ST_NONE;
        explain = false;
        star = false;
        where = NULL;
        hasOrder = false;
        desc = false;
        limit = -1;
        benchN = 100000;
    }
    ~Statement() {
        delete where;
    }
};

// ---------------- the parser ----------------
class Parser {
private:
    TokenQueue q;      // the QUEUE of tokens

    Token peek() { return q.peek(); }

    Token next() {
        Token t = q.peek();
        if (t.kind != TOK_END) q.dequeue();    // the END token always stays
        return t;
    }

    string describe(Token t) {
        if (t.kind == TOK_END) return "end of query";
        return "'" + t.text + "'";
    }

    bool isWord(string w) {
        Token t = peek();
        return t.kind == TOK_WORD && t.upper == w;
    }

    bool acceptWord(string w) {
        if (isWord(w)) {
            next();
            return true;
        }
        return false;
    }

    void expectWord(string w) {
        if (!acceptWord(w)) throw "Expected " + w + " but found " + describe(peek());
    }

    bool isSymbol(string s) {
        Token t = peek();
        return t.kind == TOK_SYMBOL && t.text == s;
    }

    bool acceptSymbol(string s) {
        if (isSymbol(s)) {
            next();
            return true;
        }
        return false;
    }

    void expectSymbol(string s) {
        if (!acceptSymbol(s)) throw "Expected '" + s + "' but found " + describe(peek());
    }

    // read a table or column name (stored in lowercase)
    string readName(string what) {
        Token t = peek();
        if (t.kind != TOK_WORD) throw "Expected " + what + " but found " + describe(t);
        next();
        return toLower(t.text);
    }

    // read a number or 'text'
    Value readValue() {
        Token t = next();
        if (t.kind == TOK_NUMBER) {
            if (t.text.find('.') != string::npos) return makeFloat(atof(t.text.c_str()));
            if (t.text.size() > 9) throw string("Number too large: ") + t.text;
            return makeInt(atoi(t.text.c_str()));
        }
        if (t.kind == TOK_STRING) return makeText(t.text);
        throw "Expected a value (number or 'text') but found " + describe(t);
    }

    int readType() {
        Token t = next();
        if (t.kind != TOK_WORD) throw string("Expected a column type");
        if (t.upper == "INT" || t.upper == "INTEGER") return TYPE_INT;
        if (t.upper == "FLOAT" || t.upper == "DOUBLE" || t.upper == "REAL") return TYPE_FLOAT;
        if (t.upper == "TEXT" || t.upper == "STRING") return TYPE_TEXT;
        if (t.upper == "VARCHAR") {
            if (acceptSymbol("(")) {
                next();
                expectSymbol(")");
            }
            return TYPE_TEXT;
        }
        throw "Unknown type '" + t.text + "' (use INT, FLOAT or TEXT)";
    }

    // ---------- WHERE  (shunting-yard with two stacks) ----------
    int precedence(char op) {
        if (op == 'A') return 2;     // AND binds tighter
        return 1;                    // OR
    }

    // take one operator and two operands, build one tree node
    void applyOperator(ExprStack& operands, CharStack& operators) {
        char op = operators.pop();
        if (operands.size() < 2) throw string("Malformed WHERE condition");
        Expr* r = operands.pop();
        Expr* l = operands.pop();
        Expr* e = new Expr();
        if (op == 'A') e->kind = EXPR_AND;
        else e->kind = EXPR_OR;
        e->left = l;
        e->right = r;
        operands.push(e);
    }

    Expr* parseWhere() {
        ExprStack operands;      // stack 1: finished sub-trees
        CharStack operators;     // stack 2: 'A' (AND), 'O' (OR), '('
        bool wantOperand = true;

        while (true) {
            Token t = peek();

            if (wantOperand) {
                if (t.kind == TOK_SYMBOL && t.text == "(") {
                    operators.push('(');
                    next();
                }
                else if (t.kind == TOK_WORD) {
                    // a comparison:  column  operator  value
                    Expr* e = new Expr();
                    e->col = toLower(next().text);
                    Token o = next();
                    if (o.kind != TOK_SYMBOL)
                        throw "Expected a comparison operator after '" + e->col + "'";
                    if (o.text == "=") e->op = OP_EQ;
                    else if (o.text == "!=" || o.text == "<>") e->op = OP_NE;
                    else if (o.text == "<") e->op = OP_LT;
                    else if (o.text == "<=") e->op = OP_LE;
                    else if (o.text == ">") e->op = OP_GT;
                    else if (o.text == ">=") e->op = OP_GE;
                    else throw "Invalid comparison operator '" + o.text + "'";
                    e->lit = readValue();
                    operands.push(e);
                    wantOperand = false;
                }
                else {
                    throw "Expected a condition but found " + describe(t);
                }
            }
            else {
                if (t.kind == TOK_SYMBOL && t.text == ")") {
                    next();
                    while (!operators.isEmpty() && operators.top() != '(') applyOperator(operands, operators);
                    if (operators.isEmpty()) throw string("Unbalanced ')' in WHERE");
                    operators.pop();                       // remove the '('
                }
                else if (t.kind == TOK_WORD && (t.upper == "AND" || t.upper == "OR")) {
                    char current;
                    if (t.upper == "AND") current = 'A';
                    else current = 'O';
                    next();
                    while (!operators.isEmpty() && operators.top() != '(' &&
                           precedence(operators.top()) >= precedence(current)) {
                        applyOperator(operands, operators);
                    }
                    operators.push(current);
                    wantOperand = true;
                }
                else {
                    break;      // WHERE part is finished (ORDER, LIMIT, ; or end)
                }
            }
        }

        if (wantOperand) throw string("Incomplete WHERE condition");
        while (!operators.isEmpty()) {
            if (operators.top() == '(') throw string("Unbalanced '(' in WHERE");
            applyOperator(operands, operators);
        }
        if (operands.size() != 1) throw string("Malformed WHERE condition");
        return operands.pop();
    }

    // ---------- one function per command ----------
    void parseCreate(Statement* st) {
        if (acceptWord("TABLE")) {
            st->kind = ST_CREATE_TABLE;
            st->table = readName("table name");
            expectSymbol("(");
            do {
                st->colNames.push_back(readName("column name"));
                st->colTypes.push_back(readType());
            } while (acceptSymbol(","));
            expectSymbol(")");
        }
        else if (acceptWord("INDEX")) {
            st->kind = ST_CREATE_INDEX;
            expectWord("ON");
            st->table = readName("table name");
            expectSymbol("(");
            st->indexCol = readName("column name");
            expectSymbol(")");
        }
        else {
            throw string("Expected TABLE or INDEX after CREATE");
        }
    }

    void parseInsert(Statement* st) {
        st->kind = ST_INSERT;
        expectWord("INTO");
        st->table = readName("table name");
        expectWord("VALUES");
        do {
            expectSymbol("(");
            vector<Value> row;
            do {
                row.push_back(readValue());
            } while (acceptSymbol(","));
            expectSymbol(")");
            st->rows.push_back(row);
        } while (acceptSymbol(","));
    }

    void parseSelect(Statement* st) {
        st->kind = ST_SELECT;
        Token t = peek();
        if (acceptSymbol("*")) {
            st->star = true;
        }
        else if (t.kind == TOK_WORD && (t.upper == "COUNT" || t.upper == "SUM" || t.upper == "AVG" ||
                                        t.upper == "MIN" || t.upper == "MAX")) {
            st->agg = t.upper;
            next();
            expectSymbol("(");
            if (acceptSymbol("*")) st->aggCol = "*";
            else st->aggCol = readName("column name");
            expectSymbol(")");
        }
        else {
            do {
                st->selCols.push_back(readName("column name"));
            } while (acceptSymbol(","));
        }
        expectWord("FROM");
        st->table = readName("table name");
        if (acceptWord("WHERE")) st->where = parseWhere();
        if (acceptWord("ORDER")) {
            expectWord("BY");
            st->hasOrder = true;
            st->orderCol = readName("column name");
            if (acceptWord("DESC")) st->desc = true;
            else acceptWord("ASC");
        }
        if (acceptWord("LIMIT")) {
            Token n = next();
            if (n.kind != TOK_NUMBER || n.text.find('.') != string::npos || n.text[0] == '-')
                throw string("LIMIT needs a non-negative whole number");
            st->limit = atoi(n.text.c_str());
        }
    }

    void parseUpdate(Statement* st) {
        st->kind = ST_UPDATE;
        st->table = readName("table name");
        expectWord("SET");
        do {
            Assign a;
            a.col = readName("column name");
            expectSymbol("=");
            a.val = readValue();
            st->sets.push_back(a);
        } while (acceptSymbol(","));
        if (acceptWord("WHERE")) st->where = parseWhere();
    }

public:
    // Turns the text of a command into a Statement. The caller must delete it.
    Statement* parse(string sql) {
        tokenize(sql, q);
        Statement* st = new Statement();

        if (peek().kind == TOK_END) return st;          // empty command

        if (acceptWord("EXPLAIN")) {
            st->explain = true;
            if (!isWord("SELECT")) throw string("EXPLAIN works with SELECT queries");
        }

        Token t = peek();
        if (t.kind != TOK_WORD) throw "Expected a command but found " + describe(t);
        next();

        if (t.upper == "CREATE") parseCreate(st);
        else if (t.upper == "DROP") {
            expectWord("TABLE");
            st->kind = ST_DROP_TABLE;
            st->table = readName("table name");
        }
        else if (t.upper == "INSERT") parseInsert(st);
        else if (t.upper == "SELECT") parseSelect(st);
        else if (t.upper == "UPDATE") parseUpdate(st);
        else if (t.upper == "DELETE") {
            st->kind = ST_DELETE;
            expectWord("FROM");
            st->table = readName("table name");
            if (acceptWord("WHERE")) st->where = parseWhere();
        }
        else if (t.upper == "SHOW") {
            expectWord("TABLES");
            st->kind = ST_SHOW_TABLES;
        }
        else if (t.upper == "DESCRIBE") {
            st->kind = ST_DESCRIBE;
            st->table = readName("table name");
        }
        else if (t.upper == "ROLLBACK") st->kind = ST_ROLLBACK;
        else if (t.upper == "SAVE") st->kind = ST_SAVE;
        else if (t.upper == "HELP") st->kind = ST_HELP;
        else if (t.upper == "EXIT" || t.upper == "QUIT") st->kind = ST_EXIT;
        else if (t.upper == "BENCHMARK") {
            st->kind = ST_BENCHMARK;
            if (peek().kind == TOK_NUMBER) st->benchN = atoi(next().text.c_str());
            if (st->benchN < 1000) throw string("BENCHMARK needs at least 1000 rows");
        }
        else {
            throw "Unknown command '" + t.text + "'. Type HELP.";
        }

        acceptSymbol(";");
        if (peek().kind != TOK_END) throw "Unexpected " + describe(peek()) + " at end of query";
        return st;
    }
};

#endif
