#define _POSIX_C_SOURCE 200809L
#include "monitor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <ctype.h>
#include <unistd.h>
#include <signal.h>

static int g_pin_pid = -1;
void toggle_pin(int pid) { g_pin_pid = (g_pin_pid == pid) ? -1 : pid; }
int get_pin_pid() { return g_pin_pid; }
void send_signal(int pid, int sig)
{
    if (pid > 0)
        kill(pid, sig);
}

void get_cpu_data(CpuData *d)
{
    FILE *fp = fopen("/proc/stat", "r");
    if (!fp)
        return;
    char buf[512];
    if (fgets(buf, sizeof(buf), fp))
    {
        memset(d, 0, sizeof(CpuData));
        sscanf(buf, "cpu %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu",
               &d->user, &d->nice, &d->system, &d->idle,
               &d->iowait, &d->irq, &d->softirq, &d->steal,
               &d->guest, &d->guest_nice);
    }
    fclose(fp);
}

double calculate_cpu_usage(CpuData *prev, CpuData *curr, unsigned long long *total_diff_out)
{
    unsigned long long prev_total = prev->user + prev->nice + prev->system + prev->idle +
                                    prev->iowait + prev->irq + prev->softirq + prev->steal;
    unsigned long long curr_total = curr->user + curr->nice + curr->system + curr->idle +
                                    curr->iowait + curr->irq + curr->softirq + curr->steal;

    unsigned long long prev_idle = prev->idle + prev->iowait;
    unsigned long long curr_idle = curr->idle + curr->iowait;

    unsigned long long total_diff = curr_total - prev_total;
    unsigned long long idle_diff = curr_idle - prev_idle;

    if (total_diff_out)
        *total_diff_out = total_diff;

    unsigned long long used_diff = total_diff - idle_diff;

    return (total_diff == 0) ? 0.0 : ((double)used_diff / total_diff) * 100.0;
}

void get_memory_info(MemInfo *m)
{
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp)
        return;
    char buf[128];
    long t = 0, a = 0;
    while (fgets(buf, sizeof(buf), fp))
    {
        if (strncmp(buf, "MemTotal:", 9) == 0)
            sscanf(buf, "MemTotal: %ld", &t);
        if (strncmp(buf, "MemAvailable:", 13) == 0)
            sscanf(buf, "MemAvailable: %ld", &a);
    }
    fclose(fp);
    m->total = t / 1024;
    m->available = a / 1024;
    m->used = m->total - m->available;
    m->usage_percent = (t > 0) ? ((double)m->used / m->total * 100.0) : 0.0;
}

int cmp_pid(const void *a, const void *b)
{
    int pa = ((ProcInfo *)a)->pid, pb = ((ProcInfo *)b)->pid;
    if (pa == g_pin_pid)
        return -1;
    if (pb == g_pin_pid)
        return 1;
    return pa - pb;
}
int cmp_mem(const void *a, const void *b)
{
    if (((ProcInfo *)a)->pid == g_pin_pid)
        return -1;
    if (((ProcInfo *)b)->pid == g_pin_pid)
        return 1;
    return ((ProcInfo *)b)->rss - ((ProcInfo *)a)->rss;
}
int cmp_cpu(const void *a, const void *b)
{
    if (((ProcInfo *)a)->pid == g_pin_pid)
        return -1;
    if (((ProcInfo *)b)->pid == g_pin_pid)
        return 1;
    return (((ProcInfo *)b)->cpu_usage > ((ProcInfo *)a)->cpu_usage) ? 1 : -1;
}

int get_process_list(ProcInfo *procs, ProcInfo *prev_procs, int prev_count, int max_cnt, SortMode mode, double elapsed_sec)
{
    long hz = sysconf(_SC_CLK_TCK);
    long num_cores = sysconf(_SC_NPROCESSORS_ONLN);

    if (hz < 1)
        hz = 100;
    if (num_cores < 1)
        num_cores = 1;

    if (elapsed_sec <= 0.0001)
        elapsed_sec = 1.0;

    DIR *dir = opendir("/proc");
    if (!dir)
        return 0;

    struct dirent *ent;
    char path[512], buf[1024];
    int count = 0;

    while ((ent = readdir(dir)) && count < max_cnt)
    {
        if (!isdigit(*ent->d_name))
            continue;

        snprintf(path, sizeof(path), "/proc/%s/stat", ent->d_name);
        FILE *fp = fopen(path, "r");
        if (!fp)
            continue;

        if (fgets(buf, sizeof(buf), fp))
        {
            char *r_par = strrchr(buf, ')');
            if (r_par)
            {
                *r_par = '\0';
                char *l_par = strchr(buf, '(');
                strcpy(procs[count].name, l_par ? l_par + 1 : "Unknown");
                procs[count].pid = atoi(ent->d_name);

                char state;
                unsigned long long u, s;

                sscanf(r_par + 2,
                       "%c %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s "
                       "%llu %llu %*s %*s %*s %*s %*s %*s %*s %*s %ld",
                       &state, &u, &s, &procs[count].rss);

                procs[count].state = state;
                procs[count].cpu_time = u + s;
                procs[count].cpu_usage = 0.0;

                if (prev_procs)
                {
                    for (int k = 0; k < prev_count; k++)
                    {
                        if (prev_procs[k].pid == procs[count].pid)
                        {
                            unsigned long long proc_diff = 0;
                            if (procs[count].cpu_time >= prev_procs[k].cpu_time)
                                proc_diff = procs[count].cpu_time - prev_procs[k].cpu_time;
                            double cpu_seconds = (double)proc_diff / hz;
                            double total_capacity = num_cores * elapsed_sec;
                            procs[count].cpu_usage = (cpu_seconds / total_capacity) * 100.0;

                            if (procs[count].cpu_usage > 100.0)
                                procs[count].cpu_usage = 100.0;
                            break;
                        }
                    }
                }
                count++;
            }
        }
        fclose(fp);
    }
    closedir(dir);

    if (mode == SORT_MEM)
        qsort(procs, count, sizeof(ProcInfo), cmp_mem);
    else if (mode == SORT_CPU)
        qsort(procs, count, sizeof(ProcInfo), cmp_cpu);
    else
        qsort(procs, count, sizeof(ProcInfo), cmp_pid);

    return count;
}