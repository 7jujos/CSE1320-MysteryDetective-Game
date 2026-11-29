/*
 * ============================================================
 *  THE MYSTERY DETECTIVE
 *  CSE Group Project - a text-based mystery game in C
 * ============================================================
 *
 *  Build:  gcc -Wall -Wextra -std=c99 -o detective mystery_detective.c
 *  Run:    ./detective          (Windows: detective.exe)
 *  Test:   add -DDEBUG_ANSWER to the gcc line to print the solution
 *          at the start of each case (for testing only).
 *
 *  How the game works
 *  ------------------
 *  A theft has happened at Ravenwood Manor. At the start of each case the
 *  computer secretly and randomly picks:
 *      - the THIEF    (one of 6 suspects)
 *      - the LOCATION (one of 6 rooms)
 *      - the OBJECT   (one of 6 tools used in the crime)
 *  The player has a limited number of investigations (set by difficulty).
 *  Each one gives a clue that clears suspects, rooms or objects, or reveals
 *  a physical trait of the thief. Then the player makes an accusation
 *  (up to 3 tries). Points depend on how few clues and attempts were used.
 *  Results can be saved to a file and viewed later.
 *
 *  Required concepts and where they appear
 *  ---------------------------------------
 *  Classes/methods ... C has no "class" keyword, so we use the standard C
 *                      pattern: the Game struct holds the data (fields) and
 *                      function pointers inside it act as its methods,
 *                      called like  game.search(&game, room).
 *  User-defined types  typedef struct (Suspect, Location, Item, Mystery,
 *                      Notebook, CaseRecord, Game) and typedef enum
 *                      (Status, Alibi, Difficulty, TraitType).
 *  Arrays ............ data tables of suspects/rooms/objects, notebook arrays.
 *  Loops ............. game loop, menus, input retry loops, file reading.
 *  Conditionals ...... clue logic, menu handling, scoring.
 *  Random numbers .... rand()/srand() pick the mystery, clues and dialogue.
 *  Files ............. results appended to / read from detective_records.txt
 *  Input validation .. every input is read with fgets and checked (range,
 *                      non-numbers, blank lines, overlong lines, end of input).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

/* ----------------------------- constants ----------------------------- */

#define NUM_SUSPECTS     6
#define NUM_LOCATIONS    6
#define NUM_ITEMS        6
#define NUM_TRAITS       3
#define NUM_CASES        4
#define MAX_ACCUSATIONS  3
#define NAME_LEN         32
#define LINE_LEN         128
#define HISTORY_FILE     "detective_records.txt"

/* ------------------------ user-defined data types -------------------- */

typedef enum { UNKNOWN, CLEARED, CONFIRMED } Status;
typedef enum { ALIBI_UNCHECKED, ALIBI_VERIFIED, ALIBI_NONE } Alibi;
typedef enum { EASY = 1, NORMAL = 2, HARD = 3 } Difficulty;
typedef enum { TRAIT_HAIR, TRAIT_HAND, TRAIT_HEIGHT } TraitType;

typedef struct {
    const char *name;
    const char *role;
    const char *hair;    /* grey / red / black */
    const char *hand;    /* left / right       */
    const char *height;  /* tall / short       */
} Suspect;

typedef struct {
    const char *name;
    const char *crime_scene_clue;  /* shown if this is where it happened */
} Location;

typedef struct {
    const char *name;
    const char *used_clue;         /* shown if this is the object used */
} Item;

typedef struct {
    const char *title;
    const char *stolen;
} CaseStory;

/* The secret answer, chosen randomly at the start of each case. */
typedef struct {
    int culprit;
    int location;
    int item;
    int red_herring;               /* an innocent suspect with no alibi */
    int story;
    int case_number;
    TraitType trait_order[NUM_TRAITS];
} Mystery;

/* Everything the detective has learned so far. */
typedef struct {
    Status suspects[NUM_SUSPECTS];
    Status locations[NUM_LOCATIONS];
    Status items[NUM_ITEMS];
    Alibi  alibi[NUM_SUSPECTS];
    int    searched[NUM_LOCATIONS];
    int    examined[NUM_ITEMS];
    int    trait_known[NUM_TRAITS];
} Notebook;

/* One line in the saved records file. */
typedef struct {
    char name[NAME_LEN];
    char date[20];
    int  case_number;
    int  difficulty;
    int  solved;
    int  score;
    int  clues_used;
    int  accusations;
} CaseRecord;

