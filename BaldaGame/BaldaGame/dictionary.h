#ifndef DICTIONARY_H
#define DICTIONARY_H

#define DICTIONARY_MIN_WORD_LENGTH 3
#define DICTIONARY_MAX_WORD_LENGTH 8

typedef unsigned int DictionaryNodeId;

void loadDictionary(const char* filename);
int isWordInDictionary(const char* word);
void freeDictionary(void);

DictionaryNodeId dictionaryRoot(int reversed);
DictionaryNodeId dictionaryNext(DictionaryNodeId node, unsigned char letter);
int dictionaryIsWord(DictionaryNodeId node);

#endif