/*
 * GAME III Interpreter
 *
 * A from-scratch implementation of the GAME III language interpreter.
 * GAME III was designed by Satoshi Nakajima (1979) as a compact language
 * for writing compilers targeting microprocessors like the Intel 8080.
 *
 * MIT License — see LICENSE
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

/* ── Constants ────────────────────────────────────────────────── */

#define MEMORY_SIZE   65536
#define MAX_LINES     10000
#define STACK_SIZE    1024
#define SOURCE_SIZE   65536
#define INPUT_BUF     256

/* ── Types ────────────────────────────────────────────────────── */

typedef struct {
    short vars[26];                 /* A-Z variables (16-bit signed) */
    unsigned char mem[MEMORY_SIZE]; /* byte-addressable memory       */
    char src[SOURCE_SIZE];          /* source text                   */
    int  src_len;                   /* length of loaded source       */

    int line_num[MAX_LINES];        /* line_num[i] → line number     */
    int line_pos[MAX_LINES];        /* line_pos[i] → offset in src   */
    int line_count;

    int  cursor;                    /* current position in src       */
    int  current_line;              /* current line number, -1=halt  */

    int  stack[STACK_SIZE];         /* call / loop stack             */
    int  sp;

    short remainder;                /* last division remainder       */
    int   trace;                    /* trace mode on/off             */
} GameState;

/* ── Forward declarations ─────────────────────────────────────── */

static short parse_expression(GameState *g);
static void  build_line_index(GameState *g);

/* ── Alignment-safe memory access ─────────────────────────────── */

static unsigned char mem_read_byte(GameState *g, int addr) {
    return g->mem[addr & 0xFFFF];
}

static void mem_write_byte(GameState *g, int addr, unsigned char val) {
    g->mem[addr & 0xFFFF] = val;
}

static short mem_read_word(GameState *g, int addr) {
    int a = addr & 0xFFFF;
    int lo = g->mem[a];
    int hi = g->mem[(a + 1) & 0xFFFF];
    return (short)(lo | (hi << 8));
}

static void mem_write_word(GameState *g, int addr, short val) {
    int a = addr & 0xFFFF;
    g->mem[a] = (unsigned char)(val & 0xFF);
    g->mem[(a + 1) & 0xFFFF] = (unsigned char)((val >> 8) & 0xFF);
}

/* ── Platform-specific single-char input ──────────────────────── */

static int game_getch(void) {
#ifdef _WIN32
    return _getch();
#else
    struct termios oldt, newt;
    int c;
    tcgetattr(STDIN_FILENO, &oldt);
    newt = oldt;
    newt.c_lflag &= (tcflag_t)~ICANON;
    newt.c_lflag &= (tcflag_t)~ECHO;
    tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    c = getchar();
    tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    return c;
#endif
}

/* ── Source loading ───────────────────────────────────────────── */

static int load_source(GameState *g, const char *filename) {
    FILE *fp = fopen(filename, "r");
    int idx = 0;
    int c;

    if (!fp) {
        fprintf(stderr, "Error: cannot open '%s'\n", filename);
        return -1;
    }
    while (idx < SOURCE_SIZE - 1) {
        c = fgetc(fp);
        if (c == EOF) break;
        if (c == '\r') continue;
        g->src[idx++] = (char)c;
    }
    fclose(fp);
    g->src[idx] = '\0';
    g->src_len = idx;
    return 0;
}

/* ── Line index ──────────────────────────────────────────────── */

static void build_line_index(GameState *g) {
    int pos = 0;
    int count = 0;

    /* Skip shebang line */
    if (g->src[0] == '#') {
        while (pos < g->src_len && g->src[pos] != '\n') pos++;
        if (pos < g->src_len) pos++;
    }

    while (pos < g->src_len && count < MAX_LINES) {
        int num = 0;
        int start = pos;
        int has_num = 0;

        while (pos < g->src_len && isdigit((unsigned char)g->src[pos])) {
            num = num * 10 + (g->src[pos] - '0');
            pos++;
            has_num = 1;
        }
        if (!has_num) {
            while (pos < g->src_len && g->src[pos] != '\n') pos++;
            if (pos < g->src_len) pos++;
            continue;
        }
        g->line_num[count] = num;
        g->line_pos[count] = start;
        count++;

        while (pos < g->src_len && g->src[pos] != '\n') pos++;
        if (pos < g->src_len) pos++;
    }
    g->line_count = count;
}