/* The "class": data fields plus methods (function pointers). */
typedef struct Game Game;
struct Game {
    char       detective[NAME_LEN];
    Difficulty difficulty;
    Mystery    mystery;
    Notebook   notes;
    int        investigations_max;
    int        investigations_left;
    int        accusations_made;
    int        solved;
    int        finished;

    /* methods */
    int  (*interview)(Game *self, int suspect);
    int  (*search)(Game *self, int location);
    int  (*examine)(Game *self, int item);
    int  (*forensics)(Game *self);
    int  (*accuse)(Game *self, int suspect, int location, int item);
    int  (*score)(const Game *self);
    void (*show_notebook)(const Game *self);
};

/* ------------------------------ game data ---------------------------- */

/* Every suspect has a unique combination of the three traits,
   so forensic clues can always narrow the field down. */
static const Suspect SUSPECTS[NUM_SUSPECTS] = {
    { "Colonel Ashford",    "retired army officer",  "grey",  "right", "tall"  },
    { "Vivian Sterling",    "jazz singer",           "red",   "left",  "short" },
    { "Dr. Edgar Thorne",   "family physician",      "black", "left",  "tall"  },
    { "Lady Margaret Hale", "lady of the house",     "grey",  "left",  "short" },
    { "Felix Monroe",       "chauffeur",             "black", "right", "short" },
    { "Rosa Delgado",       "head cook",             "red",   "right", "tall"  }
};

static const Location LOCATIONS[NUM_LOCATIONS] = {
    { "Library",      "A shelf has been pulled from the wall, and a hidden safe behind it hangs open." },
    { "Ballroom",     "Glass from the display case crunches under your shoes near the grand piano." },
    { "Conservatory", "Muddy prints cross the tiles and stop at an empty pedestal among the ferns." },
    { "Wine Cellar",  "A rack has been shoved aside, revealing a scraped-open lockbox." },
    { "Study",        "The desk drawer has been forced and papers are scattered everywhere." },
    { "Kitchen",      "The pantry door hangs off one hinge, and the strongbox inside is empty." }
};

static const Item ITEMS[NUM_ITEMS] = {
    { "crowbar",      "Its tip has flecks of the same green paint as the forced lock." },
    { "lockpick set", "Two picks are freshly bent, as if they were used in a hurry." },
    { "silk gloves",  "The fingertips are dusted with the powder from the safe's dial." },
    { "glass cutter", "Tiny shards of display glass are still stuck in the wheel." },
    { "brass key",    "It was copied recently - the edges are still sharp and bright." },
    { "pocket knife", "The blade is chipped exactly where it would have pried the latch." }
};

static const CaseStory STORIES[NUM_CASES] = {
    { "The Case of the Midnight Sapphire", "the Midnight Sapphire"      },
    { "The Case of the Missing Will",      "Lord Ravenwood's last will" },
    { "The Case of the Golden Pocketwatch","the golden pocketwatch"     },
    { "The Case of the Silent Painting",   "a priceless oil painting"   }
};

static const char *NERVOUS_LINES[] = {
    "\"I was alone in my room all night. No, nobody saw me.\"",
    "\"Why does it matter where I was? I had nothing to do with it!\"",
    "\"I... went for a walk. Alone. In the garden. It was a nice night.\"",
    "\"I really don't remember. I'd had a little too much brandy.\""
};
#define NUM_NERVOUS (int)(sizeof(NERVOUS_LINES) / sizeof(NERVOUS_LINES[0]))

static const char *DIFFICULTY_NAMES[] = { "", "Easy", "Normal", "Hard" };
static const int   DIFFICULTY_INVESTIGATIONS[] = { 0, 12, 8, 6 };

/* -------------------------- input validation ------------------------- */

/* Reads one line safely. Rejects lines that are too long.
   Exits cleanly if input ends (Ctrl+D / Ctrl+Z). */
static int read_line(char *buf, size_t size)
{
    fflush(stdout);                        /* make sure the prompt is visible */
    if (fgets(buf, (int)size, stdin) == NULL) {
        printf("\nInput closed. Case files locked. Goodbye, detective.\n");
        exit(0);
    }
    char *nl = strchr(buf, '\n');
    if (nl == NULL) {                      /* line was too long */
        int c;
        while ((c = getchar()) != '\n' && c != EOF) { }
        return 0;
    }
    *nl = '\0';
    return 1;
}

