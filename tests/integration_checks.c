#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "dictionary.h"
#include "game.h"
#include "board_masks.h"
#include "menu.h"
#include "record.h"
#include "bot.h"

enum GameState gameState = STATE_GAME;
enum GameMode gameMode = MODE_PVP;
enum BotDifficulty botDifficulty = DIFFICULTY_MEDIUM;
static int assertions = 0;
static int savedRecords = 0;

extern int evaluateMove(int row, int col, unsigned char letter, int player, char* word);
extern int evaluateMoveHard(int row, int col, unsigned char letter, int player);

int isHighScore(int score, int difficulty) {
    (void)difficulty;
    return score > 0;
}

void addRecord(const char* name, int score, int difficulty) {
    (void)name;
    (void)score;
    (void)difficulty;
    savedRecords++;
}

static void require(int condition, const char* message) {
    assertions++;
    if (!condition) {
        fprintf(stderr, "FAIL %s\n", message);
        exit(1);
    }
}

static void resetPosition(void) {
    initGame();
    memset(board, 0, sizeof(board));
    clearUsedWords();
    gameState = STATE_GAME;
    gameMode = MODE_PVP;
    savedRecords = 0;
}

static void testDictionary(const char* filename) {
    freeDictionary();
    loadDictionary(filename);
    FILE* file = fopen(filename, "r");
    require(file != NULL, "open local dictionary");
    char word[100];
    int count = 0;
    while (fgets(word, sizeof(word), file)) {
        word[strcspn(word, "\r\n")] = 0;
        size_t length = strlen(word);
        if (length < 3 || length > 8) continue;
        require(isWordInDictionary(word), "dictionary membership");
        DictionaryNodeId direct = dictionaryRoot(0);
        DictionaryNodeId reverse = dictionaryRoot(1);
        for (size_t i = 0; i < length; i++) {
            direct = dictionaryNext(direct, (unsigned char)word[i]);
            reverse = dictionaryNext(reverse, (unsigned char)word[length - 1 - i]);
        }
        require(dictionaryIsWord(direct) && dictionaryIsWord(reverse), "both trie terminals");
        count++;
    }
    fclose(file);
    require(count == 23618, "local dictionary count");
    fprintf(stderr, "PASS local dictionary, %d words\n", count);
}

static void loadFixture(void) {
    FILE* file = fopen("integration_dictionary.txt", "wb");
    require(file != NULL, "create fixture");
    fputs("\xCA\xCE\xD2\nABC\nCBA\nQRS\nABA\nABCDEFGH\nABCDEFGHI\nA-B\n\xA8\xC6\xC8\n", file);
    fclose(file);
    freeDictionary();
    loadDictionary("integration_dictionary.txt");
}

static void testFreshEvaluations(void) {
    const char kot[] = "\xCA\xCE\xD2";
    loadFixture();
    resetPosition();
    board[0][1].letter = 0xCE;
    board[0][2].letter = 0xD2;
    board[0][0].owner = 7;
    playerScore = 17;
    botScore = 23;
    char word[30] = "";
    require(evaluateMove(0, 0, 0xCA, 2, word) == 3, "initial KOT");
    require(strcmp(word, kot) == 0, "initial KOT word");
    require(board[0][0].letter == 0 && board[0][0].owner == 7, "restore evaluated cell");
    require(playerScore == 17 && botScore == 23, "restore scores");
    board[0][2].letter = 0;
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 0, "changed board invalidates result");
    board[0][2].letter = 0xD2;
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 3, "restored board");
    addUsedWordGlobal(kot);
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 0, "changed history invalidates result");
    char history[1000][30];
    int count = 0;
    copyUsedWords(history, &count);
    clearUsedWords();
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 3, "cleared history");
    restoreUsedWords(history, count);
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 0, "restored history");
    initGame();
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 0, "new game invalidates result");
    resetPosition();
    board[0][1].letter = 0xCE;
    board[0][2].letter = 0xD2;
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 3, "before dictionary replacement");
    freeDictionary();
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 0, "freed dictionary invalidates result");
    loadDictionary("integration_dictionary.txt");
    require(evaluateMove(0, 0, 0xCA, 2, NULL) == 3, "reloaded dictionary");
    fprintf(stderr, "PASS board, history, new game and dictionary freshness\n");
}

/* Deliberately unpruned reference: enumerate every simple path, without trie cursors. */
typedef struct {
    int row, col, len;
    char word[30];
    unsigned char visited[BOARD_SIZE][BOARD_SIZE];
} ReferenceState;

static int referenceSearch(int row, int col, char* bestWord) {
    int best = 0;
    bestWord[0] = 0;
    static const int dr[] = {-1, 1, 0, 0};
    static const int dc[] = {0, 0, -1, 1};
    for (int r = 0; r < BOARD_SIZE; r++) for (int c = 0; c < BOARD_SIZE; c++) {
        if (!board[r][c].letter) continue;
        ReferenceState queue[5000];
        int front = 0, rear = 1;
        memset(&queue[0], 0, sizeof(queue[0]));
        queue[0].row = r; queue[0].col = c; queue[0].len = 1;
        queue[0].word[0] = board[r][c].letter;
        queue[0].visited[r][c] = 1;
        while (front < rear) {
            ReferenceState state = queue[front++];
            if (state.len >= 3 && state.visited[row][col]) {
                char reverse[30];
                for (int i = 0; i < state.len; i++) reverse[i] = state.word[state.len - i - 1];
                reverse[state.len] = 0;
                const char* candidate = NULL;
                if (isWordInDictionary(state.word) && !isWordUsedGlobal(state.word)) candidate = state.word;
                else if (isWordInDictionary(reverse) && !isWordUsedGlobal(reverse)) candidate = reverse;
                if (candidate && state.len > best) {best = state.len; strcpy(bestWord, candidate);}
            }
            if (state.len == 8) continue;
            for (int d = 0; d < 4; d++) {
                int nr = state.row + dr[d], nc = state.col + dc[d];
                if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE ||
                    !board[nr][nc].letter || state.visited[nr][nc]) continue;
                require(rear < 5000, "reference queue capacity");
                queue[rear] = state;
                queue[rear].row = nr; queue[rear].col = nc;
                queue[rear].word[state.len] = board[nr][nc].letter;
                queue[rear].word[++queue[rear].len] = 0;
                queue[rear].visited[nr][nc] = 1;
                rear++;
            }
        }
    }
    return best;
}

