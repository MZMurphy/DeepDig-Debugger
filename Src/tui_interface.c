// ncurses TUI control loop. 
// Replaces CLI_control_loop when --tui is passed. Same commands. 
#include <ncurses.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>

// Project defined libraries.
#include "../Include/control.h"
#include "../Include/link.h"

//  layout stuff. 
#define TUI_W        80
#define TUI_SPLIT    38
#define TUI_MIN_H    20
#define SRC_CTX       1   // source lines of context above/below current line. 
#define BP_ROWS       4   // content rows in the WATCHES | BREAKPOINTS panel. 

// colours. 
#define CP_ORANGE    1
#define CP_ADDR      2
#define CP_CURLINE   3
#define CP_HIT       4
#define CP_ENABLED   5

// drawing helper functions. 

static void draw_hline(int row, int col, int n)
{
    for (int i = 0; i < n; i++) mvaddch(row, col + i, ACS_HLINE);
}

static void top_border(int row, int col, int w, const char *title)
{
    mvaddch(row, col, ACS_ULCORNER);
    draw_hline(row, col + 1, 2);
    printw("[ ");
    attron(COLOR_PAIR(CP_ORANGE) | A_BOLD); printw("%s", title); attroff(COLOR_PAIR(CP_ORANGE) | A_BOLD);
    printw(" ]");
    int used = 3 + 2 + (int)strlen(title) + 2;
    draw_hline(row, col + used, w - used - 1);
    mvaddch(row, col + w - 1, ACS_URCORNER);
}

static void split_top_border(int row, int col, int w, int split,
                              const char *lt, const char *rt)
{
    mvaddch(row, col, ACS_ULCORNER);
    draw_hline(row, col + 1, 2);
    printw("[ ");
    attron(COLOR_PAIR(CP_ORANGE) | A_BOLD); printw("%s", lt); attroff(COLOR_PAIR(CP_ORANGE) | A_BOLD);
    printw(" ]");
    int used = 3 + 2 + (int)strlen(lt) + 2;
    draw_hline(row, col + used, split - used);
    mvaddch(row, col + split, ACS_TTEE);
    draw_hline(row, col + split + 1, 2);
    printw("[ ");
    attron(COLOR_PAIR(CP_ORANGE) | A_BOLD); printw("%s", rt); attroff(COLOR_PAIR(CP_ORANGE) | A_BOLD);
    printw(" ]");
    used = split + 3 + 2 + (int)strlen(rt) + 2;
    draw_hline(row, col + used, w - used - 1);
    mvaddch(row, col + w - 1, ACS_URCORNER);
}

static void bottom_border(int row, int col, int w)
{
    mvaddch(row, col, ACS_LLCORNER);
    draw_hline(row, col + 1, w - 2);
    mvaddch(row, col + w - 1, ACS_LRCORNER);
}

static void split_bottom_border(int row, int col, int w, int split)
{
    mvaddch(row, col, ACS_LLCORNER);
    for (int i = 1; i < w - 1; i++)
        mvaddch(row, col + i, i == split ? ACS_BTEE : ACS_HLINE);
    mvaddch(row, col + w - 1, ACS_LRCORNER);
}

static void sides(int row, int col, int w)
{
    mvaddch(row, col, ACS_VLINE);
    mvaddch(row, col + w - 1, ACS_VLINE);
}

static void split_sides(int row, int col, int w, int split)
{
    mvaddch(row, col, ACS_VLINE);
    mvaddch(row, col + split, ACS_VLINE);
    mvaddch(row, col + w - 1, ACS_VLINE);
}

//  data helpers functions.

// Returns the name of the function that owns rip, or "??" if unknown.
static const char *resolve_fn(link_context *ctx, uint64_t rip)
{
    if (!ctx) return "??";
    const char *best = "??";
    uint64_t best_dist = UINT64_MAX;
    for (int i = 0; i < ctx->count; i++) {
        uint64_t addr = ctx->symbols[i].address + ctx->base_address;
        if (addr <= rip) {
            uint64_t dist = rip - addr;
            if (dist < best_dist) { best_dist = dist; best = ctx->symbols[i].name; }
        }
    }
    return (best_dist > 0x100000) ? "??" : best;
}