static void trim(char *s)
{
    char *start = s;
    while (isspace((unsigned char)*start)) start++;
    if (start != s) memmove(s, start, strlen(start) + 1);
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
}

/* Keeps asking until the user types a whole number in [min, max]. */
static int read_int(const char *prompt, int min, int max)
{
    char buf[LINE_LEN];
    for (;;) {
        printf("%s", prompt);
        if (!read_line(buf, sizeof buf)) {
            printf("  That input is too long. Try again.\n");
            continue;
        }
        trim(buf);
        if (buf[0] == '\0') {
            printf("  Please type a number.\n");
            continue;
        }
        char *end;
        long value = strtol(buf, &end, 10);
        if (*end != '\0') {
            printf("  \"%s\" isn't a number. Enter a number from %d to %d.\n", buf, min, max);
        } else if (value < min || value > max) {
            printf("  Out of range. Enter a number from %d to %d.\n", min, max);
        } else {
            return (int)value;
        }
    }
}

static int read_yes_no(const char *prompt)
{
    char buf[LINE_LEN];
    for (;;) {
        printf("%s", prompt);
        if (!read_line(buf, sizeof buf)) {
            printf("  Please answer y or n.\n");
            continue;
        }
        trim(buf);
        if (buf[0] != '\0' && buf[1] == '\0') {
            char c = (char)tolower((unsigned char)buf[0]);
            if (c == 'y') return 1;
            if (c == 'n') return 0;
        }
        if (strcmp(buf, "yes") == 0 || strcmp(buf, "YES") == 0 || strcmp(buf, "Yes") == 0) return 1;
        if (strcmp(buf, "no") == 0 || strcmp(buf, "NO") == 0 || strcmp(buf, "No") == 0) return 0;
        printf("  Please answer y or n.\n");
    }
}

/* Names can't be blank, too long, or contain '|' (the file separator). */
static void read_name(char *name, size_t size)
{
    char buf[LINE_LEN];
    for (;;) {
        printf("Enter your detective name: ");
        if (!read_line(buf, sizeof buf)) {
            printf("  That name is too long.\n");
            continue;
        }
        trim(buf);
        if (buf[0] == '\0') {
            printf("  Every detective needs a name.\n");
        } else if (strlen(buf) >= size) {
            printf("  Please keep it under %d characters.\n", (int)size - 1);
        } else if (strchr(buf, '|') != NULL) {
            printf("  Names can't contain the '|' character.\n");
        } else {
            strcpy(name, buf);
            return;
        }
    }
}

static void press_enter(void)
{
    char buf[LINE_LEN];
    printf("\n(Press Enter to continue)");
    read_line(buf, sizeof buf);
}

/* --------------------------- helper functions ------------------------ */

/* Clears one random entry that is still UNKNOWN and isn't the answer.
   Returns the index cleared, or -1 if there was nothing left to clear. */
static int clear_random(Status arr[], int n, int answer)
{
    int pool[NUM_SUSPECTS + NUM_LOCATIONS + NUM_ITEMS];
    int count = 0;
    for (int i = 0; i < n; i++) {
        if (i != answer && arr[i] == UNKNOWN) pool[count++] = i;
    }
    if (count == 0) return -1;
    int pick = pool[rand() % count];
    arr[pick] = CLEARED;
    return pick;
}

static void confirm_one(Status arr[], int n, int answer)
{
    for (int i = 0; i < n; i++) arr[i] = (i == answer) ? CONFIRMED : CLEARED;
}

/* Reveals the next unknown trait of the thief. Returns it, or -1. */
static int reveal_next_trait(Game *g)
{
    for (int i = 0; i < NUM_TRAITS; i++) {
        int t = g->mystery.trait_order[i];
        if (!g->notes.trait_known[t]) {
            g->notes.trait_known[t] = 1;
            return t;
        }
    }
    return -1;
}

static void print_trait(const Game *g, int trait)
{
    const Suspect *thief = &SUSPECTS[g->mystery.culprit];
    switch (trait) {
    case TRAIT_HAIR:   printf("   -> The thief has %s hair.\n", thief->hair);      break;
    case TRAIT_HAND:   printf("   -> The thief is %s-handed.\n", thief->hand);     break;
    case TRAIT_HEIGHT: printf("   -> The thief is %s.\n", thief->height);          break;
    default: break;
    }
}

