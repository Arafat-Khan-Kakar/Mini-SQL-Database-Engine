// ============================================================
// Tokenizer.h  -  cuts a SQL command into tokens and puts them in a QUEUE
// Example:  SELECT name FROM t WHERE gpa > 3.5
//   -> SELECT | name | FROM | t | WHERE | gpa | > | 3.5 | END
// ============================================================
#ifndef TOKENIZER_H
#define TOKENIZER_H

#include <string>
#include <cctype>
#include "Queue.h"
#include "Value.h"
using namespace std;

void addToken(TokenQueue& q, int kind, string text) {
    Token t;
    t.kind = kind;
    t.text = text;
    if (kind == TOK_WORD) t.upper = toUpper(text);
    else t.upper = "";
    q.enqueue(t);
}

void tokenize(string sql, TokenQueue& q) {
    unsigned int i = 0;
    unsigned int n = sql.size();

    while (i < n) {
        char c = sql[i];

        if (isspace(c)) {                                   // skip spaces
            i++;
        }
        else if (isalpha(c) || c == '_') {                  // a word
            unsigned int j = i;
            while (j < n && (isalnum(sql[j]) || sql[j] == '_')) j++;
            addToken(q, TOK_WORD, sql.substr(i, j - i));
            i = j;
        }
        else if (isdigit(c) || (c == '-' && i + 1 < n && isdigit(sql[i + 1]))) {   // a number
            unsigned int j = i + 1;
            bool seenDot = false;
            while (j < n) {
                if (isdigit(sql[j])) {
                    j++;
                } else if (sql[j] == '.' && !seenDot && j + 1 < n && isdigit(sql[j + 1])) {
                    seenDot = true;
                    j++;
                } else {
                    break;
                }
            }
            addToken(q, TOK_NUMBER, sql.substr(i, j - i));
            i = j;
        }
        else if (c == '\'') {                               // 'text in quotes'
            string text = "";
            unsigned int j = i + 1;
            bool closed = false;
            while (j < n) {
                if (sql[j] == '\'') {
                    if (j + 1 < n && sql[j + 1] == '\'') {  // '' means one quote character
                        text = text + "'";
                        j = j + 2;
                    } else {
                        closed = true;
                        j++;
                        break;
                    }
                } else {
                    text = text + sql[j];
                    j++;
                }
            }
            if (!closed) throw string("Unterminated string literal (missing closing quote)");
            addToken(q, TOK_STRING, text);
            i = j;
        }
        else {                                              // symbols
            string two = sql.substr(i, 2);
            if (two == "<=" || two == ">=" || two == "!=" || two == "<>") {
                addToken(q, TOK_SYMBOL, two);
                i = i + 2;
            } else if (c == '(' || c == ')' || c == ',' || c == '*' || c == ';' ||
                       c == '=' || c == '<' || c == '>') {
                addToken(q, TOK_SYMBOL, string(1, c));
                i++;
            } else {
                throw string("Unexpected character '") + c + "'";
            }
        }
    }
    addToken(q, TOK_END, "");
}

#endif
