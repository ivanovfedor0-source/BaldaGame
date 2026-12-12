/* Test-only allocation failures and a linked-list oracle for every transition. */
#include <stdlib.h>
static long allocationCountdown = -1;
static int failAllocation(void) {
    if (allocationCountdown < 0) return 0;
    return allocationCountdown-- == 0;
}
static void* dictionaryTestMalloc(size_t size) {
    return failAllocation() ? NULL : malloc(size);
}
static void* dictionaryTestRealloc(void* ptr, size_t size) {
    return failAllocation() ? NULL : realloc(ptr, size);
}
#define malloc dictionaryTestMalloc
#define realloc dictionaryTestRealloc
#define dictionaryNext dictionaryNextImplementation
#include "../BaldaGame/BaldaGame/dictionary.c"
#undef dictionaryNext
#undef malloc
#undef realloc

extern void checkLiveStateDuringSearch(void);
DictionaryNodeId dictionaryNext(DictionaryNodeId node, unsigned char letter) {
    checkLiveStateDuringSearch();
    return dictionaryNextImplementation(node, letter);
}
void failDictionaryAllocationAfter(long countdown) {allocationCountdown = countdown;}

unsigned long long verifyAllDictionaryTransitions(void) {
    unsigned long long comparisons = 0;
    for (size_t node = 0; node < dictionary.count; node++) {
        for (unsigned int letter = 0; letter < 256; letter++) {
            DictionaryNodeId expected = node == 0 ? 0 :
                findChild(&dictionary, (DictionaryNodeId)node, (unsigned char)letter);
            if (dictionaryNext((DictionaryNodeId)node,(unsigned char)letter) != expected)
                return 0;
            comparisons++;
        }
    }
    return comparisons;
}