/* Does this suspect match every trait found so far? */
static int suspect_fits(const Game *g, int s)
{
    const Suspect *thief = &SUSPECTS[g->mystery.culprit];
    const Suspect *p = &SUSPECTS[s];
    if (g->notes.trait_known[TRAIT_HAIR]   && strcmp(p->hair, thief->hair) != 0)     return 0;
    if (g->notes.trait_known[TRAIT_HAND]   && strcmp(p->hand, thief->hand) != 0)     return 0;
    if (g->notes.trait_known[TRAIT_HEIGHT] && strcmp(p->height, thief->height) != 0) return 0;
    return 1;
}

static const char *status_tag(Status s)
{
    switch (s) {
    case CLEARED:   return "cleared";
    case CONFIRMED: return "CONFIRMED";
    default:        return "?";
    }
}

/* ------------------------------- methods ----------------------------- */

static int game_interview(Game *g, int s)
{
    const Suspect *p = &SUSPECTS[s];
    if (g->notes.alibi[s] != ALIBI_UNCHECKED) {
        printf("\nYou've already interviewed %s. (No investigation used.)\n", p->name);
        return 0;
    }
    g->investigations_left--;
    printf("\nYou sit down with %s, the %s.\n", p->name, p->role);

    if (s == g->mystery.culprit || s == g->mystery.red_herring) {
        g->notes.alibi[s] = ALIBI_NONE;
        printf("   %s\n", NERVOUS_LINES[rand() % NUM_NERVOUS]);
        printf("   -> Nobody can confirm where %s was. Still a suspect.\n", p->name);
        return 1;
    }

    g->notes.alibi[s] = ALIBI_VERIFIED;
    g->notes.suspects[s] = CLEARED;
    int loc = clear_random(g->notes.locations, NUM_LOCATIONS, g->mystery.location);
    if (loc >= 0) {
        printf("   %s spent the whole evening in the %s, and three guests confirm it.\n",
               p->name, LOCATIONS[loc].name);
        printf("   Nothing unusual happened in there all night.\n");
        printf("   -> %s is cleared.\n   -> The %s is cleared.\n", p->name, LOCATIONS[loc].name);
        return 1;
    }
    int it = clear_random(g->notes.items, NUM_ITEMS, g->mystery.item);
    printf("   %s's alibi checks out.\n", p->name);
    if (it >= 0) {
        printf("   They also noticed the %s untouched in its usual spot after midnight.\n",
               ITEMS[it].name);
        printf("   -> %s is cleared.\n   -> The %s is cleared.\n", p->name, ITEMS[it].name);
    } else {
        printf("   -> %s is cleared.\n", p->name);
    }
    return 1;
}

static int game_search(Game *g, int l)
{
    if (g->notes.searched[l]) {
        printf("\nYou've already searched the %s. (No investigation used.)\n", LOCATIONS[l].name);
        return 0;
    }
    g->notes.searched[l] = 1;
    g->investigations_left--;
    printf("\nYou search the %s from top to bottom...\n", LOCATIONS[l].name);

    if (l == g->mystery.location) {
        confirm_one(g->notes.locations, NUM_LOCATIONS, l);
        printf("   %s\n", LOCATIONS[l].crime_scene_clue);
        printf("   -> This is the scene of the crime!\n");
        int t = reveal_next_trait(g);
        if (t >= 0) {
            printf("   The thief left something behind:\n");
            print_trait(g, t);
        }
        return 1;
    }

    g->notes.locations[l] = CLEARED;
    printf("   Everything is in its place. The thief was never here.\n");
    printf("   -> The %s is cleared.\n", LOCATIONS[l].name);
    int it = clear_random(g->notes.items, NUM_ITEMS, g->mystery.item);
    if (it >= 0) {
        printf("   You spot the %s sitting undisturbed under a layer of dust.\n", ITEMS[it].name);
        printf("   -> The %s is cleared.\n", ITEMS[it].name);
    }
    return 1;
}