/* ── Line lookup (binary search, returns first line >= target) ── */

static int find_line(GameState *g, int target) {
    int lo = 0, hi = g->line_count - 1;

    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (g->line_num[mid] < target)
            lo = mid + 1;
        else if (g->line_num[mid] > target)
            hi = mid - 1;
        else
            return g->line_pos[mid];
    }
    if (lo < g->line_count)
        return g->line_pos[lo];
    return -1;
}

/* ── Cursor helpers ──────────────────────────────────────────── */

static char peek(GameState *g) {
    if (g->cursor >= g->src_len) return '\0';
    return g->src[g->cursor];
}

static char advance(GameState *g) {
    if (g->cursor >= g->src_len) return '\0';
    return g->src[g->cursor++];
}

static void skip_spaces(GameState *g) {
    while (g->cursor < g->src_len && g->src[g->cursor] == ' ')
        g->cursor++;
}

static void skip_to_eol(GameState *g) {
    while (g->cursor < g->src_len && g->src[g->cursor] != '\n')
        g->cursor++;
    if (g->cursor < g->src_len)
        g->cursor++;
}

static void syntax_error(GameState *g) {
    fprintf(stderr, "\nSyntax error in line %d\n", g->current_line);
    g->current_line = -1;
}

/* ── Stack ───────────────────────────────────────────────────── */

static void push(GameState *g, int val) {
    if (g->sp >= STACK_SIZE) {
        fprintf(stderr, "\nStack overflow in line %d\n", g->current_line);
        g->current_line = -1;
        return;
    }
    g->stack[g->sp++] = val;
}

static int pop(GameState *g) {
    if (g->sp <= 0) {
        fprintf(stderr, "\nStack underflow in line %d\n", g->current_line);
        g->current_line = -1;
        return 0;
    }
    return g->stack[--g->sp];
}

/* ── GOTO / GOSUB / RETURN ───────────────────────────────────── */

static void do_goto(GameState *g, int target) {
    if (target == -1) {
        g->current_line = -1;
        return;
    }
    int pos = find_line(g, target);
    if (pos < 0) {
        fprintf(stderr, "\nLine %d not found\n", target);
        g->current_line = -1;
        return;
    }
    g->cursor = pos;
    g->current_line = target;
}

static void do_gosub(GameState *g, int target) {
    push(g, g->cursor);
    do_goto(g, target);
}

static void do_return(GameState *g) {
    g->cursor = pop(g);
}

/* ── Parse helpers ───────────────────────────────────────────── */

static short parse_decimal(GameState *g) {
    int val = 0;
    while (g->cursor < g->src_len && isdigit((unsigned char)peek(g)))
        val = val * 10 + (advance(g) - '0');
    return (short)val;
}

static short parse_hex(GameState *g) {
    int val = 0;
    while (g->cursor < g->src_len && isxdigit((unsigned char)peek(g))) {
        char c = advance(g);
        int d;
        if (c >= '0' && c <= '9')      d = c - '0';
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else                            d = c - 'a' + 10;
        val = val * 16 + d;
    }
    return (short)val;
}

static short parse_constant(GameState *g) {
    if (peek(g) == '$') {
        advance(g);
        return parse_hex(g);
    }
    if (peek(g) == '"') {
        advance(g);
        short val = (short)(unsigned char)peek(g);
        advance(g);
        if (peek(g) == '"') advance(g);
        return val;
    }
    if (isdigit((unsigned char)peek(g)))
        return parse_decimal(g);
    return 0;
}

/* ── Term parser (atoms + unary operators) ───────────────────── */