static void compareMove(int row, int col, unsigned char letter, int apply) {
    struct Cell original[BOARD_SIZE][BOARD_SIZE];
    memcpy(original, board, sizeof(board));
    char history[1000][30] = {{0}}, afterHistory[1000][30] = {{0}};
    int count, afterCount;
    copyUsedWords(history, &count);
    struct PlayerWords p1 = player1Words, p2 = player2Words;
    int ps = playerScore, bs = botScore, gs = gameState;
    char expected[30], actual[30] = "stale";
    board[row][col].letter = letter;
    int points = referenceSearch(row, col, expected);
    require(findBestWordContainingCell(row, col, actual) == points, "shared score equals unpruned search");
    require(strcmp(actual, expected) == 0, "shared word and tie order");
    require(findBestWordContainingCell(row, col, NULL) == points, "nullable search output");
    memcpy(board, original, sizeof(board));
    require(evaluateMove(row, col, letter, 2, actual) == points, "Easy/Medium evaluation");
    require(strcmp(actual, expected) == 0, "evaluation word including empty output");
    require(evaluateMoveHard(row, col, letter, 2) == points, "Hard evaluation");
    require(memcmp(original, board, sizeof(board)) == 0, "evaluation restores whole board");
    copyUsedWords(afterHistory, &afterCount);
    require(count == afterCount && memcmp(history, afterHistory, (size_t)count * 30) == 0, "evaluation preserves history");
    require(ps == playerScore && bs == botScore && gs == gameState && savedRecords == 0, "evaluation preserves scores and game state");
    require(memcmp(&p1, &player1Words, sizeof(p1)) == 0 && memcmp(&p2, &player2Words, sizeof(p2)) == 0, "evaluation preserves player words");
    if (apply) {
        board[row][col].letter = letter;
        board[row][col].owner = 2;
        require(checkAndAddWordDirect(row, col, 2) == points, "awarded score equals prediction");
        require(playerScore == ps && botScore == bs + points, "points added once");
        require(getUsedWordsCount() == count + (points > 0), "history added once");
        require(player2Words.count == p2.count + (points > 0), "player word added once");
        if (points) require(strcmp(player2Words.words[p2.count], expected) == 0, "awarded exact word");
        require(gameState == (isGameOver() ? STATE_GAME_OVER : STATE_GAME), "end of game state");
    }
}

static unsigned int rng = 1234567;
static unsigned int nextRandom(void) {rng = rng * 1664525u + 1013904223u; return rng;}

static void testCommonSearch(const char* dictionaryFile) {
    loadFixture();
    resetPosition();
    board[0][0].letter = 0xCA; board[0][2].letter = 0xD2;
    require(evaluateMove(0, 1, 0xCE, 2, NULL) == 3, "K _ T + O scores three");
    compareMove(0, 1, 0xCE, 1);
    resetPosition();
    board[0][0].letter = 'S'; board[0][1].letter = 'R';
    compareMove(0, 2, 'Q', 1);
    require(botScore == 3 && strcmp(player2Words.words[0], "QRS") == 0, "reverse-only dictionary word");
    resetPosition();
    board[0][0].letter = 'A'; board[0][1].letter = 'B';
    require(evaluateMove(4, 4, 'X', 2, NULL) == 0, "unrelated word excluded, cell cannot repeat");
    compareMove(0, 2, 'A', 1);
    require(botScore == 3, "palindrome uses distinct cells");
    resetPosition();
    board[0][0].letter = 'A'; board[0][1].letter = 'B';
    char tieWord[30];
    require(evaluateMove(0, 2, 'C', 2, tieWord) == 3 && strcmp(tieWord, "ABC") == 0, "direct word wins tie");
    addUsedWordGlobal("ABC");
    require(evaluateMove(0, 2, 'C', 2, tieWord) == 3 && strcmp(tieWord, "CBA") == 0, "used direct word permits reverse word");
    addUsedWordGlobal("CBA");
    require(evaluateMove(0, 2, 'C', 2, tieWord) == 0 && tieWord[0] == 0, "both orientations already used");
    resetPosition();
    const char* path = "ABCDEFGH";
    const int rows[] = {0,0,0,0,0,1,1,1};
    const int cols[] = {0,1,2,3,4,4,3,2};
    for (int i = 0; i < 7; i++) board[rows[i]][cols[i]].letter = path[i];
    board[1][2].letter = 'H';
    require(evaluateMove(1, 1, 'I', 2, NULL) == 0, "nine-letter word rejected, unrelated eight-letter word excluded");
    board[1][2].letter = 0;
    require(evaluateMove(1, 3, 'G', 2, NULL) == 0, "dictionary prefix alone is not a word");
    compareMove(1, 2, 'H', 1);
    require(botScore == 8, "eight-letter boundary");
    char output[30] = "stale";
    require(findBestWordContainingCell(-1, 0, output) == 0 && output[0] == 0, "invalid shared coordinates");
    require(findBestWordContainingCell(4, 4, output) == 0, "empty selected cell");
    require(evaluateMove(5, 0, 'A', 2, output) == 0 && output[0] == 0, "invalid evaluation coordinates");
    require(evaluateMove(0, 0, 0, 2, output) == 0, "empty candidate letter");

    freeDictionary(); loadDictionary(dictionaryFile);
    initGame();
    int initial = 0;
    for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) {
        if (board[r][c].letter || !((r > 0 && board[r-1][c].letter) || (r < 4 && board[r+1][c].letter) ||
            (c > 0 && board[r][c-1].letter) || (c < 4 && board[r][c+1].letter))) continue;
        for (int k = 0; k < 33; k++) {compareMove(r, c, (unsigned char)(k == 32 ? 0xA8 : 0xC0 + k), 0); initial++;}
    }
    require(initial == 330, "all initial candidate moves");
    const unsigned char letters[] = {0xC0,0xC5,0xC8,0xCE,0xD3,0xD2,0xCD,0xD1,0xD0,0xC2,0xCA,0xCB,0xC4,0xC1};
    for (int n = 0; n < 500; n++) {
        resetPosition();
        for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) {
            if (nextRandom() % 100 < (unsigned)(35 + n % 66)) board[r][c].letter = letters[nextRandom() % sizeof(letters)];
            board[r][c].owner = (int)(nextRandom() % 3);
            board[r][c].isFixed = (int)(nextRandom() % 2);
        }
        int r = (int)(nextRandom() % 5), c = (int)(nextRandom() % 5);
        unsigned char letter = letters[nextRandom() % sizeof(letters)];
        board[r][c].letter = letter;
        char used[30];
        if (n % 3 == 0 && referenceSearch(r, c, used)) addUsedWordGlobal(used);
        board[r][c].letter = 0;
        playerScore = n; botScore = 2 * n;
        compareMove(r, c, letter, n % 10 == 0);
    }
    fprintf(stderr, "PASS common search: 330 initial moves, 500 random positions, scoring and boundaries\n");
}

