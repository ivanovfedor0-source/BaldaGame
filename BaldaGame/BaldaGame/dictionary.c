#define _CRT_SECURE_NO_WARNINGS
#include "dictionary.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A scalar build of the same packed index is retained for comparison. */
#ifndef BALDA_DICTIONARY_SSE2
#if defined(_MSC_VER) && (defined(_M_X64) || \
    (defined(_M_IX86_FP) && _M_IX86_FP >= 2))
#define BALDA_DICTIONARY_SSE2 1
#else
#define BALDA_DICTIONARY_SSE2 0
#endif
#endif
#if BALDA_DICTIONARY_SSE2
#include <emmintrin.h>
#include <intrin.h>
#endif

/* Sparse children preserve every byte accepted by the original loader. */
typedef struct {
    DictionaryNodeId firstChild;
    DictionaryNodeId nextSibling;
    unsigned char letter;
    unsigned char isWord;
} TrieNode;

typedef struct {
    TrieNode* nodes;
    size_t count;
    size_t capacity;
    DictionaryNodeId* childOffsets;
    unsigned char* childLetters;
    DictionaryNodeId* childIds;
} Dictionary;

static Dictionary dictionary = { 0 };

static int reserveNodes(Dictionary* target, size_t required) {
    size_t maximum = SIZE_MAX / sizeof(TrieNode);
    if (maximum > UINT_MAX) maximum = UINT_MAX;
    if (required > maximum) return 0;
    if (required <= target->capacity) return 1;

    size_t capacity = target->capacity ? target->capacity : 256;
    while (capacity < required) {
        if (capacity > maximum / 2) {
            capacity = maximum;
            break;
        }
        capacity *= 2;
    }

    TrieNode* nodes = (TrieNode*)realloc(target->nodes, capacity * sizeof(TrieNode));
    if (nodes == NULL) return 0;
    target->nodes = nodes;
    target->capacity = capacity;
    return 1;
}

static DictionaryNodeId findChild(const Dictionary* source,
    DictionaryNodeId node, unsigned char letter) {
    DictionaryNodeId child = source->nodes[node].firstChild;
    while (child != 0) {
        if (source->nodes[child].letter == letter) return child;
        child = source->nodes[child].nextSibling;
    }
    return 0;
}

/* Builder links are retained so successful additive loads preserve node IDs. */
static int buildChildIndex(Dictionary* target) {
    if (target->count < 3 ||
        target->count > SIZE_MAX / sizeof(*target->childOffsets) - 1) return 0;
    size_t edges = target->count - 3;
    if (edges > SIZE_MAX / sizeof(*target->childIds)) return 0;
    target->childOffsets = (DictionaryNodeId*)malloc(
        (target->count + 1) * sizeof(*target->childOffsets));
    if (target->childOffsets == NULL) return 0;
    if (edges != 0) {
        target->childLetters = (unsigned char*)malloc(edges);
        if (target->childLetters == NULL) return 0;
        target->childIds = (DictionaryNodeId*)malloc(edges * sizeof(*target->childIds));
        if (target->childIds == NULL) return 0;
    }
    size_t at = 0;
    for (size_t node = 0; node < target->count; node++) {
        target->childOffsets[node] = (DictionaryNodeId)at;
        DictionaryNodeId child = target->nodes[node].firstChild;
        while (child != 0) {
            if (child >= target->count || at >= edges) return 0;
            target->childLetters[at] = target->nodes[child].letter;
            target->childIds[at++] = child;
            child = target->nodes[child].nextSibling;
        }
    }
    target->childOffsets[target->count] = (DictionaryNodeId)at;
    return at == edges;
}

static void releaseDictionary(Dictionary* target) {
    free(target->childOffsets);
    free(target->childLetters);
    free(target->childIds);
    free(target->nodes);
}

static DictionaryNodeId findPublishedChild(const Dictionary* source,
    DictionaryNodeId node, unsigned char letter) {
    DictionaryNodeId at = source->childOffsets[node];
    DictionaryNodeId end = source->childOffsets[node + 1];
#if BALDA_DICTIONARY_SSE2
    /* Load only complete blocks belonging to this node. No padding is read. */
    if (end - at >= 16) {
        __m128i needle = _mm_set1_epi8((char)letter);
        do {
            __m128i letters = _mm_loadu_si128(
                (const __m128i*)(source->childLetters + at));
            unsigned int matches = (unsigned int)_mm_movemask_epi8(
                _mm_cmpeq_epi8(letters, needle));
            if (matches != 0) {
                unsigned long lane;
                _BitScanForward(&lane, matches);
                return source->childIds[at + lane];
            }
            at += 16;
        } while (end - at >= 16);
    }
#endif
    /* Leaves, small child lists and an incomplete final block use scalar code. */
    for (; at < end; at++) {
        if (source->childLetters[at] == letter) return source->childIds[at];
    }
    return 0;
}

