// ============================================================
// HashTable.h  -  DATA STRUCTURE 4: HASH TABLE (chaining)
// Maps a text key to a pointer.
//   - table catalog : table name   -> Table*
//   - primary key   : key as text  -> Row*
// 'void*' means "pointer to anything"; we cast it back when we use it.
// ============================================================
#ifndef HASHTABLE_H
#define HASHTABLE_H

#include <string>
#include <cstddef>
using namespace std;

struct HashNode {
    string key;
    void* value;
    HashNode* next;    // next node in the same bucket (collision chain)
};

class HashTable {
private:
    HashNode** buckets;    // array of linked lists
    int bucketCount;

    // turn a key into a bucket number
    int hashFunction(const string& key) {
        unsigned int h = 5381;
        for (unsigned int k = 0; k < key.size(); k++) {
            h = h * 33 + (unsigned char)key[k];
        }
        return (int)(h % (unsigned int)bucketCount);
    }

public:
    HashTable(int numBuckets) {
        bucketCount = numBuckets;
        buckets = new HashNode*[bucketCount];
        for (int k = 0; k < bucketCount; k++) buckets[k] = NULL;
    }

    ~HashTable() {
        for (int k = 0; k < bucketCount; k++) {
            HashNode* cur = buckets[k];
            while (cur != NULL) {
                HashNode* nextNode = cur->next;
                delete cur;
                cur = nextNode;
            }
        }
        delete[] buckets;
    }

    // add a key (or replace its value if it already exists) - O(1) average
    void insert(const string& key, void* value) {
        int b = hashFunction(key);
        for (HashNode* cur = buckets[b]; cur != NULL; cur = cur->next) {
            if (cur->key == key) {
                cur->value = value;
                return;
            }
        }
        HashNode* n = new HashNode;
        n->key = key;
        n->value = value;
        n->next = buckets[b];
        buckets[b] = n;
    }

    // returns the stored pointer, or NULL if the key is not there - O(1) average
    void* find(const string& key) {
        int b = hashFunction(key);
        for (HashNode* cur = buckets[b]; cur != NULL; cur = cur->next) {
            if (cur->key == key) return cur->value;
        }
        return NULL;
    }

    // delete a key - O(1) average
    void remove(const string& key) {
        int b = hashFunction(key);
        HashNode* previous = NULL;
        HashNode* cur = buckets[b];
        while (cur != NULL) {
            if (cur->key == key) {
                if (previous != NULL) previous->next = cur->next;
                else buckets[b] = cur->next;
                delete cur;
                return;
            }
            previous = cur;
            cur = cur->next;
        }
    }

    // used to loop over every entry (for SHOW TABLES and saving)
    int getBucketCount() { return bucketCount; }
    HashNode* getBucket(int b) { return buckets[b]; }
};

#endif
