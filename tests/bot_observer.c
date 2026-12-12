/* Appended to an instrumented test translation unit by run_checks.ps1.
   No observers or counters are compiled into the game or timed benchmarks. */
extern void checkPrivatePositionAfterProbe(const struct Cell before[5][5],
    const struct Cell after[5][5], int points);

static int evaluateMoveOnBoard(struct Cell position[BOARD_SIZE][BOARD_SIZE],
    int row, int col, unsigned char letter, int player,
    const char* additionalUsedWord, char* bestWord) {
    struct Cell before[BOARD_SIZE][BOARD_SIZE];
    memcpy(before, position, sizeof(before));
    int points = evaluateMoveOnBoardImplementation(position,row,col,letter,player,
        additionalUsedWord,bestWord);
    checkPrivatePositionAfterProbe(before,position,points);
    return points;
}

int testEvaluateMoveOnBoard(struct Cell position[BOARD_SIZE][BOARD_SIZE],
    int row,int col,unsigned char letter,int player,char* bestWord) {
    return evaluateMoveOnBoard(position,row,col,letter,player,NULL,bestWord);
}
