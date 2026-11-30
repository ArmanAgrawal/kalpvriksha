#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUFFER_LIMIT 1024
#define CMD_LIMIT 32

typedef struct ListNode {
    int itemKey;
    char *payload;
    struct ListNode *prevNode;
    struct ListNode *nextNode;
} ListNode;

typedef struct MapBucketNode {
    int itemKey;
    ListNode *targetNode;
    struct MapBucketNode *chainNext;
} MapBucketNode;

typedef struct {
    MapBucketNode **slots;
    int slotCount;
} KeyIndexMap;

int computeSlotIndex(int itemKey, int slotCount) {
    unsigned int rawKey = (unsigned int)itemKey;
    rawKey = rawKey * 2654435761U;
    return (int)(rawKey % (unsigned int)slotCount);
}

int setupIndexMap(KeyIndexMap *indexMap, int slotCount) {
    indexMap->slotCount = slotCount;
    indexMap->slots = (MapBucketNode **)calloc(slotCount, sizeof(MapBucketNode *));
    return indexMap->slots != NULL;
}

void upsertMapEntry(KeyIndexMap *indexMap, int itemKey, ListNode *targetNode) {
    int slotIdx = computeSlotIndex(itemKey, indexMap->slotCount);
    MapBucketNode *walker = indexMap->slots[slotIdx];

    while (walker != NULL) {
        if (walker->itemKey == itemKey) {
            walker->targetNode = targetNode;
            return;
        }
        walker = walker->chainNext;
    }

    MapBucketNode *freshEntry = (MapBucketNode *)malloc(sizeof(MapBucketNode));
    if (!freshEntry) return;
    freshEntry->itemKey = itemKey;
    freshEntry->targetNode = targetNode;
    freshEntry->chainNext = indexMap->slots[slotIdx];
    indexMap->slots[slotIdx] = freshEntry;
}

ListNode* findMapEntry(KeyIndexMap *indexMap, int itemKey) {
    int slotIdx = computeSlotIndex(itemKey, indexMap->slotCount);
    MapBucketNode *walker = indexMap->slots[slotIdx];

    while (walker != NULL) {
        if (walker->itemKey == itemKey) {
            return walker->targetNode;
        }
        walker = walker->chainNext;
    }
    return NULL;
}

void eraseMapEntry(KeyIndexMap *indexMap, int itemKey) {
    int slotIdx = computeSlotIndex(itemKey, indexMap->slotCount);
    MapBucketNode *walker = indexMap->slots[slotIdx];
    MapBucketNode *priorEntry = NULL;

    while (walker != NULL) {
        if (walker->itemKey == itemKey) {
            if (priorEntry == NULL) {
                indexMap->slots[slotIdx] = walker->chainNext;
            } else {
                priorEntry->chainNext = walker->chainNext;
            }
            free(walker);
            return;
        }
        priorEntry = walker;
        walker = walker->chainNext;
    }
}

typedef struct {
    int maxCapacity;
    int activeCount;
    ListNode *frontMost;
    ListNode *rearLeast;
    KeyIndexMap lookupTable;
} LRUCache;

static char* cloneText(const char *sourceText) {
    char *allocatedText = (char *)malloc(strlen(sourceText) + 1);
    if (allocatedText != NULL) {
        strcpy(allocatedText, sourceText);
    }
    return allocatedText;
}

void unlinkListNode(LRUCache *cacheInstance, ListNode *nodePtr) {
    if (nodePtr->prevNode != NULL) nodePtr->prevNode->nextNode = nodePtr->nextNode;
    else cacheInstance->frontMost = nodePtr->nextNode;

    if (nodePtr->nextNode != NULL) nodePtr->nextNode->prevNode = nodePtr->prevNode;
    else cacheInstance->rearLeast = nodePtr->prevNode;

    nodePtr->prevNode = NULL;
    nodePtr->nextNode = NULL;
}

void pushToFront(LRUCache *cacheInstance, ListNode *nodePtr) {
    nodePtr->prevNode = NULL;
    nodePtr->nextNode = cacheInstance->frontMost;

    if (cacheInstance->frontMost != NULL) cacheInstance->frontMost->prevNode = nodePtr;
    cacheInstance->frontMost = nodePtr;

    if (cacheInstance->rearLeast == NULL) cacheInstance->rearLeast = nodePtr;
}

