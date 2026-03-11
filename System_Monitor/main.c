#include "monitor.h"
#include <ncurses.h>
#include <unistd.h>
#include <string.h>
#include <locale.h>
#include <signal.h>
#include <time.h>
#include <sys/time.h>
#include <stdlib.h>

#define CP_DEFAULT 1
#define CP_GREEN 2
#define CP_YELLOW 3
#define CP_RED 4
#define CP_SELECT 5
#define CP_POPUP 6
#define CP_HEADER 7
#define CP_PINNED 8

const char *MSG_DEFAULT = "Sort: [n]PID [m]MEM [t]CPU% | [p]Pin | [k]Signal | [q]Quit";

int g_msg_timer = 0;
char g_status_msg[512];
void handle_sigint(int sig)
{
    (void)sig; 
    endwin(); 
    printf("\n key (Ctrl+C)\n");
    exit(0);   
}

void draw_bar(int y, int x, int w, double val, const char *label)
{
    mvprintw(y, x, "%-10s [", label);
    int bar_len = w - 15;
    if (bar_len < 0)
        bar_len = 0;

    int filled = (int)((val / 100.0) * bar_len);
    if (filled > bar_len)
        filled = bar_len;

    int color = (val > 80.0) ? CP_RED : (val > 50.0) ? CP_YELLOW
                                                     : CP_GREEN;

    attron(COLOR_PAIR(color));
    for (int i = 0; i < bar_len; i++)
        addch(i < filled ? '|' : '.');
    attroff(COLOR_PAIR(color));
    printw("] %.1f%%", val);
}

void draw_system_info(double cpu_per, MemInfo *mem)
{
    attron(COLOR_PAIR(CP_DEFAULT));
    mvprintw(1, 2, "=== My-Top: System Monitor ===");

    draw_bar(3, 4, COLS - 10, cpu_per, "CPU Usage");
    draw_bar(4, 4, COLS - 10, mem->usage_percent, "MEM Usage");
    mvprintw(5, 16, "(Used: %ld MB / Total: %ld MB)", mem->used, mem->total);
    attroff(COLOR_PAIR(CP_DEFAULT));
}

void draw_process_table(ProcInfo *procs, int count, int sel_row, int start_idx, SortMode sort)
{
    attron(COLOR_PAIR(CP_HEADER));
    mvhline(7, 1, ' ', COLS - 2);
    mvprintw(7, 4, "%-8s %-20s %-6s %-10s %-10s",
             (sort == SORT_PID) ? "*PID" : "PID", "NAME", "STATE",
             (sort == SORT_MEM) ? "*MEM(MB)" : "MEM(MB)",
             (sort == SORT_CPU) ? "*CPU%" : "CPU%");
    attroff(COLOR_PAIR(CP_HEADER));

    int list_h = LINES - 11;
    if (list_h <= 0)
        return;

    long page_size = sysconf(_SC_PAGESIZE) / 1024;

    for (int i = 0; i < list_h; i++)
    {
        int idx = start_idx + i;
        if (idx >= count)
            break;

        bool is_pin = (procs[idx].pid == get_pin_pid());
        bool is_select = (idx == sel_row);

        int color = CP_DEFAULT;
        if (is_select)
            color = CP_SELECT;
        else if (is_pin)
            color = CP_PINNED;
        else if (procs[idx].state == 'R')
            color = CP_GREEN;

        attron(COLOR_PAIR(color));
        if (is_pin)
            attron(A_BOLD);

        char name_buf[256];
        snprintf(name_buf, sizeof(name_buf), "%s%s", is_pin ? "* " : "", procs[idx].name);

        double mem_mb = (procs[idx].rss * page_size) / 1024.0;
        mvprintw(8 + i, 4, "%-8d %-20.20s %-6c %-10.1f %6.1f%%",
                 procs[idx].pid, name_buf, procs[idx].state, mem_mb, procs[idx].cpu_usage);

        if (is_pin)
            attroff(A_BOLD);
        attroff(COLOR_PAIR(color));
    }
}
void draw_status_and_popup(bool show_popup)
{
    mvhline(LINES - 3, 1, ACS_HLINE, COLS - 2);
    mvprintw(LINES - 2, 2, "MSG: %s", (g_msg_timer > 0) ? g_status_msg : MSG_DEFAULT);
    if (g_msg_timer > 0)
        g_msg_timer--;

    if (show_popup)
    {
        int w = 40, h = 10, y = (LINES - h) / 2, x = (COLS - w) / 2;
        attron(COLOR_PAIR(CP_POPUP));
        for (int i = 0; i < h; i++)
            mvhline(y + i, x, ' ', w);
        box(subwin(stdscr, h, w, y, x), 0, 0);
        mvprintw(y + 1, x + 2, "=== SIGNAL MENU ===");
        mvprintw(y + 3, x + 2, "[1] TERM  [2] KILL");
        mvprintw(y + 4, x + 2, "[3] INT   [4] STOP");
        mvprintw(y + 5, x + 2, "[5] CONT");
        mvprintw(y + 7, x + 2, "ESC: Cancel");
        attroff(COLOR_PAIR(CP_POPUP));
    }
}