static void testBotModes(void) {
    loadFixture();
    for (int difficulty = DIFFICULTY_EASY; difficulty <= DIFFICULTY_HARD; difficulty++) {
        resetPosition();
        currentPlayer = 2;
        board[0][0].letter = 0xCA; board[0][2].letter = 0xD2;
        struct Cell before[BOARD_SIZE][BOARD_SIZE]; memcpy(before, board, sizeof(board));
        botDifficulty = (enum BotDifficulty)difficulty;
        botMakeMove();
        int changed = 0, row = -1, col = -1;
        for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) if (before[r][c].letter != board[r][c].letter) {changed++; row = r; col = c;}
        require(changed == 1, "bot mode places one letter");
        clearUsedWords();
        char word[30]; int expected = referenceSearch(row, col, word);
        require(botScore == expected && playerScore == 0, "actual bot mode scores consistently");
        require(player2Words.count == (expected > 0), "bot mode records word once");
        if (difficulty != DIFFICULTY_EASY) require(expected == 3, "greedy modes find middle-letter winning move");
    }
    resetPosition();
    for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) board[r][c].letter = 'X';
    gameMode = MODE_PVE; playerScore = 10; botScore = 1;
    require(checkAndAddWordDirect(4, 4, 2) == 0, "full board no new word");
    require(gameState == STATE_GAME_OVER && savedRecords == 1, "game over and human record retained");
    fprintf(stderr, "PASS Easy, Medium, Hard entry points and game-over record\n");
}

/* Snapshot everything shown on the game screen, plus history and record effects. */
typedef struct {
    struct Cell cells[BOARD_SIZE][BOARD_SIZE];
    struct PlayerWords first, second;
    char history[1000][30];
    int historyCount, ps, bs, player, state, mode, difficulty, records;
    int row, col, input, asking, nameLength;
    char name[20], inputName[20];
} LiveSnapshot;

static LiveSnapshot watchedState;
static int watchLiveState = 0;
static unsigned long observedSteps = 0;

static void captureLiveState(LiveSnapshot* state) {
    memcpy(state->cells, board, sizeof(board));
    state->first = player1Words; state->second = player2Words;
    copyUsedWords(state->history, &state->historyCount);
    state->ps = playerScore; state->bs = botScore; state->player = currentPlayer;
    state->state = gameState; state->mode = gameMode; state->difficulty = botDifficulty;
    state->records = savedRecords; state->row = selectedRow; state->col = selectedCol;
    state->input = currentInputLetter; state->asking = askingName; state->nameLength = nameInputLen;
    memcpy(state->name, playerName, sizeof(playerName));
    memcpy(state->inputName, nameInput, sizeof(nameInput));
}

static void assertLiveState(const LiveSnapshot* state) {
    require(memcmp(state->cells, board, sizeof(board)) == 0, "live board unchanged during thinking");
    require(memcmp(&state->first, &player1Words, sizeof(player1Words)) == 0 &&
        memcmp(&state->second, &player2Words, sizeof(player2Words)) == 0, "visible word lists unchanged during thinking");
    require(state->ps == playerScore && state->bs == botScore && state->player == currentPlayer,
        "visible scores and turn unchanged during thinking");
    require(state->state == gameState && state->mode == gameMode && state->difficulty == botDifficulty &&
        state->records == savedRecords, "game and record state unchanged during thinking");
    require(state->row == selectedRow && state->col == selectedCol && state->input == currentInputLetter &&
        state->asking == askingName && state->nameLength == nameInputLen &&
        memcmp(state->name, playerName, sizeof(playerName)) == 0 &&
        memcmp(state->inputName, nameInput, sizeof(nameInput)) == 0, "selection and UI input unchanged during thinking");
    char history[1000][30]; int count;
    copyUsedWords(history, &count);
    require(count == state->historyCount, "live history count unchanged during thinking");
    for (int i = 0; i < count; i++) require(strcmp(history[i], state->history[i]) == 0,
        "live history content unchanged during thinking");
}

void checkLiveStateDuringSearch(void) {
    if (watchLiveState) {observedSteps++; assertLiveState(&watchedState);}
}

static void startWatching(void) {
    captureLiveState(&watchedState);
    watchLiveState = 1;
}

static void stopWatching(void) {
    assertLiveState(&watchedState);
    watchLiveState = 0;
}

static const unsigned char strategyLetters[] = {
    0xC0,0xC1,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCD,0xCE,0xCF,
    0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,0xA8
};

static int referenceAdjacent(int r, int c) {
    return (r > 0 && board[r-1][c].letter) || (r < 4 && board[r+1][c].letter) ||
        (c > 0 && board[r][c-1].letter) || (c < 4 && board[r][c+1].letter);
}

/* Full reply enumeration: no prefix pruning, score cutoff or zero-response cutoff. */
static int referenceReply(void) {
    int result = 0;
    for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) {
        if (board[r][c].letter || !referenceAdjacent(r,c)) continue;
        struct Cell saved = board[r][c];
        for (int k = 0; k < 33; k++) {
            char word[30]; board[r][c].letter = strategyLetters[k];
            int score = referenceSearch(r,c,word);
            if (score > result) result = score;
        }
        board[r][c] = saved;
    }
    return result;
}

