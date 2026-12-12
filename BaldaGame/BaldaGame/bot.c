#define _CRT_SECURE_NO_WARNINGS
#pragma comment(linker, "/STACK:167772160")
#include "bot.h"
#include "game.h"
#include "board_masks.h"
#include "dictionary.h"
#include "menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const unsigned char allRussianLetters[] = {
    0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF,
    0xD0, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF,
    0xA8
};

static const unsigned char frequentLetters[] = {
    0xC0, 0xC5, 0xC8, 0xCE, 0xD3, 0xD2, 0xCD, 0xD1, 0xD0, 0xC2
};

#define RUSSIAN_LETTERS_COUNT 33
#define FREQUENT_LETTERS_COUNT 10
static int hasAdjacentLetterOnBoard(const struct Cell position[BOARD_SIZE][BOARD_SIZE],
    int row, int col) {
    int dr[] = { -1, 1, 0, 0 };
    int dc[] = { 0, 0, -1, 1 };
    for (int i = 0; i < 4; i++) {
        int newRow = row + dr[i];
        int newCol = col + dc[i];
        if (newRow >= 0 && newRow < BOARD_SIZE && newCol >= 0 && newCol < BOARD_SIZE) {
            if (position[newRow][newCol].letter != 0) return 1;
        }
    }
    return 0;
}

int hasAdjacentLetter(int row, int col) {
    return hasAdjacentLetterOnBoard(board, row, col);
}

void saveGameState(int* savedPlayerScore, int* savedBotScore, int* savedUsedCount, char savedUsedWords[1000][30]) {
    *savedPlayerScore = playerScore;
    *savedBotScore = botScore;
    *savedUsedCount = getUsedWordsCount();
    copyUsedWords(savedUsedWords, savedUsedCount);
}

void restoreGameState(int savedPlayerScore, int savedBotScore, int savedUsedCount, char savedUsedWords[1000][30]) {
    playerScore = savedPlayerScore;
    botScore = savedBotScore;
    restoreUsedWords(savedUsedWords, savedUsedCount);
}

void placeRandomLetter() {
    int emptyCells[25][2];
    int emptyCount = 0;
    BoardCellMask cells = boardLegalCellMask(board);
    while (cells != 0) {
        int cell = boardTakeFirstCell(&cells);
        int i = cell / BOARD_SIZE;
        int j = cell % BOARD_SIZE;
        emptyCells[emptyCount][0] = i;
        emptyCells[emptyCount][1] = j;
        emptyCount++;
    }
    if (emptyCount > 0) {
        srand((unsigned int)time(NULL));
        int cellIdx = rand() % emptyCount;
        int letterIdx = rand() % RUSSIAN_LETTERS_COUNT;
        int row = emptyCells[cellIdx][0];
        int col = emptyCells[cellIdx][1];
        unsigned char letter = allRussianLetters[letterIdx];
        printf("Bot places random letter '%c' at (%d,%d)\n", letter, row + 1, col + 1);
        placeRussianLetter(row, col, letter);
        checkAndAddWordDirect(row, col, 2);
    }
    else {
        printf("Bot has no valid moves at all!\n");
    }
}

/* Only the private position is changed, including while the search is running. */
static int evaluateMoveOnBoard(struct Cell position[BOARD_SIZE][BOARD_SIZE],
    int row, int col, unsigned char letter, int player,
    const char* additionalUsedWord, char* bestWord) {
    if (bestWord != NULL) bestWord[0] = '\0';
    if (row < 0 || row >= BOARD_SIZE || col < 0 || col >= BOARD_SIZE || letter == 0)
        return 0;

    struct Cell savedCell = position[row][col];
    position[row][col].letter = letter;
    position[row][col].owner = player;
    int points = findBestWordOnBoard(position, row, col, additionalUsedWord, bestWord);
    position[row][col] = savedCell;
    return points;
}

int evaluateMove(int row, int col, unsigned char letter, int player, char* bestWord) {
    struct Cell position[BOARD_SIZE][BOARD_SIZE];
    memcpy(position, board, sizeof(position));
    return evaluateMoveOnBoard(position, row, col, letter, player, NULL, bestWord);
}