static short parse_term(GameState *g) {
    skip_spaces(g);
    char c = peek(g);

    /* Parenthesized expression */
    if (c == '(') {
        advance(g);
        short val = parse_expression(g);
        skip_spaces(g);
        if (peek(g) == ')') advance(g);
        return val;
    }

    /* Variable or array access */
    if (c >= 'A' && c <= 'Z') {
        int vi = c - 'A';
        advance(g);
        while (peek(g) >= 'A' && peek(g) <= 'Z') advance(g);

        if (peek(g) == ':') {
            advance(g);
            short idx = parse_expression(g);
            if (peek(g) == ')') advance(g);
            return (short)mem_read_byte(g, g->vars[vi] + idx);
        }
        if (peek(g) == '(') {
            advance(g);
            short idx = parse_expression(g);
            if (peek(g) == ')') advance(g);
            return mem_read_word(g, g->vars[vi] + idx * 2);
        }
        return g->vars[vi];
    }

    /* $ alone = single character input */
    if (c == '$' && (g->cursor + 1 >= g->src_len ||
            !isxdigit((unsigned char)g->src[g->cursor + 1]))) {
        advance(g);
        return (short)game_getch();
    }

    /* ? = numeric input from user */
    if (c == '?') {
        advance(g);
        char buf[INPUT_BUF];
        if (scanf("%255s", buf) != 1) return 0;
        if (buf[0] == '$') {
            unsigned int v;
            sscanf(buf + 1, "%x", &v);
            return (short)v;
        }
        return (short)atoi(buf);
    }

    /* Unary operators */
    if (c == '-') { advance(g); return (short)(-parse_term(g)); }
    if (c == '+') { advance(g); short v = parse_term(g); return v < 0 ? (short)-v : v; }
    if (c == '#') { advance(g); return parse_term(g) ? 0 : 1; }
    if (c == '\'') {
        advance(g);
        short v = parse_term(g);
        return (v <= 0) ? 0 : (short)(rand() % v);
    }
    if (c == '%') {
        advance(g);
        (void)parse_term(g);
        return g->remainder;
    }

    /* Numeric / hex / char constant */
    if (isdigit((unsigned char)c) || c == '$' || c == '"')
        return parse_constant(g);

    return 0;
}

/* ── Expression parser (flat precedence, left-to-right) ───────── */

static short parse_expression(GameState *g) {
    short left = parse_term(g);

    while (1) {
        /* Do NOT skip spaces here — in GAME III, spaces delimit statements.
           Skipping spaces would cause >=, /, etc. to be consumed as operators
           when they are actually separate statements on the same line. */
        char c = peek(g);

        if (c == '+') {
            advance(g); left = (short)(left + parse_term(g));
        } else if (c == '-') {
            advance(g); left = (short)(left - parse_term(g));
        } else if (c == '*') {
            if (g->cursor + 1 < g->src_len && g->src[g->cursor + 1] == '*')
                break;  /* ** is a comment, not multiply */
            advance(g); left = (short)(left * parse_term(g));
        } else if (c == '/') {
            advance(g);
            short right = parse_term(g);
            if (right == 0) {
                fprintf(stderr, "\nDivision by zero in line %d\n", g->current_line);
                left = -1;
            } else {
                g->remainder = (short)(left % right);
                left = (short)(left / right);
            }
        } else if (c == '=') {
            advance(g); left = (short)(left == parse_term(g));
        } else if (c == '<') {
            advance(g);
            if (peek(g) == '>') {
                advance(g); left = (short)(left != parse_term(g));
            } else if (peek(g) == '=') {
                advance(g); left = (short)(left <= parse_term(g));
            } else {
                left = (short)(left < parse_term(g));
            }
        } else if (c == '>') {
            advance(g);
            if (peek(g) == '=') {
                advance(g); left = (short)(left >= parse_term(g));
            } else {
                left = (short)(left > parse_term(g));
            }
        } else {
            break;
        }
    }
    return left;
}

/* ── Output helpers ──────────────────────────────────────────── */

static void print_string(GameState *g) {
    advance(g);  /* skip opening " */
    while (g->cursor < g->src_len && peek(g) != '"')
        putchar(advance(g));
    if (peek(g) == '"') advance(g);
    fflush(stdout);
}

/* ── * commands (*TN, *TF, *QU, *LD) ─────────────────────────── */