static int referenceHardMove(BotMove* result, int* replyScore, int* firstReply, int* tieCount) {
    BotMove candidates[825]; int count = 0, maximum = -1;
    memset(result, 0, sizeof(*result)); result->row = result->col = -1; result->points = -1;
    for (int r = 0; r < 5; r++) for (int c = 0; c < 5; c++) {
        if (board[r][c].letter || !referenceAdjacent(r,c)) continue;
        struct Cell saved = board[r][c];
        for (int k = 0; k < 33; k++) {
            BotMove candidate = {0}; candidate.row=r; candidate.col=c; candidate.letter=strategyLetters[k];
            board[r][c].letter = candidate.letter;
            candidate.points = referenceSearch(r,c,candidate.word);
            if (candidate.points > maximum) {maximum=candidate.points; count=0;}
            if (candidate.points == maximum) candidates[count++] = candidate;
        }
        board[r][c] = saved;
    }
    *tieCount=count; *replyScore=9; *firstReply=-1;
    if (!count) return 0;
    char history[1000][30]; int historyCount; copyUsedWords(history,&historyCount);
    for (int i = 0; i < count; i++) {
        BotMove move=candidates[i]; struct Cell saved=board[move.row][move.col];
        board[move.row][move.col].letter=move.letter; board[move.row][move.col].owner=2;
        if (move.points > 0) addUsedWordGlobal(move.word);
        int reply=referenceReply();
        if (i==0) *firstReply=reply;
        if (reply < *replyScore) {*result=move; *replyScore=reply;}
        board[move.row][move.col]=saved; restoreUsedWords(history,historyCount);
    }
    return 1;
}

static void assertSameMove(const BotMove* actual, const BotMove* expected) {
    require(actual->row == expected->row && actual->col == expected->col &&
        actual->letter == expected->letter && actual->points == expected->points &&
        strcmp(actual->word,expected->word)==0, "exact move fields, word and first-tie order");
}

static int checkHardAgainstReference(int observe) {
    BotMove expected, actual; int reply, firstReply, ties;
    int expectedFound=referenceHardMove(&expected,&reply,&firstReply,&ties);
    LiveSnapshot snapshot; captureLiveState(&snapshot);
    if (observe) startWatching();
    int found=findBestHardMove(&actual);
    if (observe) stopWatching();
    assertLiveState(&snapshot);
    require(found==expectedFound,"Hard legal-move availability");
    assertSameMove(&actual,&expected);
    return expectedFound ? reply : -1;
}

static void loadStrategyFixture(void) {
    FILE* file=fopen("hard_strategy_dictionary.txt","wb"); require(file!=NULL,"strategy fixture file");
    fputs("\xC0\xC1\xC2\n\xC3\xC4\xC5\n\xC0\xC1\xC2\xC6\n",file);
    fclose(file); freeDictionary(); loadDictionary("hard_strategy_dictionary.txt");
}

static void setupStrategyPosition(void) {
    resetPosition(); currentPlayer=2;
    board[0][0].letter=0xC0; board[0][1].letter=0xC1;
    board[4][0].letter=0xC3; board[4][1].letter=0xC4;
    addUsedWordGlobal("OLD"); addWordToPlayer(1,"OLD",3);
    playerScore=19; botScore=10; selectedRow=2; selectedCol=2;
}