static int game_examine(Game *g, int i)
{
    if (g->notes.examined[i]) {
        printf("\nYou've already examined the %s. (No investigation used.)\n", ITEMS[i].name);
        return 0;
    }
    g->notes.examined[i] = 1;
    g->investigations_left--;
    printf("\nYou examine the %s under your magnifying glass...\n", ITEMS[i].name);

    if (i == g->mystery.item) {
        confirm_one(g->notes.items, NUM_ITEMS, i);
        printf("   %s\n", ITEMS[i].used_clue);
        printf("   -> This is what the thief used!\n");
        int t = reveal_next_trait(g);
        if (t >= 0) {
            printf("   A closer look tells you more about who held it:\n");
            print_trait(g, t);
        }
        return 1;
    }

    g->notes.items[i] = CLEARED;
    printf("   Clean, dusty and untouched. It wasn't used in the crime.\n");
    printf("   -> The %s is cleared.\n", ITEMS[i].name);
    int loc = clear_random(g->notes.locations, NUM_LOCATIONS, g->mystery.location);
    if (loc >= 0) {
        printf("   Tucked beneath it is the butler's lock-up log: the %s was sealed all night.\n",
               LOCATIONS[loc].name);
        printf("   -> The %s is cleared.\n", LOCATIONS[loc].name);
    }
    return 1;
}

static int game_forensics(Game *g)
{
    int t = reveal_next_trait(g);
    if (t < 0) {
        printf("\nThe lab has already told you everything it can. (No investigation used.)\n");
        return 0;
    }
    g->investigations_left--;
    printf("\nYou send the evidence to the forensics lab. The report comes back:\n");
    print_trait(g, t);
    return 1;
}

/* Returns 1 if the accusation is fully correct. */
static int game_accuse(Game *g, int s, int l, int i)
{
    g->accusations_made++;
    int correct = (s == g->mystery.culprit) + (l == g->mystery.location) + (i == g->mystery.item);
    if (correct == 3) {
        g->solved = 1;
        g->finished = 1;
        return 1;
    }
    printf("\nChief Inspector Graves reads your report and shakes his head.\n");
    if (correct == 0)
        printf("   \"None of your 3 charges hold up, detective.\"\n");
    else
        printf("   \"Only %d of your 3 charges %s up, detective.\"\n",
               correct, correct == 1 ? "holds" : "hold");
    if (g->accusations_made >= MAX_ACCUSATIONS) {
        printf("   \"That's your last chance. I'm taking you off the case.\"\n");
        g->finished = 1;
    } else {
        printf("   You have %d accusation(s) left.\n", MAX_ACCUSATIONS - g->accusations_made);
    }
    return 0;
}

/* Fewer clues used and fewer wrong accusations = more points. */
static int game_score(const Game *g)
{
    if (!g->solved) return 0;
    int points = 500
               + 100 * g->investigations_left
               - 150 * (g->accusations_made - 1);
    if (points < 100) points = 100;
    return points * (int)g->difficulty;
}

static void game_show_notebook(const Game *g)
{
    const Notebook *n = &g->notes;
    printf("\n==================== DETECTIVE'S NOTEBOOK ====================\n");
    printf(" Investigations left: %d/%d    Accusations left: %d\n",
           g->investigations_left, g->investigations_max,
           MAX_ACCUSATIONS - g->accusations_made);

    const Suspect *thief = &SUSPECTS[g->mystery.culprit];
    printf(" Forensic profile: hair: %-6s hand: %-6s height: %s\n",
           n->trait_known[TRAIT_HAIR]   ? thief->hair   : "?",
           n->trait_known[TRAIT_HAND]   ? thief->hand   : "?",
           n->trait_known[TRAIT_HEIGHT] ? thief->height : "?");

    printf("\n SUSPECTS              Hair   Hand   Height  Alibi     Fits profile\n");
    printf(" --------------------- ------ ------ ------- --------- ------------\n");
    for (int s = 0; s < NUM_SUSPECTS; s++) {
        const char *alibi = n->alibi[s] == ALIBI_VERIFIED ? "verified"
                          : n->alibi[s] == ALIBI_NONE     ? "NONE"
                          : "-";
        printf(" %d. %-18s %-6s %-6s %-7s %-9s %s\n", s + 1,
               SUSPECTS[s].name, SUSPECTS[s].hair, SUSPECTS[s].hand,
               SUSPECTS[s].height, alibi, suspect_fits(g, s) ? "yes" : "no");
    }

    printf("\n LOCATIONS                      OBJECTS\n");
    printf(" ------------------------------ ------------------------------\n");
    for (int k = 0; k < NUM_LOCATIONS; k++) {
        printf(" %d. %-15s %-11s  %d. %-15s %s\n",
               k + 1, LOCATIONS[k].name, status_tag(n->locations[k]),
               k + 1, ITEMS[k].name, status_tag(n->items[k]));
    }
    printf("==============================================================\n");
}