static void handle_star_command(GameState *g) {
    char c1 = (char)toupper((unsigned char)advance(g));
    char c2 = (char)toupper((unsigned char)advance(g));

    if (c1 == 'T' && c2 == 'N')      { g->trace = 1; }
    else if (c1 == 'T' && c2 == 'F') { g->trace = 0; }
    else if (c1 == 'Q' && c2 == 'U') { exit(0); }
    else if (c1 == 'L' && c2 == 'D') {
        skip_spaces(g);
        char fn[INPUT_BUF];
        int fi = 0;
        while (g->cursor < g->src_len && peek(g) != '\n' && peek(g) != '\0') {
            if (fi < INPUT_BUF - 1) fn[fi++] = advance(g);
            else advance(g);
        }
        fn[fi] = '\0';
        if (load_source(g, fn) == 0) {
            build_line_index(g);
            do_goto(g, g->line_num[0]);
        }
    } else {
        syntax_error(g);
    }
}

/* ── ? output commands ───────────────────────────────────────── */

static void handle_print(GameState *g) {
    char c = peek(g);

    if (c == '=') {
        advance(g);
        printf("%d", (int)parse_expression(g));
        fflush(stdout);
    } else if (c == '?') {
        advance(g);
        if (peek(g) == '=') advance(g);
        printf("%04x", (unsigned short)parse_expression(g) & 0xFFFF);
        fflush(stdout);
    } else if (c == '$') {
        advance(g);
        if (peek(g) == '=') advance(g);
        printf("%02x", (unsigned short)parse_expression(g) & 0xFF);
        fflush(stdout);
    } else if (c == '(') {
        advance(g);
        short width = parse_expression(g);
        if (peek(g) == ')') advance(g);
        if (peek(g) == '=') advance(g);
        printf("%*d", (int)width, (int)parse_expression(g));
        fflush(stdout);
    } else {
        syntax_error(g);
    }
}

/* ── FOR suffix: V=expr,limit ────────────────────────────────── */

static void handle_for_suffix(GameState *g, int vi) {
    if (peek(g) != ',') return;
    advance(g);
    short limit = parse_expression(g);

    if (g->vars[vi] > limit) {
        /* Already past limit — skip to matching @= */
        int depth = 0;
        while (g->cursor < g->src_len) {
            char c = peek(g);
            if (c == '\n' || c == '\0') {
                if (c == '\n') advance(g);
                while (g->cursor < g->src_len && isdigit((unsigned char)peek(g)))
                    advance(g);
                continue;
            }
            if (c == '@') {
                advance(g);
                if (peek(g) == '=') {
                    if (depth == 0) {
                        advance(g);
                        (void)parse_expression(g);
                        return;
                    }
                    depth--;
                } else {
                    depth++;
                }
                continue;
            }
            advance(g);
        }
        return;
    }

    push(g, vi);
    push(g, g->cursor);
    push(g, (int)limit);
}

/* ── Variable assignment ─────────────────────────────────────── */

static void handle_assignment(GameState *g, int vi) {
    while (peek(g) >= 'A' && peek(g) <= 'Z') advance(g);

    if (peek(g) == ':') {
        advance(g);
        short idx = parse_expression(g);
        if (peek(g) == ')') advance(g);
        if (peek(g) == '=') advance(g);
        short val = parse_expression(g);
        mem_write_byte(g, g->vars[vi] + idx, (unsigned char)(val & 0xFF));
        return;
    }

    if (peek(g) == '(') {
        advance(g);
        short idx = parse_expression(g);
        if (peek(g) == ')') advance(g);
        if (peek(g) == '=') advance(g);
        short val = parse_expression(g);
        mem_write_word(g, g->vars[vi] + idx * 2, val);
        handle_for_suffix(g, vi);
        return;
    }

    if (peek(g) == '=') advance(g);
    short val = parse_expression(g);
    g->vars[vi] = val;
    handle_for_suffix(g, vi);
}

/* ── Main interpreter loop ───────────────────────────────────── */

