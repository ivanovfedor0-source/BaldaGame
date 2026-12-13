#ifndef BOT_H
#define BOT_H

typedef struct {
    int row;
    int col;
    unsigned char letter;
    int points;
    char word[30];
} BotMove;


int findBestMediumMove(BotMove* bestMove);
int findBestHardMove(BotMove* bestMove);

int findAllMoves(BotMove* moves, int maxMoves, int useAllLetters);
void botMakeMove(void);

#endif