/* "Constructor": sets up a new random case and attaches the methods. */
static void game_init(Game *g, const char *detective, Difficulty d)
{
    memset(g, 0, sizeof *g);
    strncpy(g->detective, detective, NAME_LEN - 1);
    g->difficulty = d;
    g->investigations_max = DIFFICULTY_INVESTIGATIONS[d];
    g->investigations_left = g->investigations_max;

    Mystery *m = &g->mystery;
    m->culprit = rand() % NUM_SUSPECTS;
    m->location = rand() % NUM_LOCATIONS;
    m->item = rand() % NUM_ITEMS;
    do {
        m->red_herring = rand() % NUM_SUSPECTS;
    } while (m->red_herring == m->culprit);
    m->story = rand() % NUM_CASES;
    m->case_number = 1000 + rand() % 9000;

    /* Shuffle the order forensic traits are revealed (Fisher-Yates). */
    for (int i = 0; i < NUM_TRAITS; i++) m->trait_order[i] = (TraitType)i;
    for (int i = NUM_TRAITS - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        TraitType tmp = m->trait_order[i];
        m->trait_order[i] = m->trait_order[j];
        m->trait_order[j] = tmp;
    }

    g->interview     = game_interview;
    g->search        = game_search;
    g->examine       = game_examine;
    g->forensics     = game_forensics;
    g->accuse        = game_accuse;
    g->score         = game_score;
    g->show_notebook = game_show_notebook;
}

/* ------------------------------ file I/O ----------------------------- */

static void save_record(const Game *g)
{
    FILE *fp = fopen(HISTORY_FILE, "a");
    if (fp == NULL) {
        printf("Sorry, the case records file couldn't be opened for saving.\n");
        return;
    }
    char date[20];
    time_t now = time(NULL);
    strftime(date, sizeof date, "%Y-%m-%d %H:%M", localtime(&now));

    fprintf(fp, "%s|%s|%d|%d|%d|%d|%d|%d\n",
            g->detective, date, g->mystery.case_number, (int)g->difficulty,
            g->solved, g->score(g),
            g->investigations_max - g->investigations_left, g->accusations_made);
    fclose(fp);
    printf("Case saved to %s.\n", HISTORY_FILE);
}

static void view_records(void)
{
    FILE *fp = fopen(HISTORY_FILE, "r");
    if (fp == NULL) {
        printf("\nNo case records yet. Solve a case and save it first!\n");
        return;
    }

    char line[256];
    CaseRecord r;
    int total = 0, solved = 0, best = 0, sum = 0;
    char best_name[NAME_LEN] = "";

    printf("\n========================== CASE RECORDS ==========================\n");
    printf(" %-16s %-16s %-6s %-7s %-8s %-6s %-5s %s\n",
           "Detective", "Date", "Case", "Level", "Result", "Score", "Clues", "Tries");
    printf(" ---------------- ---------------- ------ ------- -------- ------ ----- -----\n");

    while (fgets(line, sizeof line, fp) != NULL) {
        int fields = sscanf(line, "%31[^|]|%19[^|]|%d|%d|%d|%d|%d|%d",
                            r.name, r.date, &r.case_number, &r.difficulty,
                            &r.solved, &r.score, &r.clues_used, &r.accusations);
        if (fields != 8 || r.difficulty < EASY || r.difficulty > HARD) continue; /* skip bad lines */

        printf(" %-16.16s %-16s #%-5d %-7s %-8s %-6d %-5d %d\n",
               r.name, r.date, r.case_number, DIFFICULTY_NAMES[r.difficulty],
               r.solved ? "SOLVED" : "unsolved", r.score, r.clues_used, r.accusations);

        total++;
        sum += r.score;
        if (r.solved) solved++;
        if (r.score > best) {
            best = r.score;
            strcpy(best_name, r.name);
        }
    }
    fclose(fp);

    if (total == 0) {
        printf(" (No readable records found.)\n");
        return;
    }
    printf(" ------------------------------------------------------------------\n");
    printf(" Cases: %d   Solved: %d (%d%%)   Total points: %d\n",
           total, solved, solved * 100 / total, sum);
    if (best > 0) printf(" High score: %d by %s\n", best, best_name);
}

