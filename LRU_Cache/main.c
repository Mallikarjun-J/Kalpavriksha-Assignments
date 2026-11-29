#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH_SIZE 2003
#define MAX_VAL_LEN 128
#define MAX_LINE_LEN 256

// Doubly linked list node for the queue
typedef struct Node
{
    int key;
    char value[MAX_VAL_LEN];
    struct Node *prev;
    struct Node *next;
} Node;

// Hash table entry for collision chaining
typedef struct HashEntry
{
    int key;
    Node *node;
    struct HashEntry *next;
} HashEntry;

// LRU Cache structure
typedef struct
{
    int capacity;
    int size;
    Node *head;
    Node *tail;
    HashEntry *buckets[HASH_SIZE];
} LRUCache;

// Hash function for integer keys
int getHashIndex(int key)
{
    int index = key % HASH_SIZE;
    if (index < 0)
    {
        index = index + HASH_SIZE;
    }
    return index;
}

// Look up node by key in the hash map
Node *hashGet(LRUCache *cache, int key)
{
    int index = getHashIndex(key);
    HashEntry *entry = cache->buckets[index];

    while (entry != NULL)
    {
        if (entry->key == key)
        {
            return entry->node;
        }
        entry = entry->next;
    }

    return NULL;
}

// Insert key-to-node mapping into the hash map
void hashPut(LRUCache *cache, int key, Node *node)
{
    int index = getHashIndex(key);
    HashEntry *entry = malloc(sizeof(HashEntry));

    entry->key = key;
    entry->node = node;
    entry->next = cache->buckets[index];
    cache->buckets[index] = entry;
}

// Remove key mapping from the hash map
void hashRemove(LRUCache *cache, int key)
{
    int index = getHashIndex(key);
    HashEntry *entry = cache->buckets[index];
    HashEntry *prev = NULL;

    while (entry != NULL)
    {
        if (entry->key == key)
        {
            if (prev != NULL)
            {
                prev->next = entry->next;
            }
            else
            {
                cache->buckets[index] = entry->next;
            }
            free(entry);
            return;
        }
        prev = entry;
        entry = entry->next;
    }
}

// Unlink a node from the doubly linked list
void removeNode(LRUCache *cache, Node *node)
{
    if (node->prev != NULL)
    {
        node->prev->next = node->next;
    }
    else
    {
        cache->head = node->next;
    }

    if (node->next != NULL)
    {
        node->next->prev = node->prev;
    }
    else
    {
        cache->tail = node->prev;
    }

    node->prev = NULL;
    node->next = NULL;
}

// Insert node at the head (MRU)
void addToHead(LRUCache *cache, Node *node)
{
    node->next = cache->head;
    node->prev = NULL;

    if (cache->head != NULL)
    {
        cache->head->prev = node;
    }

    cache->head = node;

    if (cache->tail == NULL)
    {
        cache->tail = node;
    }
}

// Move accessed node to the head (MRU)
void moveToHead(LRUCache *cache, Node *node)
{
    if (cache->head == node)
    {
        return;
    }

    removeNode(cache, node);
    addToHead(cache, node);
}

// Initialize cache with given capacity
LRUCache *createCache(int capacity)
{
    LRUCache *cache = malloc(sizeof(LRUCache));
    int i;

    cache->capacity = capacity;
    cache->size = 0;
    cache->head = NULL;
    cache->tail = NULL;

    for (i = 0; i < HASH_SIZE; i++)
    {
        cache->buckets[i] = NULL;
    }

    return cache;
}

// Retrieve value and update recency
char *get(LRUCache *cache, int key)
{
    Node *node = hashGet(cache, key);

    if (node == NULL)
    {
        return NULL;
    }

    moveToHead(cache, node);
    return node->value;
}