static void run(GameState *g) {
    while (g->current_line != -1 && g->cursor < g->src_len) {
        /* Parse line number */
        if (isdigit((unsigned char)peek(g))) {
            int num = 0;
            while (isdigit((unsigned char)peek(g)))
                num = num * 10 + (advance(g) - '0');

            if (g->trace) {
                printf("[%d]", num);
                fflush(stdout);
            }
            g->current_line = num;

            if (peek(g) != ' ' && peek(g) != '*') {
                skip_to_eol(g);
                continue;
            }
        }

        /* Process statements */
        while (g->current_line != -1 && g->cursor < g->src_len) {
            char c = peek(g);

            if (c == '\0') return;
            if (c == '\n') { advance(g); break; }
            if (c == ' ')  { skip_spaces(g); continue; }

            if (c == '"')  { print_string(g); continue; }
            if (c == '/')  { advance(g); putchar('\n'); fflush(stdout); continue; }

            if (c == '.') {
                advance(g);
                if (peek(g) == '=') advance(g);
                short n = parse_expression(g);
                for (int i = 0; i < n; i++) putchar(' ');
                fflush(stdout);
                continue;
            }

            if (c == '>') {
                advance(g);
                if (peek(g) == '=') advance(g);
                short n = parse_expression(g);
                for (int i = 0; i < n; i++) putchar(' ');
                fflush(stdout);
                continue;
            }

            if (c == '*') {
                advance(g);
                if (peek(g) == '*') { skip_to_eol(g); break; }
                handle_star_command(g);
                continue;
            }

            if (c == '?') { advance(g); handle_print(g); continue; }

            if (c == '\'') {
                advance(g);
                if (peek(g) == '=') advance(g);
                srand((unsigned int)parse_expression(g));
                continue;
            }

            if (c == '$') {
                advance(g);
                if (peek(g) == '=') advance(g);
                putchar(parse_expression(g) & 0xFF);
                fflush(stdout);
                continue;
            }

            if (c == '#') {
                advance(g);
                if (peek(g) == '=') advance(g);
                do_goto(g, (int)parse_expression(g));
                break;
            }

            if (c == '!') {
                advance(g);
                if (peek(g) == '=') advance(g);
                do_gosub(g, (int)parse_expression(g));
                break;
            }

            if (c == ']') {
                advance(g);
                do_return(g);
                continue;
            }

            if (c == '@') {
                advance(g);
                if (peek(g) == '=') {
                    advance(g);
                    if (peek(g) == '(') {
                        /* UNTIL: @=(expr) */
                        advance(g);
                        short val = parse_expression(g);
                        if (peek(g) == ')') advance(g);
                        int loop_pos = pop(g);
                        if (g->current_line == -1) return;
                        if (!val) { push(g, loop_pos); g->cursor = loop_pos; }
                    } else {
                        /* NEXT: @=expr */
                        short limit = (short)pop(g);
                        int loop_pos = pop(g);
                        int var_idx = pop(g);
                        if (g->current_line == -1) return;
                        short val = parse_expression(g);
                        g->vars[var_idx] = val;
                        if (val <= limit) {
                            push(g, var_idx);
                            push(g, loop_pos);
                            push(g, (int)limit);
                            g->cursor = loop_pos;
                        }
                    }
                } else {
                    /* DO: push position */
                    push(g, g->cursor);
                }
                continue;
            }

            if (c == ';') {
                advance(g);
                if (peek(g) == '=') advance(g);
                if (parse_expression(g) == 0) {
                    skip_to_eol(g);
                    break;
                }
                continue;
            }

            if (c >= 'A' && c <= 'Z') {
                int vi = c - 'A';
                advance(g);
                handle_assignment(g, vi);
                continue;
            }

            syntax_error(g);
            return;
        }
    }
}

/* ── Initialization ──────────────────────────────────────────── */

static void init_state(GameState *g) {
    memset(g, 0, sizeof(GameState));
}

/* ── Entry point ─────────────────────────────────────────────── */

int main(int argc, char *argv[]) {
    GameState *game;

    if (argc < 2) {
        fprintf(stderr, "Usage: game <source.gm>\n");
        return 1;
    }

    game = (GameState *)calloc(1, sizeof(GameState));
    if (!game) {
        fprintf(stderr, "Error: out of memory\n");
        return 1;
    }

    init_state(game);
    srand((unsigned int)time(NULL));

    if (load_source(game, argv[1]) != 0) {
        free(game);
        return 1;
    }

    build_line_index(game);

    if (game->line_count == 0) {
        fprintf(stderr, "Error: no lines found in source\n");
        free(game);
        return 1;
    }

    do_goto(game, game->line_num[0]);
    run(game);

    free(game);
    return 0;
}