int findAllMoves(BotMove* moves, int maxMoves, int useAllLetters) {
    struct Cell position[BOARD_SIZE][BOARD_SIZE];
    memcpy(position, board, sizeof(position));
    int moveCount = 0;
    const unsigned char* letters = useAllLetters ? allRussianLetters : frequentLetters;
    int letterCount = useAllLetters ? RUSSIAN_LETTERS_COUNT : FREQUENT_LETTERS_COUNT;
    BoardCellMask cells = boardLegalCellMask(position);
    while (cells != 0 && moveCount < maxMoves) {
        int cell = boardTakeFirstCell(&cells);
        int i = cell / BOARD_SIZE;
        int j = cell % BOARD_SIZE;
        for (int k = 0; k < letterCount && moveCount < maxMoves; k++) {
            unsigned char letter = letters[k];
            char bestWord[30] = "";
            int points = evaluateMoveOnBoard(position, i, j, letter, 2, NULL, bestWord);
            if (points > 0) {
                moves[moveCount].row = i;
                moves[moveCount].col = j;
                moves[moveCount].letter = letter;
                moves[moveCount].points = points;
                strcpy(moves[moveCount].word, bestWord);
                moveCount++;
            }
        }
    }
    return moveCount;
}

void botMakeMoveEasy() {
    BotMove winningMoves[500];
    int winCount = findAllMoves(winningMoves, 500, 1);
    srand((unsigned int)time(NULL));
    int r = rand() % 100;
    if (winCount > 0 && r < 30) {
        int idx = rand() % winCount;
        BotMove m = winningMoves[idx];
        printf("Bot (Easy) places '%c' at (%d,%d) for %d points (word: %s)\n",
            m.letter, m.row + 1, m.col + 1, m.points, m.word);
        placeRussianLetter(m.row, m.col, m.letter);
        checkAndAddWordDirect(m.row, m.col, 2);
    }
    else {
        placeRandomLetter();
    }
}

int findBestMediumMove(BotMove* bestMove) {
    if (bestMove == NULL) return 0;
    memset(bestMove, 0, sizeof(*bestMove));
    bestMove->row = bestMove->col = -1;
    bestMove->points = -1;

    struct Cell position[BOARD_SIZE][BOARD_SIZE];
    memcpy(position, board, sizeof(position));
    BoardCellMask cells = boardLegalCellMask(position);
    while (cells != 0) {
        int cell = boardTakeFirstCell(&cells);
        int i = cell / BOARD_SIZE;
        int j = cell % BOARD_SIZE;
        for (int k = 0; k < RUSSIAN_LETTERS_COUNT; k++) {
            unsigned char letter = allRussianLetters[k];
            char bestWord[30] = "";
            int points = evaluateMoveOnBoard(position, i, j, letter, 2, NULL, bestWord);
            if (points > bestMove->points) {
                bestMove->points = points;
                bestMove->row = i;
                bestMove->col = j;
                bestMove->letter = letter;
                strcpy(bestMove->word, bestWord);
            }
        }
    }
    return bestMove->row != -1;
}

void botMakeMoveMedium() {
    BotMove bestMove;
    if (findBestMediumMove(&bestMove)) {
        printf("Bot (Medium) places '%c' at (%d,%d) for %d points (word: %s)\n",
            bestMove.letter, bestMove.row + 1, bestMove.col + 1, bestMove.points, bestMove.word);
        placeRussianLetter(bestMove.row, bestMove.col, bestMove.letter);
        checkAndAddWordDirect(bestMove.row, bestMove.col, 2);
    }
    else {
        printf("Bot has no valid moves!\n");
    }
}

int evaluateMoveHard(int row, int col, unsigned char letter, int player) {
    return evaluateMove(row, col, letter, player, NULL);
}

/* A result reaching stopAt cannot improve the already selected bot move.
   If the result is smaller, all legal replies have been checked. */