/* ------------------------------ screens ------------------------------ */

static void print_title(void)
{
    printf("\n");
    printf("  ==================================================\n");
    printf("       T H E   M Y S T E R Y   D E T E C T I V E\n");
    printf("  ==================================================\n");
    printf("        Rain on the window. A case on your desk.\n");
}

static void print_how_to_play(void)
{
    printf("\n------------------------- HOW TO PLAY -------------------------\n");
    printf(" Something valuable was stolen at Ravenwood Manor. Find out:\n");
    printf("   WHO did it, WHERE it happened, and WHAT object they used.\n\n");
    printf(" Each investigation costs 1 of your limited investigations:\n");
    printf("   Interview  - innocent suspects with alibis are cleared, and\n");
    printf("                their story clears a room. The thief (and one\n");
    printf("                unlucky innocent) will have NO alibi.\n");
    printf("   Search     - clears the room, or confirms the crime scene\n");
    printf("                and reveals a trait of the thief.\n");
    printf("   Examine    - clears the object, or confirms it was used\n");
    printf("                and reveals a trait of the thief.\n");
    printf("   Forensics  - reveals one trait (hair, hand, height).\n\n");
    printf(" Reviewing your notebook and accusing are free.\n");
    printf(" You get %d accusations. Wrong ones tell you how many of your\n", MAX_ACCUSATIONS);
    printf(" three charges were right, but not which ones.\n\n");
    printf(" Score = (500 + 100 per unused investigation\n");
    printf("          - 150 per wrong accusation) x difficulty (1/2/3)\n");
    printf("---------------------------------------------------------------\n");
}

static void print_intro(const Game *g)
{
    const CaseStory *st = &STORIES[g->mystery.story];
    printf("\n--------------------------------------------------------------\n");
    printf(" CASE #%d: %s\n", g->mystery.case_number, st->title);
    printf("--------------------------------------------------------------\n");
    printf(" Last night, during Lord Ravenwood's dinner party, someone\n");
    printf(" stole %s. Six guests and staff were in the manor.\n", st->stolen);
    printf(" The doors were locked at midnight. The thief is still inside.\n\n");
    printf(" Detective %s, you have %d investigations (%s).\n",
           g->detective, g->investigations_max, DIFFICULTY_NAMES[g->difficulty]);
#ifdef DEBUG_ANSWER
    /* Testing aid: build with -DDEBUG_ANSWER to see the solution. */
    printf(" [DEBUG] Answer: %d %d %d\n",
           g->mystery.culprit + 1, g->mystery.location + 1, g->mystery.item + 1);
#endif
}

static void list_suspects(const Game *g)
{
    printf("\n");
    for (int s = 0; s < NUM_SUSPECTS; s++)
        printf("  %d. %-18s (%s) %s\n", s + 1, SUSPECTS[s].name, SUSPECTS[s].role,
               g->notes.suspects[s] == CLEARED ? "[cleared]" : "");
}

static void list_locations(const Game *g)
{
    printf("\n");
    for (int l = 0; l < NUM_LOCATIONS; l++)
        printf("  %d. %-14s [%s]\n", l + 1, LOCATIONS[l].name, status_tag(g->notes.locations[l]));
}

static void list_items(const Game *g)
{
    printf("\n");
    for (int i = 0; i < NUM_ITEMS; i++)
        printf("  %d. %-14s [%s]\n", i + 1, ITEMS[i].name, status_tag(g->notes.items[i]));
}

/* Accusation screen. The player can back out before submitting. */
static void make_accusation(Game *g)
{
    printf("\n------------------------ ACCUSATION ------------------------\n");
    list_suspects(g);
    int s = read_int("Who is the thief? (1-6, 0 to go back): ", 0, NUM_SUSPECTS);
    if (s == 0) return;
    list_locations(g);
    int l = read_int("Where did it happen? (1-6): ", 1, NUM_LOCATIONS);
    list_items(g);
    int i = read_int("What object was used? (1-6): ", 1, NUM_ITEMS);

    printf("\nYou accuse %s, in the %s, with the %s.\n",
           SUSPECTS[s - 1].name, LOCATIONS[l - 1].name, ITEMS[i - 1].name);
    if (!read_yes_no("Submit this accusation? (y/n): ")) {
        printf("You tear up the report and keep thinking.\n");
        return;
    }
    g->accuse(g, s - 1, l - 1, i - 1);
}