// Reads line `lineno` (1-indexed) from a source file into buf. Returns 1 on success.
static int read_src_line(const char *filename, const char *bin_dir,
                          uint32_t lineno, char *buf, int bufsz)
{
    if (!filename || lineno == 0) { buf[0] = '\0'; return 0; }
    FILE *f = fopen(filename, "r");
    if (!f && bin_dir) {
        char path[4096];
        snprintf(path, sizeof(path), "%s/%s", bin_dir, filename);
        f = fopen(path, "r");
    }
    if (!f) { buf[0] = '\0'; return 0; }
    char line[256];
    for (uint32_t i = 0; i < lineno; i++) {
        if (!fgets(line, sizeof(line), f)) { fclose(f); buf[0] = '\0'; return 0; }
    }
    fclose(f);
    size_t len = strlen(line);
    if (len > 0 && line[len - 1] == '\n') line[len - 1] = '\0';
    snprintf(buf, bufsz, "%s", line);
    return 1;
}

// Decode eflags into a short flag string like "[ZF] [CF]".
static void fmt_flags(uint64_t eflags, char *buf, int bufsz)
{
    buf[0] = '\0';
    if (eflags & (1 <<  0)) strncat(buf, "[CF] ", bufsz - strlen(buf) - 1);
    if (eflags & (1 <<  2)) strncat(buf, "[PF] ", bufsz - strlen(buf) - 1);
    if (eflags & (1 <<  6)) strncat(buf, "[ZF] ", bufsz - strlen(buf) - 1);
    if (eflags & (1 <<  7)) strncat(buf, "[SF] ", bufsz - strlen(buf) - 1);
    if (eflags & (1 << 11)) strncat(buf, "[OF] ", bufsz - strlen(buf) - 1);
    if (buf[0] == '\0') strncat(buf, "--", bufsz - 1);
}

//  panel renderers. 

static int panel_brand(int row, int w)
{
    const char *brand = "DeepDig";
    int pad = (w - (int)strlen(brand)) / 2;
    attron(COLOR_PAIR(CP_ORANGE) | A_BOLD);
    mvprintw(row, pad, "%s", brand);
    attroff(COLOR_PAIR(CP_ORANGE) | A_BOLD);
    return row + 1;
}

static int panel_registers(int row, int col, int w, pid_t pid)
{
    struct user_regs_struct regs;
    memset(&regs, 0, sizeof(regs));
    ptrace(PTRACE_GETREGS, pid, NULL, &regs);

    char flags[48];
    fmt_flags(regs.eflags, flags, sizeof(flags));

    top_border(row, col, w, "CPU REGISTERS"); row++;

    sides(row, col, w);
    move(row, col + 2);
    printw("RIP: "); attron(COLOR_PAIR(CP_ADDR)); printw("0x%016llx", (unsigned long long)regs.rip); attroff(COLOR_PAIR(CP_ADDR));
    printw("  RSP: "); attron(COLOR_PAIR(CP_ADDR)); printw("0x%016llx", (unsigned long long)regs.rsp); attroff(COLOR_PAIR(CP_ADDR));
    row++;

    sides(row, col, w);
    move(row, col + 2);
    printw("RAX: "); attron(COLOR_PAIR(CP_ADDR)); printw("0x%016llx", (unsigned long long)regs.rax); attroff(COLOR_PAIR(CP_ADDR));
    printw("  FLAGS: "); attron(COLOR_PAIR(CP_ADDR)); printw("%s", flags); attroff(COLOR_PAIR(CP_ADDR));
    row++;

    bottom_border(row, col, w);
    return row + 1;
}

static int panel_execution(int row, int col, int w, pid_t pid, link_context *ctx)
{
    struct user_regs_struct regs;
    memset(&regs, 0, sizeof(regs));
    ptrace(PTRACE_GETREGS, pid, NULL, &regs);
    uint64_t rip = regs.rip;

    line_entry *entry = ctx ? link_resolve_address(ctx, rip) : NULL;
    const char *file  = "??";
    uint32_t    lineno = 0;
    if (entry) {
        const char *b = strrchr(entry->filename, '/');
        file  = b ? b + 1 : entry->filename;
        lineno = entry->line;
    }
    const char *fn = resolve_fn(ctx, rip);

    top_border(row, col, w, "CURRENT EXECUTION"); row++;

    sides(row, col, w);
    mvprintw(row, col + 2, "File: %-12s  Function: %-14s  Line: %u", file, fn, lineno);
    row++;

    // SRC_CTX lines above, current line, SRC_CTX lines below.
    const char *src_file = entry ? entry->filename : NULL;
    const char *bin_dir  = ctx   ? ctx->binary_dir : NULL;
    for (int delta = -SRC_CTX; delta <= SRC_CTX; delta++) {
        sides(row, col, w);
        if (src_file && lineno > 0) {
            uint32_t ln = (uint32_t)((int)lineno + delta);
            char src[64] = "";
            if (ln > 0) read_src_line(src_file, bin_dir, ln, src, sizeof(src));
            // remove leading whitespace.
            const char *t = src;
            while (*t == ' ' || *t == '\t') t++;
            if (delta == 0) {
                attron(COLOR_PAIR(CP_ORANGE) | A_BOLD);
                mvprintw(row, col + 2, ">> ");
                attroff(COLOR_PAIR(CP_ORANGE) | A_BOLD);
                attron(COLOR_PAIR(CP_CURLINE) | A_BOLD);
                printw("%3u:  %.48s", ln, t);
                attroff(COLOR_PAIR(CP_CURLINE) | A_BOLD);
            } else {
                attron(A_DIM);
                mvprintw(row, col + 2, "   %3u:  %.48s", ln, t);
                attroff(A_DIM);
            }
        }
        row++;
    }

    bottom_border(row, col, w);
    return row + 1;
}