static int insertWord(Dictionary* target, const char* word, size_t length, int reversed) {
    DictionaryNodeId node = reversed ? 2 : 1;
    for (size_t i = 0; i < length; i++) {
        size_t position = reversed ? length - 1 - i : i;
        unsigned char letter = (unsigned char)word[position];
        DictionaryNodeId child = findChild(target, node, letter);
        if (child == 0) {
            if (!reserveNodes(target, target->count + 1)) return 0;
            child = (DictionaryNodeId)target->count;
            target->count++;
            memset(&target->nodes[child], 0, sizeof(target->nodes[child]));
            target->nodes[child].letter = letter;
            target->nodes[child].nextSibling = target->nodes[node].firstChild;
            target->nodes[node].firstChild = child;
        }
        node = child;
    }
    target->nodes[node].isWord = 1;
    return 1;
}

void loadDictionary(const char* filename) {
    FILE* file = fopen(filename, "r");
    if (file == NULL) {
        printf("Warning: Cannot open dictionary file %s\n", filename);
        return;
    }

    /* Build a new snapshot so a failed reload leaves the old dictionary usable. */
    Dictionary loaded = { 0 };
    size_t initialCount = dictionary.count ? dictionary.count : 3;
    if (!reserveNodes(&loaded, initialCount)) {
        printf("Warning: Cannot allocate dictionary\n");
        fclose(file);
        return;
    }
    loaded.count = initialCount;
    if (dictionary.count != 0) {
        memcpy(loaded.nodes, dictionary.nodes, dictionary.count * sizeof(TrieNode));
    }
    else {
        /* Node 0 is the missing-prefix sentinel; nodes 1 and 2 are roots. */
        memset(loaded.nodes, 0, initialCount * sizeof(TrieNode));
    }

    char word[100];
    size_t count = 0;
    int success = 1;
    while (fgets(word, sizeof(word), file) != NULL) {
        size_t length = strcspn(word, "\n");
        if (word[length] == '\0' && !feof(file)) {
            int next = fgetc(file);
            if (next != '\n' && next != EOF) {
                while (next != '\n' && next != EOF) next = fgetc(file);
                continue;
            }
        }
        word[length] = '\0';
        if (length > 0 && word[length - 1] == '\r') word[--length] = '\0';
        if (length < DICTIONARY_MIN_WORD_LENGTH || length > DICTIONARY_MAX_WORD_LENGTH) {
            continue;
        }
        if (!insertWord(&loaded, word, length, 0) ||
            !insertWord(&loaded, word, length, 1)) {
            success = 0;
            break;
        }
        count++;
    }
    if (ferror(file)) success = 0;
    if (fclose(file) != 0) success = 0;
    if (success && !buildChildIndex(&loaded)) success = 0;
    if (!success) {
        releaseDictionary(&loaded);
        printf("Warning: Dictionary loading failed for %s\n", filename);
        return;
    }

    releaseDictionary(&dictionary);
    dictionary = loaded;
    printf("Dictionary loaded: %zu words\n", count);
}

DictionaryNodeId dictionaryRoot(int reversed) {
    if (dictionary.count == 0) return 0;
    return reversed ? 2 : 1;
}

DictionaryNodeId dictionaryNext(DictionaryNodeId node, unsigned char letter) {
    if (node == 0 || node >= dictionary.count) return 0;
    return findPublishedChild(&dictionary, node, letter);
}

int dictionaryIsWord(DictionaryNodeId node) {
    return node != 0 && node < dictionary.count && dictionary.nodes[node].isWord;
}

int isWordInDictionary(const char* word) {
    if (word == NULL) return 0;
    DictionaryNodeId node = dictionaryRoot(0);
    for (size_t i = 0; word[i] != '\0'; i++) {
        node = dictionaryNext(node, (unsigned char)word[i]);
        if (node == 0) return 0;
    }
    return dictionaryIsWord(node);
}

void freeDictionary(void) {
    releaseDictionary(&dictionary);
    memset(&dictionary, 0, sizeof(dictionary));
}