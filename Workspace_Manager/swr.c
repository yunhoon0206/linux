#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <ctype.h>
#include <linux/limits.h>
#include <sys/types.h>
#include <sys/wait.h>

#define DEFAULT_SAVE_FILE ".swr_session"
#define PROC_DIR "/proc"
#define MAX_CMD_LEN 8192
#define MAX_SAVED_ITEMS 200

typedef struct
{
    char cmd_line[MAX_CMD_LEN];
} ProcessInfo;

const char *TARGET_CMDS[] = {"vim", "less", NULL};

int load_items_from_file(const char *filename, ProcessInfo *items)
{
    int fd = open(filename, O_RDONLY);
    if (fd == -1)
        return 0;

    int count = 0;
    while (count < MAX_SAVED_ITEMS && read(fd, &items[count], sizeof(ProcessInfo)) > 0)
    {
        count++;
    }
    close(fd);
    return count;
}

int is_target_process(const char *cmd_line)
{
    char cmd_copy[MAX_CMD_LEN];
    strncpy(cmd_copy, cmd_line, MAX_CMD_LEN);
    cmd_copy[MAX_CMD_LEN - 1] = '\0';

    char *prog_name = strtok(cmd_copy, " ");
    if (prog_name == NULL)
        return 0;

    char *short_name = strrchr(prog_name, '/');
    short_name = (short_name != NULL) ? short_name + 1 : prog_name;

    for (int i = 0; TARGET_CMDS[i] != NULL; i++)
    {
        if (strcmp(short_name, TARGET_CMDS[i]) == 0)
            return 1;
    }
    return 0;
}

int get_absolute_cmdline(const char *pid_str, char *out_buffer)
{
    char path[512], cwd_link[512], cwd_path[PATH_MAX], buffer[MAX_CMD_LEN];

    snprintf(path, sizeof(path), "%s/%s/cmdline", PROC_DIR, pid_str);
    int fd = open(path, O_RDONLY);
    if (fd == -1)
        return 0;

    int len = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);
    if (len <= 0)
        return 0;

    for (int i = 0; i < len; i++)
        if (buffer[i] == '\0')
            buffer[i] = ' ';
    buffer[len] = '\0';

    if (!is_target_process(buffer))
        return 0;

    snprintf(cwd_link, sizeof(cwd_link), "%s/%s/cwd", PROC_DIR, pid_str);
    ssize_t cwd_len = readlink(cwd_link, cwd_path, sizeof(cwd_path) - 1);
    if (cwd_len == -1)
        return 0;
    cwd_path[cwd_len] = '\0';

    char *cmd_name = strtok(buffer, " ");
    char *arg_name = strtok(NULL, " ");

    if (arg_name != NULL)
    {
        if (arg_name[0] == '/')
            snprintf(out_buffer, MAX_CMD_LEN, "%s %s", cmd_name, arg_name);
        else
            snprintf(out_buffer, MAX_CMD_LEN, "%s %s/%s", cmd_name, cwd_path, arg_name);
    }
    else
    {
        snprintf(out_buffer, MAX_CMD_LEN, "%s", cmd_name);
    }
    return 1;
}

int get_running_processes(ProcessInfo *items)
{
    DIR *dir;
    struct dirent *entry;
    char full_cmd[MAX_CMD_LEN];
    int count = 0;

    dir = opendir(PROC_DIR);
    if (!dir)
        return 0;

    while ((entry = readdir(dir)) != NULL && count < MAX_SAVED_ITEMS)
    {
        if (!isdigit(*entry->d_name))
            continue;

        if (get_absolute_cmdline(entry->d_name, full_cmd))
        {
            if (strstr(full_cmd, "swr") != NULL)
                continue;

            strncpy(items[count].cmd_line, full_cmd, MAX_CMD_LEN - 1);
            items[count].cmd_line[MAX_CMD_LEN - 1] = '\0';
            count++;
        }
    }
    closedir(dir);
    return count;
}
void list_workspace(const char *filename)
{
    ProcessInfo items[MAX_SAVED_ITEMS];
    int count = load_items_from_file(filename, items);

    printf("========================================\n");
    printf(" [CONTENTS] '%s'\n", filename);
    printf("========================================\n");

    if (count == 0)
    {
        printf(" (저장된 작업이 없습니다)\n");
    }
    else
    {
        for (int i = 0; i < count; i++)
        {
            printf(" %d. %s\n", i + 1, items[i].cmd_line);
        }
    }
    printf("========================================\n");
}

void delete_workspace_item(const char *filename)
{
    ProcessInfo items[MAX_SAVED_ITEMS];
    int count = load_items_from_file(filename, items);

    if (count == 0)
    {
        printf("[ERROR] '%s' 파일을 찾을 수 없거나 비어있습니다.\n", filename);
        return;
    }

    list_workspace(filename);

    char input[100];
    printf("\n삭제할 번호를 입력하세요 (쉼표로 구분, 예: 1,3): ");
    if (!fgets(input, sizeof(input), stdin))
        return;

    int to_delete[MAX_SAVED_ITEMS] = {0};
    char *token = strtok(input, ", ");
    int is_number(const char *str);

    while (token != NULL)
    {
        if (is_number(token))
        {
            int idx = atoi(token);
            if (idx >= 1 && idx <= count)
            {
                to_delete[idx - 1] = 1;
            }
        }
        token = strtok(NULL, ", ");
    }

    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1)
    {
        perror("파일 열기 실패");
        return;
    }

    int deleted_count = 0;
    for (int i = 0; i < count; i++)
    {
        if (to_delete[i] == 0)
        {
            write(fd, &items[i], sizeof(ProcessInfo));
        }
        else
        {
            printf("삭제됨: %s\n", items[i].cmd_line);
            deleted_count++;
        }
    }
    close(fd);
    printf(deleted_count > 0 ? "[INFO] 삭제 완료.\n" : "[INFO] 삭제된 항목이 없습니다.\n");
}

