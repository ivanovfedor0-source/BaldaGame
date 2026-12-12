#ifndef BOT_H
#define BOT_H

typedef struct {
    int row;
    int col;
    unsigned char letter;
    int points;
    char word[30];
} BotMove;

/* Pure selection. Returns 1 for a legal move, 0 if no move is available.
   The live board, history, scores and player word lists are never modified. */
int findBestMediumMove(BotMove* bestMove);
int findBestHardMove(BotMove* bestMove);
/* Ordered scoring candidates only; no random choice or move application. */
int findAllMoves(BotMove* moves, int maxMoves, int useAllLetters);
void botMakeMove(void);

#endif