void promoteToMRU(LRUCache *cacheInstance, ListNode *nodePtr) {
    if (cacheInstance->frontMost == nodePtr) return;
    unlinkListNode(cacheInstance, nodePtr);
    pushToFront(cacheInstance, nodePtr);
}

LRUCache* createCache(int capacity) {
    if (capacity <= 0) return NULL;

    LRUCache *cacheInstance = (LRUCache *)malloc(sizeof(LRUCache));
    if (!cacheInstance) return NULL;

    cacheInstance->maxCapacity = capacity;
    cacheInstance->activeCount = 0;
    cacheInstance->frontMost = NULL;
    cacheInstance->rearLeast = NULL;

    if (!setupIndexMap(&cacheInstance->lookupTable, capacity * 2 + 1)) {
        free(cacheInstance);
        return NULL;
    }

    return cacheInstance;
}

const char* get(LRUCache *cacheInstance, int key) {
    if (!cacheInstance) return NULL;

    ListNode *matchedNode = findMapEntry(&cacheInstance->lookupTable, key);
    if (matchedNode == NULL) return NULL;

    promoteToMRU(cacheInstance, matchedNode);
    return matchedNode->payload;
}

void put(LRUCache *cacheInstance, int key, const char *value) {
    if (!cacheInstance) return;

    ListNode *foundNode = findMapEntry(&cacheInstance->lookupTable, key);

    if (foundNode != NULL) {
        char *updatedPayload = cloneText(value);
        if (!updatedPayload) return;
        free(foundNode->payload);
        foundNode->payload = updatedPayload;
        promoteToMRU(cacheInstance, foundNode);
        return;
    }

    if (cacheInstance->activeCount == cacheInstance->maxCapacity) {
        ListNode *oldestNode = cacheInstance->rearLeast;
        eraseMapEntry(&cacheInstance->lookupTable, oldestNode->itemKey);
        unlinkListNode(cacheInstance, oldestNode);
        free(oldestNode->payload);
        free(oldestNode);
        cacheInstance->activeCount--;
    }

    ListNode *createdNode = (ListNode *)malloc(sizeof(ListNode));
    if (!createdNode) return;

    createdNode->payload = cloneText(value);
    if (!createdNode->payload) {
        free(createdNode);
        return;
    }

    createdNode->itemKey = key;
    createdNode->prevNode = NULL;
    createdNode->nextNode = NULL;

    pushToFront(cacheInstance, createdNode);
    upsertMapEntry(&cacheInstance->lookupTable, key, createdNode);
    cacheInstance->activeCount++;
}

void destroyCache(LRUCache *cacheInstance) {
    if (!cacheInstance) return;

    ListNode *iterNode = cacheInstance->frontMost;
    while (iterNode != NULL) {
        ListNode *upcomingNode = iterNode->nextNode;
        free(iterNode->payload);
        free(iterNode);
        iterNode = upcomingNode;
    }

    for (int i = 0; i < cacheInstance->lookupTable.slotCount; i++) {
        MapBucketNode *bucketWalker = cacheInstance->lookupTable.slots[i];
        while (bucketWalker != NULL) {
            MapBucketNode *upcomingEntry = bucketWalker->chainNext;
            free(bucketWalker);
            bucketWalker = upcomingEntry;
        }
    }
    free(cacheInstance->lookupTable.slots);
    free(cacheInstance);
}

int main(void) {
    LRUCache *cacheInstance = NULL;
    char action[CMD_LIMIT];
    char inputBuffer[BUFFER_LIMIT];

    while (scanf("%31s", action) == 1) {
        if (strcmp(action, "exit") == 0) {
            break;
        } else if (strcmp(action, "createCache") == 0) {
            int requestedSize;
            if (scanf("%d", &requestedSize) == 1) {
                destroyCache(cacheInstance);
                cacheInstance = createCache(requestedSize);
            }
        } else if (strcmp(action, "put") == 0) {
            int inputKey;
            if (scanf("%d %1023s", &inputKey, inputBuffer) == 2 && cacheInstance != NULL) {
                put(cacheInstance, inputKey, inputBuffer);
            }
        } else if (strcmp(action, "get") == 0) {
            int inputKey;
            if (scanf("%d", &inputKey) == 1) {
                const char *fetchedValue = get(cacheInstance, inputKey);
                printf("%s\n", fetchedValue ? fetchedValue : "NULL");
            }
        }
    }

    destroyCache(cacheInstance);
    return 0;
}