static void testHardStrategy(const char* dictionaryFile) {
    loadStrategyFixture(); setupStrategyPosition();
    BotMove expected, actual; int reply, firstReply, ties;
    require(referenceHardMove(&expected,&reply,&firstReply,&ties),"strategy example has legal moves");
    require(expected.points==3 && firstReply==4 && reply==3 && ties==4,"equal bot scores with different player replies");
    require(strcmp(expected.word,"\xC3\xC4\xC5")==0,"Hard chooses GDE over ABV");
    require(checkHardAgainstReference(1)==3,"Hard minimizes next player score");
    require(observedSteps>0,"state observed inside actual search");
    startWatching();
    require(evaluateMove(0,2,0xC2,2,NULL)==3,"ordinary evaluation on private field");
    stopWatching();

    /* Exclusion must work even when the reply can rebuild the same word on a new path. */
    struct Cell privateBoard[5][5]; memcpy(privateBoard,board,sizeof(board));
    privateBoard[0][2].letter=0xC2; privateBoard[1][1].letter=0xC2;
    startWatching();
    require(findBestWordOnBoard(privateBoard,1,1,NULL,NULL)==3,"same word available without simulated exclusion");
    require(findBestWordOnBoard(privateBoard,1,1,"\xC0\xC1\xC2",NULL)==0,"simulated bot word cannot be reused");
    stopWatching();
    char output[30]="stale";
    require(findBestWordOnBoard(NULL,0,0,NULL,output)==0 && !output[0],"null private field");
    require(findBestHardMove(NULL)==0,"null move output");

    /* Actual Medium and Hard must now choose different letters/words in this position. */
    botDifficulty=DIFFICULTY_MEDIUM; botMakeMove();
    require(board[0][2].letter==0xC2 && botScore==13,"Medium chooses first immediate maximum");
    require(player2Words.count==1 && strcmp(player2Words.words[0],"\xC0\xC1\xC2")==0,"Medium records final ABV only");
    setupStrategyPosition();
    struct Cell before[5][5]; memcpy(before,board,sizeof(board));
    botDifficulty=DIFFICULTY_HARD; botMakeMove();
    int changed=0;
    for(int r=0;r<5;r++)for(int c=0;c<5;c++)if(memcmp(&before[r][c],&board[r][c],sizeof(struct Cell))!=0) {
        changed++; require(r==expected.row && c==expected.col && board[r][c].letter==expected.letter,"only chosen final cell changed");
    }
    require(changed==1 && botScore==13 && playerScore==19,"Hard commits one move and points once");
    require(player2Words.count==1 && strcmp(player2Words.words[0],expected.word)==0,"only final word visible after thinking");
    require(!isWordUsedGlobal("\xC0\xC1\xC2") && isWordUsedGlobal(expected.word) && getUsedWordsCount()==2,"rejected word absent from live history");
    require(player1Words.count==1 && strcmp(player1Words.words[0],"OLD")==0,"player list preserved");
    require(gameState==STATE_GAME && savedRecords==0,"no simulated game-over or record effects");

    setupStrategyPosition(); addUsedWordGlobal("\xC0\xC1\xC2");
    require(checkHardAgainstReference(0)>=0,"existing history respected");
    setupStrategyPosition();
    board[0][0].letter=0xC2; board[0][1].letter=0xC1; /* new A must use reverse dictionary path */
    checkHardAgainstReference(0);

    /* A four-point move must beat every defensive three-point move. */
    setupStrategyPosition(); board[0][2].letter=0xC2;
    require(findBestHardMove(&actual) && actual.points==4,"Hard never sacrifices immediate points");
    checkHardAgainstReference(0);
    resetPosition();
    for(int r=0;r<5;r++)for(int c=0;c<5;c++)board[r][c].letter='X';
    board[0][0].letter=0xC0; board[0][1].letter=0xC1; board[0][2].letter=0;
    require(referenceHardMove(&expected,&reply,&firstReply,&ties) && ties==1 && expected.points==3,
        "exactly one maximum-score move");
    checkHardAgainstReference(1);
    /* No scoring moves, all equal replies, final cell, no legal cells, empty field. */
    resetPosition(); board[2][2].letter=0xDF; checkHardAgainstReference(0);
    require(findBestHardMove(&actual) && actual.points==0,"zero-point candidates remain legal");
    resetPosition();
    for(int r=0;r<5;r++)for(int c=0;c<5;c++)board[r][c].letter='X';
    board[4][4].letter=0;
    currentPlayer=2; gameMode=MODE_PVE; playerScore=10; botScore=1;
    require(checkHardAgainstReference(1)==0,"last cell has no player reply");
    botDifficulty=DIFFICULTY_HARD; botMakeMove();
    require(board[4][4].letter!=0 && gameState==STATE_GAME_OVER && savedRecords==1,
        "only committed last move ends game and saves human record once");
    require(player2Words.count==0 && botScore==1,"zero-point final move adds no word or points");
    checkHardAgainstReference(0);
    resetPosition(); checkHardAgainstReference(0);

    /* Deterministic sparse positions and dictionaries exercise all tie-breaking branches. */
    FILE* file=fopen("hard_random_dictionary.txt","wb"); require(file!=NULL,"random strategy fixture");
    for(int i=0;i<55;i++) {
        int len=3+(int)(nextRandom()%3);
        for(int j=0;j<len;j++)fputc(0xC0+(int)(nextRandom()%5),file);
        fputc('\n',file);
    }
    fclose(file); freeDictionary(); loadDictionary("hard_random_dictionary.txt");
    for(int n=0;n<60;n++) {
        resetPosition(); currentPlayer=2;
        for(int i=0;i<6+n%3;i++) {
            int cell=(int)(nextRandom()%25);
            board[cell/5][cell%5].letter=(unsigned char)(0xC0+nextRandom()%5);
            board[cell/5][cell%5].owner=(int)(nextRandom()%3);
        }
        if(n%4==0) {
            char word[30];
            for(int r=0;r<5;r++)for(int c=0;c<5;c++)if(board[r][c].letter && referenceSearch(r,c,word))addUsedWordGlobal(word);
        }
        checkHardAgainstReference(0);
    }
    fprintf(stderr,"PASS Hard full-reply oracle: examples, boundaries and 60 random positions; observed %lu live-state checkpoints\n",observedSteps);

    freeDictionary(); loadDictionary(dictionaryFile); initGame(); gameState=STATE_GAME; savedRecords=0;
    for(int ply=0;ply<4;ply++) {
        clock_t started=clock();
        checkHardAgainstReference(0);
        double elapsed=1000.0*(double)(clock()-started)/CLOCKS_PER_SEC;
        fprintf(stderr,"PASS local dictionary position %d, Hard vs exhaustive oracle, combined elapsed %.1f ms\n",ply,elapsed);
        require(findBestHardMove(&actual),"local dictionary rollout has legal move");
        currentPlayer=2; placeRussianLetter(actual.row,actual.col,actual.letter);
        checkAndAddWordDirect(actual.row,actual.col,2);
    }
}

static void testVisitedPaths(void) {
    FILE* file = fopen("visited_paths_dictionary.txt", "wb");
    require(file != NULL, "visited-path fixture");
    fputs("AAA\nAAAAAAAA\nABCDEFGH\nABAC\n", file);
    fclose(file);
    freeDictionary(); loadDictionary("visited_paths_dictionary.txt");
    resetPosition();
    board[0][0].letter = board[0][1].letter = 'A';
    require(findBestWordContainingCell(0,0,NULL) == 0, "two cells cannot form AAA by revisiting");
    board[4][4].letter = 'A';
    require(findBestWordContainingCell(4,4,NULL) == 0, "isolated bottom-right cell is not a word");
    resetPosition();
    board[0][0].letter = 'A'; board[0][1].letter = 'B'; board[1][2].letter = 'C';
    require(findBestWordContainingCell(0,0,NULL) == 0, "ABAC requires two distinct A cells");
    board[1][1].letter = 'A';
    require(findBestWordContainingCell(1,1,NULL) == 4, "different paths may share cells independently");

    resetPosition();
    const int rows[] = {4,4,4,4,4,3,3,3};
    const int cols[] = {4,3,2,1,0,0,1,2};
    for (int i=0; i<8; i++) board[rows[i]][cols[i]].letter = "ABCDEFGH"[i];
    for (int i=0; i<8; i++) {
        char expected[30],actual[30];
        int points=referenceSearch(rows[i],cols[i],expected);
        require(points==8 && findBestWordContainingCell(rows[i],cols[i],actual)==points &&
            strcmp(expected,actual)==0, "eight-cell path crosses rows and includes cell 24");
    }

    resetPosition();
    for(int r=0;r<5;r++)for(int c=0;c<5;c++)board[r][c].letter='A';
    for(int used=0;used<2;used++) {
        if(used)addUsedWordGlobal("AAAAAAAA");
        for(int r=0;r<5;r++)for(int c=0;c<5;c++) {
            char expected[30],actual[30];
            int points=referenceSearch(r,c,expected);
            require(points==(used?3:8), "dense reference finds expected length");
            require(findBestWordContainingCell(r,c,actual)==points && strcmp(actual,expected)==0,
                "all 25 target cells agree with array-based reference");
        }
    }
    clearUsedWords();
    for(int r=0;r<5;r++)for(int c=0;c<5;c++)
        require(findBestWordOnBoard(board,r,c,"AAAAAAAA",NULL)==3,
            "simulated used word respected for every target cell");
    fprintf(stderr,"PASS visited paths: cycles, independent branches, all 25 cells and simulated history\n");
}

