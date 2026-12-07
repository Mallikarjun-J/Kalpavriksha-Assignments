#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define HASH_SIZE 101
#define MAX_NAME_LEN 64
#define MAX_LINE_LEN 256
#define MAX_KILLS 100

typedef enum
{
    STATE_READY,
    STATE_RUNNING,
    STATE_WAITING,
    STATE_TERMINATED
} ProcessState;

// Process Control Block
typedef struct
{
    int pid;
    char name[MAX_NAME_LEN];
    int burstTime;
    int cpuDone;
    int ioStart;
    int ioDuration;
    int ioRemaining;
    int ioDone;
    int completionTime;
    int killTime;
    int order;
    ProcessState state;
} PCB;

// Hash table node for PID -> PCB lookup
typedef struct HashEntry
{
    PCB *pcb;
    struct HashEntry *next;
} HashEntry;

// Linked list node for queues
typedef struct QueueNode
{
    PCB *pcb;
    struct QueueNode *next;
} QueueNode;

typedef struct
{
    QueueNode *front;
    QueueNode *rear;
} Queue;

typedef struct
{
    int pid;
    int killTime;
} KillEvent;

// Holds all scheduler data structures in one place
typedef struct
{
    HashEntry *pcbMap[HASH_SIZE];
    Queue ready;
    Queue waiting;
    Queue terminated;
    PCB *running;
    KillEvent kills[MAX_KILLS];
    int killCount;
    int processCount;
    int anyKilled;
} Scheduler;

void initQueue(Queue *q)
{
    q->front = NULL;
    q->rear = NULL;
}

int isQueueEmpty(Queue *q)
{
    return q->front == NULL;
}

void enqueue(Queue *q, PCB *pcb)
{
    QueueNode *node = malloc(sizeof(QueueNode));
    node->pcb = pcb;
    node->next = NULL;

    if (q->rear == NULL)
    {
        q->front = node;
        q->rear = node;
        return;
    }

    q->rear->next = node;
    q->rear = node;
}

PCB *dequeue(Queue *q)
{
    QueueNode *temp;
    PCB *pcb;

    if (q->front == NULL)
    {
        return NULL;
    }

    temp = q->front;
    pcb = temp->pcb;
    q->front = temp->next;

    if (q->front == NULL)
    {
        q->rear = NULL;
    }

    free(temp);
    return pcb;
}

// Remove a killed process from Ready or Waiting queue
void removeFromQueue(Queue *q, int pid)
{
    QueueNode *curr = q->front;
    QueueNode *prev = NULL;

    while (curr != NULL)
    {
        if (curr->pcb->pid == pid)
        {
            if (prev == NULL)
            {
                q->front = curr->next;
            }
            else
            {
                prev->next = curr->next;
            }

            if (curr == q->rear)
            {
                q->rear = prev;
            }

            free(curr);
            return;
        }
        prev = curr;
        curr = curr->next;
    }
}

int hashIndex(int pid)
{
    int idx = pid % HASH_SIZE;
    if (idx < 0)
    {
        idx = idx + HASH_SIZE;
    }
    return idx;
}

// Store PCB in hash map by PID
void hashPut(Scheduler *s, PCB *pcb)
{
    int idx = hashIndex(pcb->pid);
    HashEntry *entry = malloc(sizeof(HashEntry));

    entry->pcb = pcb;
    entry->next = s->pcbMap[idx];
    s->pcbMap[idx] = entry;
}

// Find PCB in hash map by PID
PCB *hashGet(Scheduler *s, int pid)
{
    int idx = hashIndex(pid);
    HashEntry *entry = s->pcbMap[idx];

    while (entry != NULL)
    {
        if (entry->pcb->pid == pid)
        {
            return entry->pcb;
        }
        entry = entry->next;
    }

    return NULL;
}

void initScheduler(Scheduler *s)
{
    int i;
    for (i = 0; i < HASH_SIZE; i++)
    {
        s->pcbMap[i] = NULL;
    }

    initQueue(&s->ready);
    initQueue(&s->waiting);
    initQueue(&s->terminated);
    s->running = NULL;
    s->killCount = 0;
    s->processCount = 0;
    s->anyKilled = 0;
}

