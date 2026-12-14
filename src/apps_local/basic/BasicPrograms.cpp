#include "BasicPrograms.h"

namespace basic {

// -- GUESS: the number guessing game. INPUT, IF, GOTO, VAL-free. ------------

static const char kGuess[] =
    "10 REM GUESS A NUMBER BETWEEN 1 AND 100\n"
    "20 N = INT(RND(1)*100) + 1\n"
    "30 T = 0\n"
    "40 PRINT \"I AM THINKING OF A NUMBER 1-100\"\n"
    "50 INPUT \"YOUR GUESS\"; G\n"
    "60 T = T + 1\n"
    "70 IF G = N THEN 110\n"
    "80 IF G < N THEN PRINT \"TOO LOW\" : GOTO 50\n"
    "90 PRINT \"TOO HIGH\"\n"
    "100 GOTO 50\n"
    "110 PRINT \"YOU GOT IT IN\"; T; \"TRIES\"\n"
    "120 END\n";

// -- DICE: roll two dice, chase a target total. RND, ON..GOTO. --------------

static const char kDice[] =
    "10 REM FIRST TO 20 WINS\n"
    "20 P = 0\n"
    "30 PRINT \"ROLL...\"\n"
    "40 D = INT(RND(1)*6) + 1\n"
    "50 E = INT(RND(1)*6) + 1\n"
    "60 PRINT \"YOU ROLL\"; D; \"AND\"; E\n"
    "70 P = P + D + E\n"
    "80 PRINT \"TOTAL\"; P\n"
    "90 IF P >= 20 THEN 130\n"
    "100 INPUT \"ROLL AGAIN? (Y/N)\"; A$\n"
    "110 IF A$ = \"N\" THEN 150\n"
    "120 GOTO 30\n"
    "130 PRINT \"YOU WIN!\"\n"
    "140 GOTO 160\n"
    "150 PRINT \"BANKED AT\"; P\n"
    "160 END\n";

// -- TIMES: a times table drill. FOR/NEXT, nested loops. --------------------

static const char kTimes[] =
    "10 REM TIMES TABLE PRACTICE\n"
    "20 INPUT \"WHICH TABLE\"; T\n"
    "30 S = 0\n"
    "40 FOR I = 1 TO 10\n"
    "50 PRINT T; \"X\"; I; \"=\";\n"
    "60 INPUT A\n"
    "70 IF A = T*I THEN S = S + 1 : GOTO 90\n"
    "80 PRINT \"NO, IT IS\"; T*I\n"
    "90 NEXT I\n"
    "100 PRINT \"SCORE\"; S; \"OF 10\"\n"
    "110 END\n";

// -- PRIMES: sieve with a DIM array and GOSUB. ------------------------------

static const char kPrimes[] =
    "10 REM PRIMES BELOW 100 BY SIEVE\n"
    "20 DIM F(100)\n"
    "30 FOR I = 2 TO 100\n"
    "40 IF F(I) = 1 THEN 90\n"
    "50 GOSUB 200\n"
    "60 FOR J = I TO 100 STEP I\n"
    "70 F(J) = 1\n"
    "80 NEXT J\n"
    "90 NEXT I\n"
    "100 PRINT \"DONE\"\n"
    "110 END\n"
    "200 REM PRINT ONE PRIME\n"
    "210 PRINT I;\n"
    "220 RETURN\n";

static const DemoProgram kDemos[] = {
    {"GUESS", "GUESS", kGuess},
    {"DICE", "DICE", kDice},
    {"TIMES", "TIMES TABLE", kTimes},
    {"PRIMES", "PRIMES", kPrimes},
};

int demoCount() { return sizeof(kDemos) / sizeof(kDemos[0]); }

const DemoProgram& demoAt(int i) { return kDemos[i]; }

}  // namespace basic
