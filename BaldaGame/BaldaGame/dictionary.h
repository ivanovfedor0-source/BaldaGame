#ifndef DICTIONARY_H
#define DICTIONARY_H

#define DICTIONARY_MIN_WORD_LENGTH 3
#define DICTIONARY_MAX_WORD_LENGTH 8

/* Zero is an absent prefix. IDs stay valid until the dictionary is freed. */
typedef unsigned int DictionaryNodeId;

void loadDictionary(const char* filename);
int isWordInDictionary(const char* word);
void freeDictionary(void);

/* Pass 0 for ordinary words and 1 for reversed words. */
DictionaryNodeId dictionaryRoot(int reversed);
DictionaryNodeId dictionaryNext(DictionaryNodeId node, unsigned char letter);
int dictionaryIsWord(DictionaryNodeId node);

#endif