void save_workspace(const char *filename, int append_mode)
{
    ProcessInfo saved_items[MAX_SAVED_ITEMS];
    ProcessInfo running_items[MAX_SAVED_ITEMS];
    int saved_count = 0;
    int running_count = 0;
    int fd;

    if (append_mode)
    {
        saved_count = load_items_from_file(filename, saved_items);
        printf("[INFO] '%s'에 추가 저장(-add)...\n", filename);
        fd = open(filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
    else
    {
        printf("[INFO] '%s' 새로 저장(덮어쓰기)...\n", filename);
        fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    }

    if (fd == -1)
    {
        perror("open error");
        return;
    }
    running_count = get_running_processes(running_items);

    for (int i = 0; i < running_count; i++)
    {
        int is_duplicate = 0;
        for (int j = 0; j < saved_count; j++)
        {
            if (strcmp(saved_items[j].cmd_line, running_items[i].cmd_line) == 0)
            {
                is_duplicate = 1;
                break;
            }
        }

        if (!is_duplicate)
        {
            printf("  Saved: %s\n", running_items[i].cmd_line);
            write(fd, &running_items[i], sizeof(ProcessInfo));

            if (saved_count < MAX_SAVED_ITEMS)
            {
                saved_items[saved_count++] = running_items[i];
            }
        }
    }

    close(fd);
    printf("[INFO] 저장 완료.\n");
}

void load_workspace(const char *filename)
{
    ProcessInfo saved_items[MAX_SAVED_ITEMS];
    ProcessInfo running_items[MAX_SAVED_ITEMS];

    int saved_count = load_items_from_file(filename, saved_items);
    if (saved_count == 0)
    {
        printf("[ERROR] '%s' 파일을 찾을 수 없거나 비어있습니다.\n", filename);
        return;
    }

    int running_count = get_running_processes(running_items);

    printf("[INFO] 복구 시작 ('%s')...\n", filename);

    for (int i = 0; i < saved_count; i++)
    {
        int is_running = 0;
        for (int j = 0; j < running_count; j++)
        {
            if (strcmp(saved_items[i].cmd_line, running_items[j].cmd_line) == 0)
            {
                is_running = 1;
                break;
            }
        }

        if (is_running)
        {
            printf("  [SKIP] 이미 실행 중: %s\n", saved_items[i].cmd_line);
            continue;
        }

        printf("  Restoring: %s\n", saved_items[i].cmd_line);
        pid_t pid = fork();

        if (pid == 0)
        {
            char *new_args[64];
            int idx = 0;
            new_args[idx++] = "gnome-terminal";
            new_args[idx++] = "--";

            char *token = strtok(saved_items[i].cmd_line, " ");
            while (token != NULL && idx < 63)
            {
                new_args[idx++] = token;
                token = strtok(NULL, " ");
            }
            new_args[idx] = NULL;

            execvp("gnome-terminal", new_args);
            exit(1);
        }
        else if (pid > 0)
        {
            usleep(100000);
        }
    }
    printf("[INFO] 복구 완료.\n");
}

int is_number(const char *str)
{
    while (*str)
    {
        if (!isdigit(*str) && !isspace(*str))
            return 0;
        str++;
    }
    return 1;
}

int main(int argc, char *argv[])
{
    char filename[256];
    int append_mode = 0;
    char *custom_name = NULL;

    if (argc < 2)
    {
        printf("Usage: %s <command> [options] [name]\n", argv[0]);
        printf(" Commands:\n");
        printf("   save       : 현재 작업 상태 저장\n");
        printf("   load       : 저장된 작업 복구\n");
        printf("   -ls        : 저장된 작업 목록 보기\n");
        printf("   -del       : 저장된 작업 삭제\n");
        printf(" Options:\n");
        printf("   -add       : 기존 파일에 추가 저장 (save 전용)\n");
        return 1;
    }

    if (strcmp(argv[1], "-ls") == 0 || strcmp(argv[1], "-del") == 0)
    {
        if (argc >= 3)
        {
            snprintf(filename, sizeof(filename), "%s_%s", DEFAULT_SAVE_FILE, argv[2]);
        }
        else
        {
            strncpy(filename, DEFAULT_SAVE_FILE, sizeof(filename));
        }

        if (strcmp(argv[1], "-ls") == 0)
            list_workspace(filename);
        else
            delete_workspace_item(filename);

        return 0;
    }
    for (int i = 2; i < argc; i++)
    {
        if (strcmp(argv[i], "-add") == 0)
        {
            append_mode = 1;
        }
        else
        {
            custom_name = argv[i];
        }
    }

    if (custom_name)
    {
        snprintf(filename, sizeof(filename), "%s_%s", DEFAULT_SAVE_FILE, custom_name);
    }
    else
    {
        strncpy(filename, DEFAULT_SAVE_FILE, sizeof(filename));
    }

    if (strcmp(argv[1], "save") == 0)
    {
        save_workspace(filename, append_mode);
    }
    else if (strcmp(argv[1], "load") == 0)
    {
        load_workspace(filename);
    }
    else
    {
        printf("Unknown command: %s\n", argv[1]);
    }

    return 0;
}