/* Old organization: the safe public evaluator copies the board for each trial. */
static int oldEnumeration(BotMove* best, BotMove* moves, int capacity, int allLetters) {
    static const unsigned char frequent[] = {0xC0,0xC5,0xC8,0xCE,0xD3,0xD2,0xCD,0xD1,0xD0,0xC2};
    const unsigned char* letters = allLetters ? strategyLetters : frequent;
    int count = 0, letterCount = allLetters ? 33 : 10;
    if (best) {memset(best,0,sizeof(*best)); best->row=best->col=-1; best->points=-1;}
    for (int r=0;r<5;r++) for (int c=0;c<5;c++) {
        if (board[r][c].letter || !referenceAdjacent(r,c)) continue;
        for (int k=0;k<letterCount;k++) {
            BotMove m={0}; m.row=r; m.col=c; m.letter=letters[k];
            m.points=evaluateMove(r,c,m.letter,2,m.word);
            if (best && m.points>best->points) *best=m;
            if (m.points>0 && count<capacity) moves[count++]=m;
        }
    }
    return count;
}

static unsigned long privateProbes=0, zeroPrivateProbes=0;
static int watchRestoredBase=0;

/* Called after EVERY trial by a test-only wrapper, including zero-point trials. */
void checkPrivatePositionAfterProbe(const struct Cell before[5][5],
    const struct Cell after[5][5], int points) {
    require(after != board, "trial always uses a private field");
    require(memcmp(before,after,sizeof(board))==0,
        "every trial restores full private field including owner and isFixed");
    privateProbes++;
    if (!points) zeroPrivateProbes++;
    if (watchRestoredBase) require(memcmp(after,watchedState.cells,sizeof(board))==0,
        "Medium/Easy private base restored after each trial");
    checkLiveStateDuringSearch();
}

extern int testEvaluateMoveOnBoard(struct Cell p[5][5],int r,int c,
    unsigned char letter,int player,char* word);

static void compareEnumerations(void) {
    BotMove expected,actual,expectedList[825],actualList[825];
    int count=oldEnumeration(&expected,expectedList,825,1);
    startWatching(); watchRestoredBase=1;
    int found=findBestMediumMove(&actual);
    require(found==(expected.row!=-1),"Medium move availability before/after");
    assertSameMove(&actual,&expected);
    const int limits[]={0,1,3,500,825};
    for (int j=0;j<5;j++) {
        int cap=limits[j], n=findAllMoves(actualList,cap,1);
        require(n==(count<cap?count:cap),"Easy candidate count and cap before/after");
        for (int k=0;k<n;k++) assertSameMove(&actualList[k],&expectedList[k]);
    }
    require(findAllMoves(NULL,0,1)==0,"zero capacity does not access output");
    require(findAllMoves(NULL,-1,1)==0,"negative capacity preserves empty result");
    require(findBestMediumMove(NULL)==0,"nullable Medium output");
    watchRestoredBase=0; stopWatching();

    count=oldEnumeration(NULL,expectedList,825,0);
    startWatching(); watchRestoredBase=1;
    int n=findAllMoves(actualList,825,0);
    require(n==count,"frequent-letter candidates before/after");
    for(int k=0;k<n;k++) assertSameMove(&actualList[k],&expectedList[k]);
    watchRestoredBase=0; stopWatching();
}

static void testBoardCopyHoisting(const char* dictionaryFile) {
    loadStrategyFixture(); setupStrategyPosition();
    /* Empty cells can carry metadata: restoring just letter is insufficient. */
    for(int r=0;r<5;r++)for(int c=0;c<5;c++) {
        board[r][c].owner=10+r*5+c; board[r][c].isFixed=(r+c)%3;
    }
    currentInputLetter='Z'; askingName=1; nameInputLen=3;
    strcpy(playerName,"tester"); strcpy(nameInput,"abc");
    compareEnumerations();
    addUsedWordGlobal("\xC0\xC1\xC2"); compareEnumerations();
    addUsedWordGlobal("\xC3\xC4\xC5"); compareEnumerations();

    struct Cell privateBoard[5][5]; memcpy(privateBoard,board,sizeof(board));
    privateBoard[0][0].owner=55; privateBoard[0][0].isFixed=9;
    char word[30]="stale";
    startWatching();
    require(testEvaluateMoveOnBoard(privateBoard,0,2,0xC2,2,word)==0 && !word[0],
        "used-word zero trial restores private cell");
    require(testEvaluateMoveOnBoard(privateBoard,-1,2,0xC2,2,word)==0 && !word[0],
        "invalid coordinate leaves position intact");
    require(testEvaluateMoveOnBoard(privateBoard,0,2,0,2,word)==0,
        "zero letter leaves position intact");
    stopWatching();
    clearUsedWords();
    startWatching();
    require(testEvaluateMoveOnBoard(privateBoard,0,2,0xC2,2,word)==3,
        "positive trial restores private cell");
    stopWatching();
    require(privateBoard[0][0].owner==55 && privateBoard[0][0].isFixed==9,
        "private position is not replaced with live position");

    for(int n=0;n<45;n++) {
        resetPosition(); currentPlayer=2;
        for(int i=0;i<5+n%12;i++) {
            int cell=(int)(nextRandom()%25);
            board[cell/5][cell%5].letter=(unsigned char)(0xC0+nextRandom()%8);
        }
        for(int r=0;r<5;r++)for(int c=0;c<5;c++) {
            board[r][c].owner=(int)(nextRandom()%5);
            board[r][c].isFixed=(int)(nextRandom()%3);
        }
        if(n%2) addUsedWordGlobal("\xC0\xC1\xC2");
        compareEnumerations();
    }
    resetPosition(); compareEnumerations(); /* Empty board: no legal adjacency. */
    for(int r=0;r<5;r++)for(int c=0;c<5;c++)board[r][c].letter='X';
    compareEnumerations(); /* Full board: no moves. */

    for(int difficulty=DIFFICULTY_MEDIUM;difficulty<=DIFFICULTY_HARD;difficulty++) {
        botDifficulty=(enum BotDifficulty)difficulty;
        LiveSnapshot before; captureLiveState(&before);
        botMakeMove(); assertLiveState(&before);
        board[4][4].letter=0; currentPlayer=2; gameMode=MODE_PVE;
        playerScore=10; botScore=1; gameState=STATE_GAME; savedRecords=0;
        botMakeMove();
        require(board[4][4].letter && gameState==STATE_GAME_OVER && savedRecords==1,
            "Medium/Hard final zero move applied once and game ended once");
        require(botScore==1 && player2Words.count==0,
            "zero final move adds no word or score");
    }

    freeDictionary(); loadDictionary(dictionaryFile); initGame(); gameState=STATE_GAME;
    for(int n=0;n<12;n++) {
        compareEnumerations();
        BotMove m; require(findBestHardMove(&m),"real corpus has next move");
        board[m.row][m.col].letter=m.letter; board[m.row][m.col].owner=2;
        if(m.points) addUsedWordGlobal(m.word);
    }
    require(privateProbes>0 && zeroPrivateProbes>0,"restoration includes zero trials");
    fprintf(stderr,"PASS board copy hoisting: Medium and ordered Easy candidates; 45 random, boundary and 12 local positions; %lu private restorations (%lu zero), %lu live checkpoints\n",
        privateProbes,zeroPrivateProbes,observedSteps);
}