static int findBestPlayerReply(struct Cell position[BOARD_SIZE][BOARD_SIZE],
    const char* simulatedBotWord, int stopAt) {
    int bestPoints = 0;
    BoardCellMask cells = boardLegalCellMask(position);
    while (cells != 0) {
        int cell = boardTakeFirstCell(&cells);
        int row = cell / BOARD_SIZE;
        int col = cell % BOARD_SIZE;
        for (int k = 0; k < RUSSIAN_LETTERS_COUNT; k++) {
            int points = evaluateMoveOnBoard(position, row, col,
                allRussianLetters[k], 1, simulatedBotWord, NULL);
            if (points > bestPoints) bestPoints = points;
            if (bestPoints >= stopAt || bestPoints == DICTIONARY_MAX_WORD_LENGTH)
                return bestPoints;
        }
    }
    /* A full board has no replies and therefore returns zero. */
    return bestPoints;
}

int findBestHardMove(BotMove* bestMove) {
    if (bestMove == NULL) return 0;
    memset(bestMove, 0, sizeof(*bestMove));
    bestMove->row = bestMove->col = -1;
    bestMove->points = -1;

    struct Cell position[BOARD_SIZE][BOARD_SIZE];
    memcpy(position, board, sizeof(position));
    /* Every legal cell/letter combination fits; no top-N truncation. */
    BotMove candidates[BOARD_SIZE * BOARD_SIZE * RUSSIAN_LETTERS_COUNT];
    int count = 0;
    int bestPoints = -1;
    BoardCellMask cells = boardLegalCellMask(position);
    while (cells != 0) {
        int cell = boardTakeFirstCell(&cells);
        int row = cell / BOARD_SIZE;
        int col = cell % BOARD_SIZE;
        for (int k = 0; k < RUSSIAN_LETTERS_COUNT; k++) {
            BotMove candidate = { 0 };
            candidate.row = row;
            candidate.col = col;
            candidate.letter = allRussianLetters[k];
            candidate.points = evaluateMoveOnBoard(position, row, col,
                candidate.letter, 2, NULL, candidate.word);
            if (candidate.points > bestPoints) {
                bestPoints = candidate.points;
                count = 0;
            }
            if (candidate.points == bestPoints) candidates[count++] = candidate;
        }
    }
    if (count == 0) return 0;
    *bestMove = candidates[0];
    if (count == 1) return 1;

    int smallestReply = DICTIONARY_MAX_WORD_LENGTH + 1;
    for (int i = 0; i < count; i++) {
        const BotMove* candidate = &candidates[i];
        struct Cell savedCell = position[candidate->row][candidate->col];
        position[candidate->row][candidate->col].letter = candidate->letter;
        position[candidate->row][candidate->col].owner = 2;
        const char* simulatedWord = candidate->points > 0 ? candidate->word : NULL;
        int reply = findBestPlayerReply(position, simulatedWord, smallestReply);
        position[candidate->row][candidate->col] = savedCell;
        if (reply < smallestReply) {
            smallestReply = reply;
            *bestMove = *candidate;
        }
        if (smallestReply == 0) break;
    }
    return 1;
}

void botMakeMoveHard() {
    BotMove bestMove;
    if (findBestHardMove(&bestMove)) {
        printf("Bot (Hard) places '%c' at (%d,%d) for %d points\n",
            bestMove.letter, bestMove.row + 1, bestMove.col + 1, bestMove.points);
        /* Only the final move reaches the real board, scores and word lists. */
        placeRussianLetter(bestMove.row, bestMove.col, bestMove.letter);
        checkAndAddWordDirect(bestMove.row, bestMove.col, 2);
    }
    else {
        printf("Bot (Hard) has no valid moves!\n");
    }
}

void botMakeMove() {
    extern enum BotDifficulty botDifficulty;
    switch (botDifficulty) {
    case DIFFICULTY_EASY:
        botMakeMoveEasy();
        break;
    case DIFFICULTY_MEDIUM:
        botMakeMoveMedium();
        break;
    case DIFFICULTY_HARD:
        botMakeMoveHard();
        break;
    }
}