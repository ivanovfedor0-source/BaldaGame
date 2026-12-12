#define _CRT_SECURE_NO_WARNINGS
#include "game.h"
#include "board_masks.h"
#include "dictionary.h"
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <ctype.h>
#include <GLFW/glfw3.h>
#include "record.h"

#define MAX_QUEUE 5000

#if BOARD_SIZE * BOARD_SIZE > 32
#error "The visited mask supports at most 32 board cells."
#endif

struct Cell board[BOARD_SIZE][BOARD_SIZE];
int currentPlayer = 1;
int playerScore = 0;
int botScore = 0;
int selectedRow = -1;
int selectedCol = -1;
char currentInputLetter = '\0';

char playerName[20] = "Player";
int askingName = 0;
char nameInput[20] = "";
int nameInputLen = 0;

struct PlayerWords player1Words = { .count = 0 };
struct PlayerWords player2Words = { .count = 0 };

static char usedWords[1000][30];
static int usedWordsCount = 0;

typedef struct {
    int row;
    int col;
    char word[30];
    int len;
    DictionaryNodeId forwardNode;
    DictionaryNodeId reverseNode;
    uint32_t visitedMask;
} BFSState;

/* Call only for validated coordinates. Each path owns its mask value. */
static uint32_t cellBit(int row, int col) {
    return UINT32_C(1) << (row * BOARD_SIZE + col);
}

static const unsigned char rusKeyMap[] = {
    /* A */ 0xD4,  // Ô
    /* B */ 0xC8,  // È
    /* C */ 0xD1,  // Ñ
    /* D */ 0xC2,  // Â
    /* E */ 0xD3,  // Ó
    /* F */ 0xC0,  // À
    /* G */ 0xCF,  // Ï
    /* H */ 0xD0,  // Ð
    /* I */ 0xD8,  // Ø
    /* J */ 0xCE,  // Î
    /* K */ 0xCB,  // Ë
    /* L */ 0xC4,  // Ä
    /* M */ 0xDC,  // Ü
    /* N */ 0xD2,  // Ò
    /* O */ 0xD9,  // Ù
    /* P */ 0xC7,  // Ç
    /* Q */ 0xC9,  // É
    /* R */ 0xCA,  // Ê
    /* S */ 0xDB,  // Û
    /* T */ 0xC5,  // Å
    /* U */ 0xC3,  // Ã
    /* V */ 0xCC,  // Ì
    /* W */ 0xD6,  // Ö
    /* X */ 0xD7,  // ×
    /* Y */ 0xCD,  // Í
    /* Z */ 0xDF,  // ß
};

unsigned char getRussianLetter(int key) {
    switch (key) {
    case GLFW_KEY_COMMA:        return 0xC1;  // Á
    case GLFW_KEY_PERIOD:       return 0xDE;  // Þ
    case GLFW_KEY_SEMICOLON:    return 0xC6;  // Æ
    case GLFW_KEY_APOSTROPHE:   return 0xDD;  // Ý
    case GLFW_KEY_LEFT_BRACKET: return 0xD5;  // Õ
    case GLFW_KEY_RIGHT_BRACKET:return 0xDA;  // Ú
    case GLFW_KEY_GRAVE_ACCENT: return 0xA8;  // ¨
    }

    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
        return rusKeyMap[key - GLFW_KEY_A];
    }
    return 0;
}

void placeRussianLetter(int row, int col, unsigned char letter) {
    if (row >= 0 && row < BOARD_SIZE && col >= 0 && col < BOARD_SIZE) {
        if (board[row][col].letter == 0) {
            board[row][col].letter = letter;
            board[row][col].owner = currentPlayer;
        }
    }
}

int isWordUsed(const char* word) {
    for (int i = 0; i < usedWordsCount; i++) {
        if (strcmp(usedWords[i], word) == 0) return 1;
    }
    return 0;
}

void addUsedWord(const char* word) {
    if (usedWordsCount < 1000) {
        strcpy(usedWords[usedWordsCount], word);
        usedWordsCount++;
    }
}

void addPoints(int points, int player) {
    if (player == 1) {
        playerScore += points;
    }
    else {
        botScore += points;
    }
}

void addWordToPlayer(int player, const char* word, int points) {
    struct PlayerWords* pw;
    if (player == 1) {
        pw = &player1Words;
    }
    else {
        pw = &player2Words;
    }

    if (pw->count < MAX_PLAYER_WORDS) {
        strcpy(pw->words[pw->count], word);
        pw->scores[pw->count] = points;
        pw->count++;
    }
}