PCB *createPCB(const char *name, int pid, int burstTime, int ioStart, int ioDuration, int order)
{
    PCB *pcb = malloc(sizeof(PCB));

    pcb->pid = pid;
    strncpy(pcb->name, name, MAX_NAME_LEN - 1);
    pcb->name[MAX_NAME_LEN - 1] = '\0';
    pcb->burstTime = burstTime;
    pcb->cpuDone = 0;
    pcb->ioStart = ioStart;
    pcb->ioDuration = ioDuration;
    pcb->ioRemaining = ioDuration;
    pcb->ioDone = 0;
    pcb->completionTime = -1;
    pcb->killTime = -1;
    pcb->order = order;
    pcb->state = STATE_READY;

    return pcb;
}

// Kill matching processes at the start of the current tick
void applyKills(Scheduler *s, int time)
{
    int i;

    for (i = 0; i < s->killCount; i++)
    {
        if (s->kills[i].killTime != time)
        {
            continue;
        }

        PCB *p = hashGet(s, s->kills[i].pid);
        if (p == NULL || p->state == STATE_TERMINATED)
        {
            continue;
        }

        if (s->running == p)
        {
            s->running = NULL;
        }
        else if (p->state == STATE_READY)
        {
            removeFromQueue(&s->ready, p->pid);
        }
        else if (p->state == STATE_WAITING)
        {
            removeFromQueue(&s->waiting, p->pid);
        }

        p->state = STATE_TERMINATED;
        p->killTime = time;
        p->completionTime = time;
        s->anyKilled = 1;

        enqueue(&s->terminated, p);
        printf("Time %2d: PID %d (%s) KILLED -> Terminated\n", time, p->pid, p->name);
    }
}

// Decrement I/O time for all waiting processes in parallel
void updateWaitingIO(Scheduler *s, int time)
{
    Queue stillWaiting;
    initQueue(&stillWaiting);

    while (!isQueueEmpty(&s->waiting))
    {
        PCB *p = dequeue(&s->waiting);
        p->ioRemaining--;

        if (p->ioRemaining <= 0)
        {
            p->state = STATE_READY;
            enqueue(&s->ready, p);
            printf("  -> Time %2d: PID %d (%s) finished I/O -> Ready\n", time + 1, p->pid, p->name);
        }
        else
        {
            enqueue(&stillWaiting, p);
        }
    }

    s->waiting = stillWaiting;
}

// Main FCFS clock loop
void runScheduler(Scheduler *s)
{
    int time = 0;

    printf("\n--- Execution Timeline ---\n");

    while (1)
    {
        applyKills(s, time);

        if (s->running == NULL && isQueueEmpty(&s->ready) && isQueueEmpty(&s->waiting))
        {
            break;
        }

        // Pick next process from Ready queue if CPU is free
        if (s->running == NULL && !isQueueEmpty(&s->ready))
        {
            s->running = dequeue(&s->ready);
            s->running->state = STATE_RUNNING;
        }

        if (s->running != NULL)
        {
            printf("Time %2d: Running PID %d (%s) [CPU %d/%d]\n", time, s->running->pid, s->running->name, s->running->cpuDone + 1, s->running->burstTime);
        }
        else
        {
            printf("Time %2d: CPU Idle\n", time);
        }

        Sleep(1000);

        updateWaitingIO(s, time);

        if (s->running != NULL)
        {
            PCB *p = s->running;
            p->cpuDone++;

            if (p->cpuDone == p->burstTime)
            {
                p->completionTime = time + 1;
                p->state = STATE_TERMINATED;
                enqueue(&s->terminated, p);
                printf("  -> Time %2d: PID %d (%s) completed -> Terminated\n", time + 1, p->pid, p->name);
                s->running = NULL;
            }
            else if (!p->ioDone && p->ioDuration > 0 && p->cpuDone == p->ioStart)
            {
                p->ioDone = 1;
                p->ioRemaining = p->ioDuration;
                p->state = STATE_WAITING;
                enqueue(&s->waiting, p);
                printf("  -> Time %2d: PID %d (%s) started I/O (duration %d) -> Waiting\n", time + 1, p->pid, p->name, p->ioDuration);
                s->running = NULL;
            }
        }

        time++;
    }
}