static int panel_watches_bp(int row, int col, int w, int split,
                             watchpoint_table *wp, int wp_count,
                             breakpoint_table *bp, int bp_count,
                             link_context *ctx, uint64_t hit_addr)
{
    // Collect active indices (up to BP_ROWS each).
    int wp_idx[BP_ROWS]; int wp_n = 0;
    for (int i = 0; i < wp_count && wp_n < BP_ROWS; i++)
        if (wp[i].active) wp_idx[wp_n++] = i;

    int bp_idx[BP_ROWS]; int bp_n = 0;
    for (int i = 0; i < bp_count && bp_n < BP_ROWS; i++)
        if (bp[i].active) bp_idx[bp_n++] = i;

    split_top_border(row, col, w, split, "WATCHES", "BREAKPOINTS"); row++;

    for (int i = 0; i < BP_ROWS; i++) {
        split_sides(row, col, w, split);

        if (i < wp_n) {
            int wi = wp_idx[i];
            mvprintw(row, col + 2, "[W] %d  0x%09lx  DR%d",
                     wi, (unsigned long)wp[wi].address, wp[wi].debug_register_index);
        }

        if (i < bp_n) {
            int bi = bp_idx[i];
            char loc[28] = "";
            line_entry *e = ctx ? link_resolve_address(ctx, bp[bi].address) : NULL;
            if (e) {
                const char *b = strrchr(e->filename, '/');
                b = b ? b + 1 : e->filename;
                snprintf(loc, sizeof(loc), "%s:%u", b, e->line);
            } else {
                snprintf(loc, sizeof(loc), "0x%llx", (unsigned long long)bp[bi].address);
            }
            mvprintw(row, split + 2, "%d. %-18s", bi, loc);
            if (bp[bi].address == hit_addr) {
                attron(COLOR_PAIR(CP_HIT) | A_BOLD); printw("[HIT]"); attroff(COLOR_PAIR(CP_HIT) | A_BOLD);
            } else {
                attron(COLOR_PAIR(CP_ENABLED)); printw("(on)"); attroff(COLOR_PAIR(CP_ENABLED));
            }
        }
        row++;
    }

    split_bottom_border(row, col, w, split);
    return row + 1;
}

// Drain whatever the child wrote to its stdout pipe since the last stop.
// Keeps the last line's worth of output for display.
static void drain_child_out(int fd, char *buf, int bufsz)
{
    if (fd < 0) return;
    char tmp[512];
    ssize_t n = read(fd, tmp, sizeof(tmp) - 1);
    if (n <= 0) return;
    tmp[n] = '\0';
    // take the last non-empty line.
    char *line = tmp;
    char *p = tmp;
    while (*p) {
        if (*p == '\n' && *(p + 1) != '\0') line = p + 1;
        p++;
    }
    // strip trailing newline/whitespace. 
    size_t len = strlen(line);
    while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) len--;
    if (len > 0) snprintf(buf, bufsz, "%.*s", (int)len, line);
}

//  full redraw.

