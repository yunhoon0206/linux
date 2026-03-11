#ifndef MONITOR_H
#define MONITOR_H

#include <stdio.h>

#define MAX_PROCESSES 1024

typedef enum
{
    SORT_PID,
    SORT_MEM,
    SORT_CPU
} SortMode;

typedef struct
{
    unsigned long long user;
    unsigned long long nice;
    unsigned long long system;
    unsigned long long idle;
    unsigned long long iowait;
    unsigned long long irq;
    unsigned long long softirq;
    unsigned long long steal;
    unsigned long long guest;
    unsigned long long guest_nice;
} CpuData;

typedef struct
{
    long total, used, available;
    double usage_percent;
} MemInfo;

typedef struct
{
    int pid;
    char name[64];
    char state;
    long rss;
    unsigned long long cpu_time;
    double cpu_usage;
} ProcInfo;

void get_cpu_data(CpuData *data);
double calculate_cpu_usage(CpuData *prev, CpuData *curr, unsigned long long *total_diff_out);
void get_memory_info(MemInfo *mem);

int get_process_list(ProcInfo *procs, ProcInfo *prev_procs, int prev_count, int max_count, SortMode mode, double elapsed_sec);

void send_signal(int pid, int signal);
void toggle_pin(int pid);
int get_pin_pid();

#endif