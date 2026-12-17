// ============================================================
// Queue.h  -  DATA STRUCTURE 1: QUEUE (linked list, FIFO)
// Used to hold the tokens (words) of a SQL command.
// ============================================================
#ifndef QUEUE_H
#define QUEUE_H

#include <string>
#include <cstddef>
using namespace std;

// kinds of tokens
const int TOK_WORD = 0;     // CREATE, students, name ...
const int TOK_NUMBER = 1;   // 3.5, 42
const int TOK_STRING = 2;   // 'Ali'
const int TOK_SYMBOL = 3;   // ( ) , * = < > ...
const int TOK_END = 4;      // marks the end of the command

struct Token {
    int kind;
    string text;     // the token as typed
    string upper;    // UPPERCASE copy (used to recognise keywords)
};

struct QueueNode {
    Token data;
    QueueNode* next;
};

class TokenQueue {
private:
    QueueNode* front;
    QueueNode* rear;

public:
    TokenQueue() {
        front = NULL;
        rear = NULL;
    }

    ~TokenQueue() {
        while (front != NULL) dequeue();
    }

    // add at the rear - O(1)
    void enqueue(Token t) {
        QueueNode* n = new QueueNode;
        n->data = t;
        n->next = NULL;
        if (rear == NULL) {
            front = n;
            rear = n;
        } else {
            rear->next = n;
            rear = n;
        }
    }

    // look at the front token without removing it - O(1)
    Token peek() {
        return front->data;
    }

    // remove the front token - O(1)
    void dequeue() {
        if (front == NULL) return;
        QueueNode* old = front;
        front = front->next;
        if (front == NULL) rear = NULL;
        delete old;
    }

    bool isEmpty() {
        return front == NULL;
    }
};

#endif