static void checkStringResult(int r,int c,int points,const char* expected,const char* excluded) {
    char guarded[32]; memset(guarded,0x55,sizeof(guarded));
    LiveSnapshot live; captureLiveState(&live);
    startWatching();
    int actual=findBestWordOnBoard(board,r,c,excluded,guarded+1);
    require(actual==points && strcmp(guarded+1,expected)==0,"exact string and score");
    require(guarded[0]==0x55 && guarded[31]==0x55,"output buffer guards intact");
    require(findBestWordOnBoard(board,r,c,excluded,NULL)==points,"score-only string search");
    stopWatching(); assertLiveState(&live);
}

static void testStringCopies(void) {
    loadFixture(); resetPosition();
    board[0][0].letter='A';board[0][1].letter='B';board[0][2].letter='C';
    checkStringResult(0,1,3,"ABC",NULL);
    checkStringResult(0,1,3,"CBA","ABC");
    addUsedWordGlobal("ABC");checkStringResult(0,1,3,"CBA",NULL);
    checkStringResult(0,1,0,"","CBA");
    addUsedWordGlobal("CBA");checkStringResult(0,1,0,"",NULL);
    resetPosition();board[0][0].letter='A';board[0][1].letter='B';board[0][2].letter='A';
    checkStringResult(0,1,3,"ABA",NULL);checkStringResult(0,1,0,"","ABA");
    resetPosition();board[0][0].letter=0xA8;board[0][1].letter=0xC6;board[0][2].letter=0xC8;
    checkStringResult(0,1,3,"\xA8\xC6\xC8",NULL);
    FILE* file=fopen("string_lengths.txt","wb");require(file!=NULL,"string fixture file");
    for(int n=3;n<=8;n++){for(int k=0;k<n;k++)fputc('A'+k,file);fputc('\n',file);}
    fputs("HGFEDCBA\n",file);fclose(file);freeDictionary();loadDictionary("string_lengths.txt");
    static const int path[8][2]={{0,0},{0,1},{0,2},{0,3},{0,4},{1,4},{1,3},{1,2}};
    for(int len=3;len<=8;len++) {
        resetPosition();char word[30];
        for(int k=0;k<len;k++){board[path[k][0]][path[k][1]].letter=(unsigned char)('A'+k);word[k]=(char)('A'+k);}
        word[len]=0;
        for(int k=0;k<len;k++)checkStringResult(path[k][0],path[k][1],len,word,NULL);
    }
    checkStringResult(1,2,8,"HGFEDCBA","ABCDEFGH");
    addUsedWordGlobal("ABCDEFGH");checkStringResult(1,2,8,"HGFEDCBA",NULL);
    checkStringResult(1,2,0,"","HGFEDCBA");
    fprintf(stderr,"PASS string copies: lengths 3..8, direct/reverse tie, excluded direct with available reverse, palindrome, CP1251/Yo, nullable output and guards\n");
}

static void checkCellMasks(const struct Cell p[5][5]) {
    BoardCellMask occupied=0,legal=0;
    for(int r=0;r<5;r++)for(int c=0;c<5;c++) {
        if(p[r][c].letter) occupied|=UINT32_C(1)<<(r*5+c);
        else if((r>0&&p[r-1][c].letter)||(r<4&&p[r+1][c].letter)||
            (c>0&&p[r][c-1].letter)||(c<4&&p[r][c+1].letter))
            legal|=UINT32_C(1)<<(r*5+c);
    }
    require(boardOccupiedMask(p)==occupied,"occupied mask reads supplied position");
    require(boardLegalCellMask(p)==legal,"legal mask equals coordinate oracle");
    require(boardLegalMaskFromOccupied(occupied|UINT32_C(0xfe000000))==legal,
        "outside bits are ignored by geometry");
    BoardCellMask a=occupied,b=legal;
    for(int i=0;i<25;i++) {
        if(occupied&(UINT32_C(1)<<i)) require(boardTakeFirstCell(&a)==i,"occupied row-major order");
        if(legal&(UINT32_C(1)<<i)) require(boardTakeFirstCell(&b)==i,"legal row-major order");
    }
    require(a==0&&b==0,"iteration consumes exactly all cells");
    require(boardTakeFirstCell(&a)==-1 && a==0,"empty scan returns -1 without mutation");
}