// Insert or update key-value pair
void put(LRUCache *cache, int key, const char *value)
{
    Node *existing = hashGet(cache, key);

    // If key exists, update value and move to MRU
    if (existing != NULL)
    {
        strncpy(existing->value, value, MAX_VAL_LEN - 1);
        existing->value[MAX_VAL_LEN - 1] = '\0';
        moveToHead(cache, existing);
        printf("Updated key %d to %s\n", key, value);
        return;
    }

    // Evict least recently used item if cache is full
    if (cache->size >= cache->capacity)
    {
        Node *lru = cache->tail;
        if (lru != NULL)
        {
            printf("Cache full: evicted key %d\n", lru->key);
            hashRemove(cache, lru->key);
            removeNode(cache, lru);
            free(lru);
            cache->size--;
        }
    }

    // Add new node at head and insert into hash map
    Node *newNode = malloc(sizeof(Node));
    newNode->key = key;
    strncpy(newNode->value, value, MAX_VAL_LEN - 1);
    newNode->value[MAX_VAL_LEN - 1] = '\0';
    newNode->prev = NULL;
    newNode->next = NULL;

    addToHead(cache, newNode);
    hashPut(cache, key, newNode);
    cache->size++;

    printf("Inserted key %d\n", key);
}

// Print cache items from MRU to LRU
void displayCache(LRUCache *cache)
{
    Node *curr;

    if (cache == NULL || cache->head == NULL)
    {
        printf("Cache is empty\n");
        return;
    }

    printf("Cache items (MRU to LRU):\n");
    curr = cache->head;

    while (curr != NULL)
    {
        printf("  [%d: %s]", curr->key, curr->value);
        if (curr->next != NULL)
        {
            printf(" -> ");
        }
        curr = curr->next;
    }
    printf("\n");
}

// Free all allocated memory
void freeCache(LRUCache *cache)
{
    int i;
    Node *curr;
    Node *next;

    if (cache == NULL)
    {
        return;
    }

    curr = cache->head;
    while (curr != NULL)
    {
        next = curr->next;
        free(curr);
        curr = next;
    }

    for (i = 0; i < HASH_SIZE; i++)
    {
        HashEntry *entry = cache->buckets[i];
        while (entry != NULL)
        {
            HashEntry *temp = entry->next;
            free(entry);
            entry = temp;
        }
    }

    free(cache);
}

int main()
{
    char line[MAX_LINE_LEN];
    char command[32];
    LRUCache *cache = NULL;

    // Read and process commands from stdin
    while (fgets(line, sizeof(line), stdin) != NULL)
    {
        if (sscanf(line, "%s", command) != 1)
        {
            continue;
        }

        if (strcmp(command, "createCache") == 0 || strcmp(command, "createcache") == 0)
        {
            int capacity = 0;
            if (sscanf(line, "%*s %d", &capacity) == 1 && capacity > 0)
            {
                if (cache != NULL)
                {
                    freeCache(cache);
                }
                cache = createCache(capacity);
                printf("Cache initialized with capacity %d\n", capacity);
            }
            else
            {
                printf("Invalid capacity. Enter a positive number.\n");
            }
        }
        else if (strcmp(command, "put") == 0)
        {
            int key = 0;
            char value[MAX_VAL_LEN];
            if (cache == NULL)
            {
                printf("Cache not initialized yet. Run createCache first.\n");
            }
            else if (sscanf(line, "%*s %d %s", &key, value) == 2)
            {
                put(cache, key, value);
            }
            else
            {
                printf("Usage: put <key> <value>\n");
            }
        }
        else if (strcmp(command, "get") == 0)
        {
            int key = 0;
            if (cache == NULL)
            {
                printf("Cache not initialized yet. Run createCache first.\n");
            }
            else if (sscanf(line, "%*s %d", &key) == 1)
            {
                char *res = get(cache, key);
                if (res != NULL)
                {
                    printf("%s\n", res);
                }
                else
                {
                    printf("NULL\n");
                }
            }
            else
            {
                printf("Usage: get <key>\n");
            }
        }
        else if (strcmp(command, "display") == 0)
        {
            displayCache(cache);
        }
        else if (strcmp(command, "exit") == 0)
        {
            break;
        }
        else
        {
            printf("Unknown command: %s\n", command);
        }
    }

    if (cache != NULL)
    {
        freeCache(cache);
    }

    return 0;
}