int main()
{
    setlocale(LC_ALL, "");
    initscr();
    noecho();
    curs_set(0);
    start_color();
    use_default_colors();
    keypad(stdscr, TRUE);
    timeout(50);
    signal(SIGINT, handle_sigint);

    init_pair(CP_DEFAULT, COLOR_WHITE, -1);
    init_pair(CP_GREEN, COLOR_GREEN, -1);
    init_pair(CP_YELLOW, COLOR_YELLOW, -1);
    init_pair(CP_RED, COLOR_RED, -1);
    init_pair(CP_SELECT, COLOR_BLACK, COLOR_CYAN);
    init_pair(CP_POPUP, COLOR_WHITE, COLOR_BLUE);
    init_pair(CP_HEADER, COLOR_BLACK, COLOR_WHITE);
    init_pair(CP_PINNED, COLOR_MAGENTA, -1);

    CpuData prev_cpu, curr_cpu;
    MemInfo mem;
    ProcInfo procs[MAX_PROCESSES];
    ProcInfo prev_procs[MAX_PROCESSES];
    int prev_proc_cnt = 0;

    int proc_cnt = 0, sel = 0, start_idx = 0;
    double cpu_per = 0.0;
    SortMode sort = SORT_PID;
    bool popup = false;

    struct timeval last_tv, curr_tv;
    gettimeofday(&last_tv, NULL);

    bool force_update = true;

    get_cpu_data(&prev_cpu);
    memset(prev_procs, 0, sizeof(prev_procs));

    while (1)
    {
        gettimeofday(&curr_tv, NULL);

        double elapsed = (curr_tv.tv_sec - last_tv.tv_sec) +
                         (curr_tv.tv_usec - last_tv.tv_usec) / 1000000.0;

        if (force_update || (elapsed >= 1.0))
        {
            if (force_update)
                elapsed = 1.0;

            get_cpu_data(&curr_cpu);
            get_memory_info(&mem);
            unsigned long long total_diff = 0;
            cpu_per = calculate_cpu_usage(&prev_cpu, &curr_cpu, &total_diff);
            prev_cpu = curr_cpu;

            proc_cnt = get_process_list(procs, prev_procs, prev_proc_cnt, MAX_PROCESSES, sort, elapsed);

            memcpy(prev_procs, procs, sizeof(ProcInfo) * proc_cnt);
            prev_proc_cnt = proc_cnt;

            last_tv = curr_tv;
            force_update = false;

            if (sel >= proc_cnt)
                sel = proc_cnt - 1;
            if (sel < 0)
                sel = 0;
        }
        erase();
        box(stdscr, 0, 0);
        draw_system_info(cpu_per, &mem);
        int list_h = LINES - 11;
        if (list_h > 0)
        {
            if (sel >= start_idx + list_h)
                start_idx = sel - list_h + 1;
            if (sel < start_idx)
                start_idx = sel;
        }
        draw_process_table(procs, proc_cnt, sel, start_idx, sort);
        draw_status_and_popup(popup);
        refresh();
        int ch = getch();
        if (ch == ERR)
            continue;

        if (popup)
        {
            if (ch == 27)
            {
                popup = false;
                strcpy(g_status_msg, "Cancelled");
                g_msg_timer = 20;
            }
            else if (ch >= '1' && ch <= '5')
            {
                int sigs[] = {SIGTERM, SIGKILL, SIGINT, SIGSTOP, SIGCONT};
                if (sel >= 0 && sel < proc_cnt)
                {
                    send_signal(procs[sel].pid, sigs[ch - '1']);
                    sprintf(g_status_msg, "Signal Sent to %d", procs[sel].pid);
                }
                g_msg_timer = 30;
                popup = false;
            }
        }
        else
        {
            switch (ch)
            {
            case 'q':
            case 'Q':
                endwin();
                return 0;

            case KEY_UP:
                if (sel > 0)
                    sel--;
                break;
            case KEY_DOWN:
                if (sel < proc_cnt - 1)
                    sel++;
                break;

            case '\t':
                sel += 15;
                if (sel >= proc_cnt)
                    sel = proc_cnt - 1;
                break;
            case KEY_BTAB:
                sel -= 15;
                if (sel < 0)
                    sel = 0;
                break;

            case 'k':
            case 'K':
                popup = true;
                break;
            case 'p':
            case 'P':
                if (sel >= 0 && sel < proc_cnt)
                {
                    toggle_pin(procs[sel].pid);
                    sprintf(g_status_msg, "Pin/Unpin PID %d", procs[sel].pid);
                    force_update = true;
                    g_msg_timer = 20;
                }
                break;

            case 'n':
            case 'N':
                sort = SORT_PID;
                sel = 0;
                strcpy(g_status_msg, "Sort: PID");
                force_update = true;
                g_msg_timer = 15;
                break;
            case 'm':
            case 'M':
                sort = SORT_MEM;
                sel = 0;
                strcpy(g_status_msg, "Sort: MEM");
                force_update = true;
                g_msg_timer = 15;
                break;
            case 't':
            case 'T':
                sort = SORT_CPU;
                sel = 0;
                strcpy(g_status_msg, "Sort: CPU %");
                force_update = true;
                g_msg_timer = 15;
                break;
            }
        }
    }
}