static void testCellMasks(void) {
    struct Cell p[5][5],before[5][5];
    resetPosition();board[4][4].letter='Z';
    LiveSnapshot live;captureLiveState(&live);
    memset(p,0,sizeof(p));checkCellMasks(p);
    for(int i=0;i<25;i++)for(int j=0;j<25;j++) {
        memset(p,0,sizeof(p));p[i/5][i%5].letter='A';p[j/5][j%5].letter=0xA8;
        checkCellMasks(p);
    }
    unsigned random=0x194721u;
    for(int n=0;n<10000;n++) {
        for(int i=0;i<25;i++) {
            random=random*1664525u+1013904223u;
            p[i/5][i%5].letter=(random>>28)>7 ? (unsigned char)(0xC0+random%32):0;
            p[i/5][i%5].owner=(int)(random%7);p[i/5][i%5].isFixed=(int)(random%3);
        }
        memcpy(before,p,sizeof(p));checkCellMasks(p);
        require(memcmp(before,p,sizeof(p))==0,"mask construction preserves all Cell fields");
    }
    for(int i=0;i<25;i++)p[i/5][i%5].letter='X';
    checkCellMasks(p);require(boardLegalCellMask(p)==0,"full board no legal cells");
    for(int i=0;i<25;i++){
        p[i/5][i%5].letter=0;checkCellMasks(p);p[i/5][i%5].letter='X';
    }
    BoardCellMask highest=UINT32_C(1)<<31;
    require(boardTakeFirstCell(&highest)==31 && highest==0,"32-bit high-bit intrinsic boundary");
    assertLiveState(&live);
    fprintf(stderr,"PASS cell masks: 625 pairs, 10000 seeded positions, wrap boundaries, full/empty/last cell, metadata and row-major order\n");
}

extern unsigned long long verifyAllDictionaryTransitions(void);
extern void failDictionaryAllocationAfter(long countdown);

static DictionaryNodeId nodeFor(const char* word) {
    DictionaryNodeId node=dictionaryRoot(0);
    for(int i=0;word[i];i++)node=dictionaryNext(node,(unsigned char)word[i]);
    return node;
}
static void testPackedDictionary(const char* dictionaryFile) {
    unsigned long long comparisons=0;
    const int widths[]={0,1,15,16,17,31,32,33,252};
    for(int n=0;n<9;n++) {
        FILE* file=fopen("packed_children.txt","wb");require(file!=NULL,"packed fixture file");
        int written=0;
        for(int byte=1;byte<256 && written<widths[n];byte++) {
            /* Newline/CR delimit records; Ctrl-Z terminates Windows text input. */
            if(byte==10||byte==13||byte==26)continue;
            fputc(byte,file);fputs("QR\n",file);written++;
        }
        fclose(file);freeDictionary();loadDictionary("packed_children.txt");
        for(int byte=0;byte<256;byte++) {
            DictionaryNodeId node=dictionaryNext(dictionaryRoot(0),(unsigned char)byte);
            if(node){node=dictionaryNext(node,'Q');node=dictionaryNext(node,'R');require(dictionaryIsWord(node),"every wide child reaches its terminal");}
        }
        unsigned long long count=verifyAllDictionaryTransitions();
        require(count>0,"all bytes at all nodes match linked oracle");comparisons+=count;
        require(dictionaryNext(0,'Q')==0 && dictionaryNext((DictionaryNodeId)-1,'Q')==0,
            "invalid IDs are safe");
    }
    loadFixture(); /* Includes direct/reverse words, palindrome, hyphen and Yo. */
    DictionaryNodeId abc=nodeFor("ABC");
    require(abc!=0&&dictionaryIsWord(abc),"capture persistent ID");
    FILE* file=fopen("packed_append.txt","wb");require(file!=NULL,"append fixture");
    fputs("ZZZZZZZZ\nYYYYYYYY\n",file);fclose(file);
    int failures=0,loaded=0;
    for(long fail=0;fail<16;fail++) {
        failDictionaryAllocationAfter(fail);loadDictionary("packed_append.txt");
        failDictionaryAllocationAfter(-1);
        require(nodeFor("ABC")==abc && dictionaryIsWord(abc),"old ID survives failed or successful reload");
        if(isWordInDictionary("ZZZZZZZZ")){loaded=1;break;}
        failures++;
        require(!isWordInDictionary("YYYYYYYY"),"failed reload publishes no partial words");
        unsigned long long count=verifyAllDictionaryTransitions();
        require(count>0,"failed reload retains old transitions");comparisons+=count;
    }
    require(loaded && failures>=1,"allocation failure injection and successful retry");
    require(isWordInDictionary("YYYYYYYY"),"successful additive load publishes both words");
    loadDictionary("packed_missing_no_such_file.txt");
    require(nodeFor("ABC")==abc && isWordInDictionary("ZZZZZZZZ"),"missing file retains dictionary");
    freeDictionary();loadDictionary(dictionaryFile);
    unsigned long long local=verifyAllDictionaryTransitions();
    require(local>0,"all local-dictionary nodes and all 256 transition bytes");comparisons+=local;
    freeDictionary();freeDictionary();
    require(dictionaryRoot(0)==0 && dictionaryNext(1,'A')==0 && !dictionaryIsWord(1),"repeated free clears every index");
    fprintf(stderr,"PASS packed trie: widths 0/1/15/16/17/31/32/33/252; %llu linked-oracle transitions (%llu local); %d allocation failures rolled back; persistent IDs and free\n",comparisons,local,failures);
}

int main(int argc, char** argv) {
    require(argc == 2, "dictionary path argument");
    testDictionary(argv[1]);
    testFreshEvaluations();
    testCommonSearch(argv[1]);
    testBotModes();
    testVisitedPaths();
    testHardStrategy(argv[1]);
    testBoardCopyHoisting(argv[1]);
    testStringCopies();
    testCellMasks();
    testPackedDictionary(argv[1]);
    freeDictionary();
    fprintf(stderr, "PASS assertions=%d\n", assertions);
    return 0;
}