void clearPlayerWords() {
    player1Words.count = 0;
    player2Words.count = 0;
}

void reverseString(char* str) {
    int len = strlen(str);
    for (int i = 0; i < len / 2; i++) {
        char temp = str[i];
        str[i] = str[len - 1 - i];
        str[len - 1 - i] = temp;
    }
}
/* The simulated word is excluded without changing the actual history. */
static int isSearchWordAvailable(const char* word, const char* additionalUsedWord) {
    return !isWordUsed(word) &&
        (additionalUsedWord == NULL || strcmp(word, additionalUsedWord) != 0);
}

int findBestWordOnBoard(const struct Cell position[BOARD_SIZE][BOARD_SIZE],
    int row, int col, const char* additionalUsedWord, char* bestWord) {
    if (bestWord != NULL) bestWord[0] = '\0';
    if (position == NULL || row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE ||
        position[row][col].letter == 0) return 0;

    const uint32_t targetMask = cellBit(row, col);
    int bestPoints = 0;
    char foundWord[30] = "";

    BoardCellMask starts = boardOccupiedMask(position);
    while (starts != 0) {
        int cell = boardTakeFirstCell(&starts);
        int startRow = cell / BOARD_SIZE;
        int startCol = cell % BOARD_SIZE;
        BFSState queue[MAX_QUEUE];
        int front = 0, rear = 0;

        queue[rear].row = startRow;
        queue[rear].col = startCol;
        queue[rear].word[0] = position[startRow][startCol].letter;
        queue[rear].word[1] = '\0';
        queue[rear].len = 1;
        queue[rear].forwardNode = dictionaryNext(dictionaryRoot(0), position[startRow][startCol].letter);
        queue[rear].reverseNode = dictionaryNext(dictionaryRoot(1), position[startRow][startCol].letter);
        queue[rear].visitedMask = cellBit(startRow, startCol);
        if (queue[rear].forwardNode != 0 || queue[rear].reverseNode != 0) rear++;

        while (front < rear) {
            BFSState current = queue[front];
            front++;

            if (current.len >= DICTIONARY_MIN_WORD_LENGTH && current.len <= DICTIONARY_MAX_WORD_LENGTH) {
                if ((current.visitedMask & targetMask) != 0) {
                    if (dictionaryIsWord(current.forwardNode) &&
                        isSearchWordAvailable(current.word, additionalUsedWord)) {
                        if (current.len > bestPoints) {
                            bestPoints = current.len;
                            strcpy(foundWord, current.word);
                        }
                    }
                    else if (dictionaryIsWord(current.reverseNode)) {
                        char reversed[30];
                        for (int j = 0; j < current.len; j++)
                            reversed[j] = current.word[current.len - 1 - j];
                        reversed[current.len] = '\0';
                        if (isSearchWordAvailable(reversed, additionalUsedWord)) {
                            if (current.len > bestPoints) {
                                bestPoints = current.len;
                                strcpy(foundWord, reversed);
                            }
                        }
                    }
                }
            }

            if (current.len >= DICTIONARY_MAX_WORD_LENGTH) continue;

            int dr[] = { -1, 1, 0, 0 };
            int dc[] = { 0, 0, -1, 1 };

            for (int i = 0; i < 4; i++) {
                int newRow = current.row + dr[i];
                int newCol = current.col + dc[i];

                if (newRow >= 0 && newRow < BOARD_SIZE && newCol >= 0 && newCol < BOARD_SIZE) {
                    const uint32_t nextBit = cellBit(newRow, newCol);
                    if (position[newRow][newCol].letter != 0 && (current.visitedMask & nextBit) == 0) {
                        unsigned char nextLetter = position[newRow][newCol].letter;
                        DictionaryNodeId forwardNode = dictionaryNext(current.forwardNode, nextLetter);
                        DictionaryNodeId reverseNode = dictionaryNext(current.reverseNode, nextLetter);
                        if (forwardNode == 0 && reverseNode == 0) continue;

                        if (rear < MAX_QUEUE) {
                            queue[rear].row = newRow;
                            queue[rear].col = newCol;
                            memcpy(queue[rear].word, current.word, (size_t)current.len);
                            queue[rear].word[current.len] = position[newRow][newCol].letter;
                            queue[rear].word[current.len + 1] = '\0';
                            queue[rear].len = current.len + 1;
                            queue[rear].forwardNode = forwardNode;
                            queue[rear].reverseNode = reverseNode;
                            queue[rear].visitedMask = current.visitedMask | nextBit;
                            rear++;
                        }
                    }
                }
            }
        }
    }

    if (bestWord != NULL) strcpy(bestWord, foundWord);
    return bestPoints;
}