static void show_result(const Game *g)
{
    const Mystery *m = &g->mystery;
    printf("\n==============================================================\n");
    if (g->solved) {
        printf("  CASE SOLVED!\n");
        printf("  \"Brilliant work, detective,\" says Chief Inspector Graves.\n");
    } else {
        printf("  CASE UNSOLVED.\n");
        printf("  The thief slips away into the foggy night...\n");
    }
    printf("\n  The truth: %s stole %s\n", SUSPECTS[m->culprit].name, STORIES[m->story].stolen);
    printf("  in the %s, using the %s.\n", LOCATIONS[m->location].name, ITEMS[m->item].name);
    printf("\n  Investigations used: %d of %d\n",
           g->investigations_max - g->investigations_left, g->investigations_max);
    printf("  Accusations made:    %d of %d\n", g->accusations_made, MAX_ACCUSATIONS);
    printf("  SCORE:               %d\n", g->score(g));
    printf("==============================================================\n");
}

/* ------------------------------ game loop ---------------------------- */

static void play_case(const char *detective)
{
    printf("\nChoose difficulty:\n");
    for (int d = EASY; d <= HARD; d++)
        printf("  %d. %-6s - %2d investigations, score x%d\n",
               d, DIFFICULTY_NAMES[d], DIFFICULTY_INVESTIGATIONS[d], d);
    Difficulty diff = (Difficulty)read_int("Your choice (1-3): ", EASY, HARD);

    Game game;
    game_init(&game, detective, diff);
    print_intro(&game);

    while (!game.finished) {
        printf("\n[ Investigations left: %d | Accusations left: %d ]\n",
               game.investigations_left, MAX_ACCUSATIONS - game.accusations_made);
        printf("  1. Interview a suspect\n");
        printf("  2. Search a location\n");
        printf("  3. Examine an object\n");
        printf("  4. Send evidence to the forensics lab\n");
        printf("  5. Review your notebook       (free)\n");
        printf("  6. Make an accusation         (free)\n");
        printf("  7. Abandon the case\n");
        int choice = read_int("What will you do? ", 1, 7);

        if (choice <= 4 && game.investigations_left == 0) {
            printf("\nYou're out of investigations. Review your notebook and make your accusation.\n");
            continue;
        }

        switch (choice) {
        case 1: {
            list_suspects(&game);
            int s = read_int("Interview whom? (1-6, 0 to go back): ", 0, NUM_SUSPECTS);
            if (s > 0) game.interview(&game, s - 1);
            break;
        }
        case 2: {
            list_locations(&game);
            int l = read_int("Search where? (1-6, 0 to go back): ", 0, NUM_LOCATIONS);
            if (l > 0) game.search(&game, l - 1);
            break;
        }
        case 3: {
            list_items(&game);
            int i = read_int("Examine what? (1-6, 0 to go back): ", 0, NUM_ITEMS);
            if (i > 0) game.examine(&game, i - 1);
            break;
        }
        case 4:
            game.forensics(&game);
            break;
        case 5:
            game.show_notebook(&game);
            break;
        case 6:
            make_accusation(&game);
            break;
        case 7:
            if (read_yes_no("Abandon this case? It will count as unsolved. (y/n): "))
                game.finished = 1;
            break;
        }

        if (!game.finished && game.investigations_left == 0 && choice <= 4) {
            printf("\nThat was your last investigation. Time to name the thief.\n");
        }
    }

    show_result(&game);
    if (read_yes_no("Save this case to your records? (y/n): "))
        save_record(&game);
}

int main(void)
{
    srand((unsigned)time(NULL));
    char detective[NAME_LEN];

    print_title();
    read_name(detective, sizeof detective);
    printf("\nWelcome to the precinct, Detective %s.\n", detective);

    for (;;) {
        printf("\n=========== MAIN MENU ===========\n");
        printf("  1. Take a new case\n");
        printf("  2. View case records\n");
        printf("  3. How to play\n");
        printf("  4. Quit\n");
        int choice = read_int("Choose (1-4): ", 1, 4);

        switch (choice) {
        case 1: play_case(detective); break;
        case 2: view_records(); press_enter(); break;
        case 3: print_how_to_play(); press_enter(); break;
        case 4:
            printf("\nThe city sleeps a little safer tonight. Goodbye, Detective %s.\n", detective);
            return 0;
        }
    }
}