static void render_all(pid_t pid, link_context *ctx,
                       watchpoint_table *wp, int wp_count,
                       breakpoint_table *bp, int bp_count,
                       uint64_t hit_addr,
                       const char *child_out,
                       const char *status_msg, int status_err,
                       int *cmdbar_row_out)
{
    clear();
    int row = 0;
    row = panel_brand(row, TUI_W);
    row = panel_registers(row, 0, TUI_W, pid);
    row = panel_execution(row, 0, TUI_W, pid, ctx);
    row = panel_watches_bp(row, 0, TUI_W, TUI_SPLIT,
                           wp, wp_count, bp, bp_count, ctx, hit_addr);

    // Info row: status message takes priority; fall back to last child stdout (orange).
    if (status_msg && status_msg[0]) {
        if (status_err) attron(COLOR_PAIR(CP_HIT));
        mvprintw(row, 0, "%.*s", TUI_W - 1, status_msg);
        if (status_err) attroff(COLOR_PAIR(CP_HIT));
    } else if (child_out && child_out[0]) {
        attron(COLOR_PAIR(CP_ORANGE));
        mvprintw(row, 0, "%.*s", TUI_W - 1, child_out);
        attroff(COLOR_PAIR(CP_ORANGE));
    }
    row++;

    // Command prompt
    mvprintw(row, 0, "[DeepDig] : ");
    *cmdbar_row_out = row;
    refresh();
}

//  entry point.