// Remove all processes from Terminated queue and display final metrics
void printSummary(Scheduler *s)
{
    PCB **results;
    int count = 0;
    int i;
    int j;

    if (s->processCount == 0)
    {
        printf("No processes were entered.\n");
        return;
    }

    results = malloc(s->processCount * sizeof(PCB *));

    while (!isQueueEmpty(&s->terminated))
    {
        results[count++] = dequeue(&s->terminated);
    }

    // Sort back to input order for display
    for (i = 0; i < count - 1; i++)
    {
        for (j = 0; j < count - i - 1; j++)
        {
            if (results[j]->order > results[j + 1]->order)
            {
                PCB *temp = results[j];
                results[j] = results[j + 1];
                results[j + 1] = temp;
            }
        }
    }

    printf("\n--- Summary ---\n");
    if (s->anyKilled)
    {
        printf("%-6s %-12s %-5s %-5s %-13s %-11s %-8s\n", "PID", "Name", "CPU", "IO", "Status", "Turnaround", "Waiting");
    }
    else
    {
        printf("%-6s %-12s %-5s %-5s %-11s %-8s\n", "PID", "Name", "CPU", "IO", "Turnaround", "Waiting");
    }

    for (i = 0; i < count; i++)
    {
        PCB *p = results[i];
        printf("%-6d %-12s %-5d %-5d ", p->pid, p->name, p->burstTime, p->ioDuration);

        if (p->killTime != -1)
        {
            char status[24];
            sprintf(status, "KILLED at %d", p->killTime);
            printf("%-13s %-11s %-8s\n", status, "-", "-");
        }
        else
        {
            int turnaround = p->completionTime;
            int waiting = turnaround - p->burstTime;
            if (s->anyKilled)
            {
                printf("%-13s ", "OK");
            }
            printf("%-11d %-8d\n", turnaround, waiting);
        }
    }

    free(results);
}

void freeScheduler(Scheduler *s)
{
    int i;

    while (!isQueueEmpty(&s->ready))
    {
        dequeue(&s->ready);
    }
    while (!isQueueEmpty(&s->waiting))
    {
        dequeue(&s->waiting);
    }
    while (!isQueueEmpty(&s->terminated))
    {
        dequeue(&s->terminated);
    }

    for (i = 0; i < HASH_SIZE; i++)
    {
        HashEntry *entry = s->pcbMap[i];
        while (entry != NULL)
        {
            HashEntry *temp = entry->next;
            free(entry->pcb);
            free(entry);
            entry = temp;
        }
        s->pcbMap[i] = NULL;
    }
}

int main()
{
    Scheduler s;
    char line[MAX_LINE_LEN];
    char first[MAX_NAME_LEN];

    initScheduler(&s);

    printf("Enter processes (<name> <pid> <burst> <io_start> <io_dur>) or KILL <pid> <time>.\n");
    printf("Type 'run' to start:\n");

    while (fgets(line, sizeof(line), stdin) != NULL)
    {
        if (sscanf(line, "%63s", first) != 1)
        {
            continue;
        }

        if (strcmp(first, "run") == 0 || strcmp(first, "RUN") == 0)
        {
            break;
        }

        if (strcmp(first, "KILL") == 0 || strcmp(first, "kill") == 0)
        {
            int pid = 0;
            int time = 0;
            if (sscanf(line, "%*s %d %d", &pid, &time) == 2 && s.killCount < MAX_KILLS)
            {
                s.kills[s.killCount].pid = pid;
                s.kills[s.killCount].killTime = time;
                s.killCount++;
            }
            continue;
        }

        int pid = 0;
        int burst = 0;
        char ioStartStr[16];
        char ioDurStr[16];

        if (sscanf(line, "%*s %d %d %15s %15s", &pid, &burst, ioStartStr, ioDurStr) == 4)
        {
            int ioStart = -1;
            int ioDur = 0;

            if (burst <= 0)
            {
                continue;
            }

            if (hashGet(&s, pid) != NULL)
            {
                printf("Duplicate PID %d ignored.\n", pid);
                continue;
            }

            if (strcmp(ioStartStr, "-") != 0)
            {
                ioStart = atoi(ioStartStr);
            }

            if (strcmp(ioDurStr, "-") != 0)
            {
                ioDur = atoi(ioDurStr);
            }

            if (ioDur <= 0 || ioStart < 0)
            {
                ioStart = -1;
                ioDur = 0;
            }

            PCB *pcb = createPCB(first, pid, burst, ioStart, ioDur, s.processCount++);
            hashPut(&s, pcb);
            enqueue(&s.ready, pcb);
        }
    }

    runScheduler(&s);
    printSummary(&s);
    freeScheduler(&s);

    return 0;
}