int findBestWordContainingCell(int row, int col, char* bestWord) {
    return findBestWordOnBoard(board, row, col, NULL, bestWord);
}

int checkAndAddWordDirect(int row, int col, int player) {
    int totalPoints = 0;
    char bestWord[30] = "";
    int bestPoints = findBestWordContainingCell(row, col, bestWord);

    if (bestPoints > 0) {
        addPoints(bestPoints, player);
        addUsedWord(bestWord);
        addWordToPlayer(player, bestWord, bestPoints);
        totalPoints = bestPoints;
        printf(">>> BEST WORD: '%s' +%d points\n", bestWord, bestPoints);
    }
    else {
        printf(">>> No valid words found!\n");
    }

    printf(">>> Total +%d points!\n", totalPoints);

    if (isGameOver()) {
        printf("\n========================================\n");
        printf("GAME OVER! No empty cells left.\n");
        printf("========================================\n");

        if (gameMode == MODE_PVE && playerScore > botScore) {
            if (isHighScore(playerScore, botDifficulty)) {
                addRecord(playerName, playerScore, botDifficulty);
                printf("New record for %s difficulty! %s scored %d points\n",
                    botDifficulty == DIFFICULTY_EASY ? "Easy" :
                    botDifficulty == DIFFICULTY_MEDIUM ? "Medium" : "Hard",
                    playerName, playerScore);
            }
        }

        gameState = STATE_GAME_OVER;
    }

    return totalPoints;
}

int isWordUsedGlobal(const char* word) {
    for (int i = 0; i < usedWordsCount; i++) {
        if (strcmp(usedWords[i], word) == 0) {
            return 1;
        }
    }
    return 0;
}

void addUsedWordGlobal(const char* word) {
    if (usedWordsCount < 1000) {
        strcpy(usedWords[usedWordsCount], word);
        usedWordsCount++;
    }
}

int getUsedWordsCount(void) {
    return usedWordsCount;
}

void clearUsedWords(void) {
    usedWordsCount = 0;
}


void copyUsedWords(char dest[1000][30], int* destCount) {
    *destCount = usedWordsCount;
    for (int i = 0; i < usedWordsCount; i++) {
        strcpy(dest[i], usedWords[i]);
    }
}

void restoreUsedWords(char src[1000][30], int srcCount) {
    usedWordsCount = srcCount;
    for (int i = 0; i < srcCount; i++) {
        strcpy(usedWords[i], src[i]);
    }
}

void initGame() {
    for (int i = 0; i < BOARD_SIZE; i++) {
        for (int j = 0; j < BOARD_SIZE; j++) {
            board[i][j].letter = 0;
            board[i][j].owner = 0;
            board[i][j].isFixed = 0;
        }
    }

    unsigned char startWord[] = { 0xC1, 0xC0, 0xCB, 0xC4, 0xC0 };
    for (int j = 0; j < 5; j++) {
        board[2][j].letter = startWord[j];
        board[2][j].owner = 0;
        board[2][j].isFixed = 1;
    }

    currentPlayer = 1;
    playerScore = 0;
    botScore = 0;
    selectedRow = -1;
    selectedCol = -1;
    currentInputLetter = '\0';
    usedWordsCount = 0;
    clearPlayerWords();

    addUsedWord("ÁÀËÄÀ");
    printf("Added starting word 'ÁÀËÄÀ' to used words list\n");
}

int isCellEmpty(int row, int col) {
    if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE) return 0;
    return (board[row][col].letter == 0);
}

void clearSelection() {
    selectedRow = -1;
    selectedCol = -1;
    currentInputLetter = '\0';
}

int isGameOver() {
    for (int i = 0; i < BOARD_SIZE; i++) {
        for (int j = 0; j < BOARD_SIZE; j++) {
            if (board[i][j].letter == 0) {
                return 0; 
            }
        }
    }
    return 1;
}