void tui_control_loop(pid_t child_pid,
                      breakpoint_table **breakpoint_cache_array,
                      int *bp_count, int *bp_capacity,
                      link_context *symbol_context,
                      int child_stdout_fd)
{
    initscr();
    noecho();
    curs_set(1);
    start_color();
    use_default_colors();

    short orange = (COLORS >= 256) ? 208 : COLOR_YELLOW;
    init_pair(CP_ORANGE,  orange,        -1);
    init_pair(CP_ADDR,    COLOR_CYAN,    -1);
    init_pair(CP_CURLINE, COLOR_MAGENTA, -1);
    init_pair(CP_HIT,     COLOR_RED,     -1);
    init_pair(CP_ENABLED, COLOR_GREEN,   -1);

    int max_y, max_x;
    getmaxyx(stdscr, max_y, max_x);
    if (max_x < TUI_W || max_y < TUI_MIN_H) {
        endwin();
        fprintf(stderr, "Terminal too small (need %dx%d, got %dx%d).\n",
                TUI_W, TUI_MIN_H, max_x, max_y);
        return;
    }

    watchpoint_table wp_cache[WP_MAX];
    memset(wp_cache, 0, sizeof(wp_cache));
    int wp_count = 0;

    if (child_stdout_fd >= 0)
        fcntl(child_stdout_fd, F_SETFL, O_NONBLOCK);

    int      status;
    char     input[64];
    char     status_msg[128] = "";
    int      status_err      = 0;
    uint64_t hit_addr        = 0;
    int      cmdbar_row      = 0;
    char     child_out[TUI_W] = "";

    for (;;) {
        render_all(child_pid, symbol_context,
                   wp_cache, wp_count,
                   *breakpoint_cache_array, *bp_count,
                   hit_addr, child_out, status_msg, status_err, &cmdbar_row);

        echo();
        mvgetnstr(cmdbar_row, 12, input, (int)sizeof(input) - 1);
        noecho();
        status_msg[0] = '\0';
        status_err    = 0;

        //  step-into.
        if (strcmp(input, "dig") == 0 || strcmp(input, "d") == 0) {
            hit_addr = 0;
            ptrace(PTRACE_SINGLESTEP, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);
            drain_child_out(child_stdout_fd, child_out, sizeof(child_out));
            if (!WIFSTOPPED(status)) { endwin(); printf("Child exited: %d\n", WEXITSTATUS(status)); return; }

        //  step-over.
        } else if (strcmp(input, "go") == 0 || strcmp(input, "g") == 0) {
            hit_addr = 0;
            struct user_regs_struct regs;
            ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
            if ((unsigned char)(core_read_memory(child_pid, regs.rip) & 0xFF) == 0xE8) {
                uint64_t next = regs.rip + 5;
                long orig = core_read_memory(child_pid, next);
                core_write_memory(child_pid, next, (orig & ~0xFF) | 0xCC);
                ptrace(PTRACE_CONT, child_pid, NULL, NULL);
                waitpid(child_pid, &status, 0);
                core_write_memory(child_pid, next, orig);
                ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
                regs.rip -= 1;
                ptrace(PTRACE_SETREGS, child_pid, NULL, &regs);
            } else {
                ptrace(PTRACE_SINGLESTEP, child_pid, NULL, NULL);
                waitpid(child_pid, &status, 0);
            }
            drain_child_out(child_stdout_fd, child_out, sizeof(child_out));
            if (!WIFSTOPPED(status)) { endwin(); printf("Child exited: %d\n", WEXITSTATUS(status)); return; }

        //  continue.
        } else if (strcmp(input, "run") == 0 || strcmp(input, "r") == 0) {
            hit_addr = 0;
            ptrace(PTRACE_CONT, child_pid, NULL, NULL);
            waitpid(child_pid, &status, 0);
            drain_child_out(child_stdout_fd, child_out, sizeof(child_out));
            if (WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP) {
                unsigned long dr6 = ptrace(PTRACE_PEEKUSER, child_pid,
                                           offsetof(struct user, u_debugreg[6]), 0);
                if (dr6 & 0xF) {
                    for (int i = 0; i < wp_count; i++) {
                        if (wp_cache[i].active && (dr6 & (1UL << wp_cache[i].debug_register_index)))
                            snprintf(status_msg, sizeof(status_msg),
                                     "Watchpoint %d hit @ 0x%lx", i, (unsigned long)wp_cache[i].address);
                    }
                    ptrace(PTRACE_POKEUSER, child_pid, offsetof(struct user, u_debugreg[6]), 0);
                } else {
                    struct user_regs_struct regs;
                    ptrace(PTRACE_GETREGS, child_pid, NULL, &regs);
                    hit_addr = regs.rip - 1;
                    bp_hit(child_pid, *breakpoint_cache_array, *bp_count);
                }
            } else if (!WIFSTOPPED(status)) {
                endwin();
                printf("Child exited: %d\n", WEXITSTATUS(status));
                return;
            }

        //  set breakpoint.
        } else if (strncmp(input, "halt ", 5) == 0 || strncmp(input, "h ", 2) == 0) {
            char *arg   = strchr(input, ' ') + 1;
            char *colon = strchr(arg, ':');
            uint64_t addr = 0;
            if (colon) {
                *colon = '\0';
                uint32_t ln = (uint32_t)strtoul(colon + 1, NULL, 10);
                if (symbol_context) addr = link_resolve_line(symbol_context, arg, ln);
                *colon = ':';
            }
            if (!addr && symbol_context) addr = link_resolve(symbol_context, arg);
            if (!addr) addr = strtoull(arg, NULL, 0);
            if (!addr) {
                snprintf(status_msg, sizeof(status_msg), "symbol not found: %s", arg);
                status_err = 1;
            } else {
                bp_set(child_pid, breakpoint_cache_array, bp_count, bp_capacity, addr);
                snprintf(status_msg, sizeof(status_msg), "Breakpoint set @ 0x%llx", (unsigned long long)addr);
            }

        //  set watchpoint. 
        } else if (strncmp(input, "watch ", 6) == 0 || strncmp(input, "wp ", 3) == 0) {
            char *arg   = strchr(input, ' ') + 1;
            char *colon = strchr(arg, ':');
            uint64_t addr = 0;
            if (colon) {
                *colon = '\0';
                uint32_t ln = (uint32_t)strtoul(colon + 1, NULL, 10);
                if (symbol_context) addr = link_resolve_line(symbol_context, arg, ln);
                *colon = ':';
            }
            if (!addr && symbol_context) addr = link_resolve(symbol_context, arg);
            if (!addr) addr = strtoull(arg, NULL, 0);
            if (!addr) {
                snprintf(status_msg, sizeof(status_msg), "symbol not found: %s", arg);
                status_err = 1;
            } else {
                wp_set(child_pid, wp_cache, &wp_count, addr);
                snprintf(status_msg, sizeof(status_msg), "Watchpoint set @ 0x%llx", (unsigned long long)addr);
            }

        //  delete bp / wp.
        } else if (strncmp(input, "delete ", 7) == 0 || strncmp(input, "del ", 4) == 0) {
            char *arg = strchr(input, ' ') + 1;
            int idx;
            if (strncmp(arg, "bp ", 3) == 0 && sscanf(arg + 3, "%d", &idx) == 1) {
                bp_delete(child_pid, *breakpoint_cache_array, bp_count, idx);
                snprintf(status_msg, sizeof(status_msg), "Breakpoint %d removed", idx);
            } else if (strncmp(arg, "wp ", 3) == 0 && sscanf(arg + 3, "%d", &idx) == 1) {
                wp_delete(child_pid, wp_cache, &wp_count, idx);
                snprintf(status_msg, sizeof(status_msg), "Watchpoint %d removed", idx);
            } else {
                snprintf(status_msg, sizeof(status_msg), "Usage: delete bp <n> | delete wp <n>");
                status_err = 1;
            }

        //  exit.
        } else if (strcmp(input, "exit") == 0 || strcmp(input, "e") == 0) {
            break;

        } else if (input[0] != '\0') {
            snprintf(status_msg, sizeof(status_msg),
                     "Commands: dig  go  run  halt <sym|file:line|addr>  watch <addr>  delete bp/wp <n>  exit");
        }
    }

    endwin();
}
