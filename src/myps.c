#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

#define VERSION "1.0.0"
#define USAGE "usage: %s [-s STATES] [-p PID] [-t] [-w SEC] [--version]\n"

#define CMD_MAX 80
typedef struct {            
    int pid;
    int ppid;
    char state;
    long rss;
    char name[256];
    char cmd[CMD_MAX + 1];
} Process;


static volatile sig_atomic_t flag = 0;


void on_signal (int sig) {
    (void)sig;
    flag = 1;
}


int is_number(char *name) {
    if (!name || name[0] == '\0')
        return 0;


    for (int i = 0; name[i] != '\0'; i++)
        if (name[i] < '0' || name[i] > '9')
            return 0;


    return 1;
}


int read_status(int pid, Process* p) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/status", pid);


    FILE* file = fopen(path, "r");
    if (file == NULL)
        return 1;
   
    p->pid = pid;
    p->ppid = 0;
    p->state = '0';
    p->rss = 0;
    p->name[0] = '\0';
    p->cmd[0] = '\0';


    char line[512];


    while(fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "Name:", 5) == 0)
            sscanf(line, "Name: %255[^\n]", p->name);                
        else if (strncmp(line, "State:", 6) == 0)
            sscanf(line, "State: %c", &p->state);                          
        else if (strncmp(line, "PPid:", 5) == 0)
            sscanf(line, "PPid: %d", &p->ppid);
        else if (strncmp(line, "VmRSS:", 6) == 0)
            sscanf(line, "VmRSS: %ld", &p->rss);
    }


    fclose(file);
    return 0;
}


int read_cmdline(Process* p) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", p->pid);


    FILE* file = fopen(path, "r");
    int n = 0;
   
    if (file != NULL) {
        n = fread(p->cmd, 1, CMD_MAX, file);
        fclose(file);
   }
   
    if (n == 0) {
        snprintf(p->cmd, sizeof(p->cmd), "[%.*s]", CMD_MAX - 2, p->name);
        return 1;
    }


    while (n > 0 && p->cmd[n-1] == '\0')
        n--;


    for (int i = 0; i < n; i++)
        if (p->cmd[i] == '\0')
            p->cmd[i] = ' ';
    p->cmd[n] = '\0';


    return 0;
}


int sort(const void* left, const void* right) {
    const Process* a = left;
    const Process* b = right;


    if (a->pid < b->pid)
        return -1;
    if (a->pid > b->pid)
        return 1;
    return 0;
}


int collect(char* states, int w_pid, int w_cmd, Process** out, int* out_count) {
    DIR* dir = opendir("/proc");
    if (dir == NULL) {
        fprintf(stderr, "невозможно получить доступ к директории\n");
        return 1;
    }


    struct dirent* entry;
    Process* list = NULL;
    int count = 0;
    int cap = 0;
    int found = 0;


    while ((entry = readdir(dir)) != NULL) {
        Process p;


        if (!is_number(entry->d_name))
            continue;
        if (read_status(atoi(entry->d_name), &p) != 0)
            continue;


        if (w_pid != -1) {
            if (p.pid != w_pid)
                continue;
            found = 1;
        }
        if (states != NULL && strchr(states, p.state) == NULL)
            continue;
        if (w_cmd)
              read_cmdline(&p);


        if (count == cap) {
            int new_cap = cap ? cap * 2 : 128;
            Process* tmp = realloc(list, new_cap * sizeof(*list));
           
            if (tmp == NULL) {
                fprintf(stderr, "ошибка выделения памяти\n");
                free(list);
                closedir(dir);
                return 1;
            }


            list = tmp;
            cap = new_cap;
        }
        list[count++] = p;
    }
    closedir(dir);


    if (w_pid != -1 && !found) {
        fprintf(stderr, "не существует процесса: %d\n", w_pid);
        free(list);
        return 3;
    }

    if (count > 1)
    	qsort(list, count, sizeof(*list), sort);


    *out = list;
    *out_count = count;
    return 0;
}


int table(char* states, int w_pid) {
    Process* list = NULL;
    int count = 0;
    int rc = collect(states, w_pid, 1, &list, &count);
   
    if (rc)
        return rc;


    int width_name = strlen("NAME");


    for (int i = 0; i < count; i++) {
        int len = strlen(list[i].name);


        if (len > width_name)
            width_name = len;
    }


    printf("%7s %7s %s %10s %-*s %s\n",
           "PID", "PPID", "S", "RSS(KiB)", width_name, "NAME", "CMD");


    for (int i = 0; i < count; i++)
        printf("%7d %7d %c %10ld %-*s %s\n", list[i].pid, list[i].ppid, list[i].state, list[i].rss, width_name, list[i].name, list[i].cmd);
    printf("Total: %d\n", count);


    free(list);
    return 0;
}


void branch(Process* list, int count, int idx, int level)
{
    Process* p = &list[idx];


    printf("%*s%d %s", level * 2, "", p->pid, p->name);
    if (p->state == 'T' || p->state == 'Z')
        printf(" [%c]", p->state);
    printf("\n");


    for (int j = 0; j < count; j++) {
        if (j != idx && list[j].ppid == p->pid)
            branch(list, count, j, level + 1);
    }
}


int make_tree(void) {
    Process* list = NULL;
    int count = 0;
    int rc = collect(NULL, -1, 0, &list, &count);


    if (rc)
        return rc;


    for (int i = 0; i < count; i++) {
        int parent = 0;


        for (int j = 0; j < count; j++) {
            if (list[j].pid == list[i].ppid) {
                parent = 1;
                break;
            }
        }


        if (list[i].ppid == 0 || !parent)
            branch(list, count, i, 0);
    }


    free(list);
    return 0;
}

const char *get_state_name(char state) {
    switch (state) {
        case 'R':
            return "Running";
        case 'S':
            return "Sleeping";
        case 'T':
            return "Stopped";
        case 'Z':
            return "Zombie";
        case 'D':
            return "Uninterruptible sleep";
        case 'I':
            return "Idle";
        case 't':
            return "Tracing stop";
        case 'X':
            return "Dead";
        default:
            return "Unknown";
    }
}

int main(int argc, char* argv[]) {
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("myps %s\n", VERSION);
        return 0;
    }

    char *states = NULL;        /* фильтр по состояниям (-s) */
    int w_pid = -1;          /* фильтр по PID (-p) */
    int tree = 0;               /* режим дерева (-t) */
    int time = 0;              /* период обновления в секундах (-w) */
    int opt;


                        //типо нужен opterr
    while ((opt = getopt(argc, argv, "s:p:tw:")) != -1) {
        switch (opt) {
        case 's':
            states = optarg;
            break;


        case 'p':
            if (!is_number(optarg)) {
                fprintf(stderr, USAGE, argv[0]);    
                return 2;
            }
            w_pid = atoi(optarg);
            break;


        case 't':
            tree = 1;
            break;


        case 'w':
            if (!is_number(optarg) || atoi(optarg) <= 0) {
                fprintf(stderr, USAGE, argv[0]);
                return 2;
            }
            time = atoi(optarg);
            break;


        default:  
            fprintf(stderr, USAGE, argv[0]);
            return 2;
        }
    }


    if (tree)
        return make_tree();


    if (time > 0) {
        signal(SIGINT, on_signal);
        while (!flag) {
            int rc;
            printf("\033[H\033[J");


            rc = table(states, w_pid);


            if (rc != 0)
                return rc;


            fflush(stdout);


            if (!flag)
                sleep(time);
        }
        fprintf(stderr, "bye\n");
        return 130;
    }


    return table(states, w_pid);
}

