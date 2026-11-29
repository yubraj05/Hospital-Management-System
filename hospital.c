#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "hospital.h"

#define FILE_MAGIC 0x484F5333  // "HOS3"

// Disk copy of Patient without the 'next' memory pointer
typedef struct {
    int id;
    char name[NAME_LEN];
    int age;
    char symptom[SYMPTOM_LEN];
    Priority priority;
    long arrival_order;
    int is_treated;
    char last_attended[DATE_LEN];
    char next_visit[DATE_LEN];
    char prescription[LOG_LEN];
    HistoryStack history;
} DiskPatient;

static const SymptomInfo SYMPTOMS[] = {
    {  1, "Chest Pain / Heart Symptoms",     CRITICAL },
    {  2, "Severe Breathing Difficulty",     CRITICAL },
    {  3, "Heavy Bleeding / Major Accident", CRITICAL },
    {  4, "Stroke Signs / Unconscious",      CRITICAL },
    {  5, "Suspected Fracture / Deep Cut",   HIGH     },
    {  6, "High Fever / Severe Vomiting",    HIGH     },
    {  7, "Severe Abdominal Pain",           HIGH     },
    {  8, "Cold / Cough / Mild Fever",       NORMAL   },
    {  9, "Minor Injury / Skin Rash",        NORMAL   },
    { 10, "Routine Checkup / Refill",        NORMAL   }
};
static const int SYMPTOM_COUNT = 10;

// ============================================================
// 1. Simple String & Time Helpers
// ============================================================

const char* priorityText(Priority p) {
    if (p == CRITICAL) return "CRITICAL";
    if (p == HIGH)     return "HIGH";
    if (p == NORMAL)   return "NORMAL";
    return "UNKNOWN";
}

void stampCurrentTime(char *buf, int size) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (t) {
        strftime(buf, (size_t)size, "%d-%m-%Y %I:%M %p", t);
    } else {
        snprintf(buf, (size_t)size, "Recorded");
    }
}

// Removes leading/trailing spaces and turns multiple spaces into one
void trimSpaces(char *str) {
    if (!str) return;
    int i = 0, j = 0, space = 0;
    while (str[i] && isspace((unsigned char)str[i])) i++;
    while (str[i]) {
        if (isspace((unsigned char)str[i])) {
            space = 1;
        } else {
            if (space && j > 0) str[j++] = ' ';
            str[j++] = str[i];
            space = 0;
        }
        i++;
    }
    str[j] = '\0';
}

// Case-insensitive exact string match
static int sameText(const char *a, const char *b) {
    for (int i = 0; ; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
        if (a[i] == '\0') return 1;
    }
}

// Case-insensitive substring check
static int hasText(const char *full, const char *part) {
    if (*part == '\0') return 0;
    for (int i = 0; full[i] != '\0'; i++) {
        int j = 0;
        while (part[j] && tolower((unsigned char)full[i + j]) == tolower((unsigned char)part[j])) {
            j++;
        }
        if (part[j] == '\0') return 1;
    }
    return 0;
}

void showSymptomMenu(void) {
    printf("\nWhat brings you in today?\n");
    for (int i = 0; i < SYMPTOM_COUNT; i++) {
        printf("  %2d. %s\n", SYMPTOMS[i].code, SYMPTOMS[i].label);
    }
}

const SymptomInfo* getSymptom(int choice) {
    if (choice < 1 || choice > SYMPTOM_COUNT) return NULL;
    return &SYMPTOMS[choice - 1];
}

// ============================================================
// 2. Singly Linked List (All Patient Records)
// ============================================================

Patient* createPatient(int id, const char *name, int age, const char *symptom,
                       Priority p, long arrival_order) {
    Patient *node = (Patient*)malloc(sizeof(Patient));
    if (!node) return NULL;

    node->id = id;
    snprintf(node->name, NAME_LEN, "%s", name);
    trimSpaces(node->name);
    node->age = age;
    snprintf(node->symptom, SYMPTOM_LEN, "%s", symptom);
    node->priority = p;
    node->arrival_order = arrival_order;
    node->is_treated = 0;
    node->last_attended[0] = '\0';
    node->next_visit[0] = '\0';
    node->prescription[0] = '\0';
    node->history.top = -1;
    node->next = NULL;
    return node;
}

void addPatientToList(Patient **head, Patient *p) {
    if (!p) return;
    if (*head == NULL) {
        *head = p;
        return;
    }
    Patient *curr = *head;
    while (curr->next != NULL) curr = curr->next;
    curr->next = p;
}

Patient* findById(Patient *head, int id) {
    for (Patient *curr = head; curr != NULL; curr = curr->next) {
        if (curr->id == id) return curr;
    }
    return NULL;
}

// Always returns a Waiting match first if one exists; otherwise an Attended match
Patient* findByNameAndAge(Patient *head, const char *name, int age) {
    char clean[NAME_LEN];
    snprintf(clean, NAME_LEN, "%s", name);
    trimSpaces(clean);
    if (clean[0] == '\0') return NULL;

    Patient *attended = NULL;
    for (Patient *curr = head; curr != NULL; curr = curr->next) {
        if (curr->age == age && sameText(curr->name, clean)) {
            if (!curr->is_treated) return curr;
            if (!attended) attended = curr;
        }
    }
    return attended;
}

int searchByName(Patient *head, const char *query, Patient *matches[], int max_matches) {
    int count = 0;
    for (Patient *curr = head; curr != NULL && count < max_matches; curr = curr->next) {
        if (hasText(curr->name, query)) {
            matches[count++] = curr;
        }
    }
    return count;
}

int deletePatientFromList(Patient **head, int id) {
    Patient *curr = *head, *prev = NULL;
    while (curr != NULL && curr->id != id) {
        prev = curr;
        curr = curr->next;
    }
    if (!curr) return 0;

    if (prev == NULL) *head = curr->next;
    else prev->next = curr->next;
    free(curr);
    return 1;
}

void showAllPatients(const Patient *head) {
    if (!head) {
        printf("\n[No patient records found]\n");
        return;
    }
    printf("\n%-6s | %-20s | %-3s | %-28s | %-8s | %-8s\n",
           "RegID", "Name", "Age", "Condition", "Severity", "Status");
    printf("---------------------------------------------------------------------------------------\n");
    for (const Patient *c = head; c != NULL; c = c->next) {
        printf("%-6d | %-20.20s | %-3d | %-28.28s | %-8s | %-8s\n",
               c->id, c->name, c->age, c->symptom,
               priorityText(c->priority), c->is_treated ? "Attended" : "Waiting");
    }
}

void freePatientList(Patient **head) {
    Patient *curr = *head;
    while (curr != NULL) {
        Patient *next = curr->next;
        free(curr);
        curr = next;
    }
    *head = NULL;
}

// ============================================================
// 3. LIFO Stack (Visit Notes & Prescriptions)
// ============================================================

void pushNote(Patient *p, const char *note) {
    if (!p || !note || note[0] == '\0') return;
    if (p->history.top >= MAX_HISTORY - 1) {
        printf("[Warning] History full for Reg ID %d.\n", p->id);
        return;
    }
    p->history.top++;
    snprintf(p->history.logs[p->history.top], LOG_LEN, "%s", note);
}

int popNote(Patient *p, char *removed_note) {
    if (!p || p->history.top < 0) return 0;
    if (removed_note) {
        snprintf(removed_note, LOG_LEN, "%s", p->history.logs[p->history.top]);
    }
    p->history.top--;

    // If the removed entry was the active Rx, restore the previous Rx (if any)
    if (removed_note && strncmp(removed_note, "Rx/Note: ", 9) == 0 &&
        strcmp(removed_note + 9, p->prescription) == 0) {
        p->prescription[0] = '\0';
        for (int i = p->history.top; i >= 0; i--) {
            if (strncmp(p->history.logs[i], "Rx/Note: ", 9) == 0) {
                snprintf(p->prescription, LOG_LEN, "%s", p->history.logs[i] + 9);
                break;
            }
        }
    }
    return 1;
}

void savePrescriptionNote(Patient *p, const char *note) {
    if (!p || !note || note[0] == '\0') return;
    snprintf(p->prescription, LOG_LEN, "%s", note);
    char entry[LOG_LEN];
    snprintf(entry, LOG_LEN, "Rx/Note: %s", note);
    pushNote(p, entry);
}

void showHistory(const Patient *p) {
    if (!p) return;
    printf("\n--- History for %s (Reg ID: %d | %s | %s) ---\n",
           p->name, p->id, p->symptom, priorityText(p->priority));
    if (p->history.top < 0) {
        printf("  No notes recorded yet.\n");
        return;
    }
    for (int i = p->history.top; i >= 0; i--) {
        printf("  [%d] %s%s\n", p->history.top - i + 1, p->history.logs[i],
               (i == p->history.top) ? "  <-- (Latest)" : "");
    }
}

// ============================================================
// 4. Binary Min-Heap (Priority Triage Queue)
// ============================================================

static void swapPtr(Patient **a, Patient **b) {
    Patient *tmp = *a;
    *a = *b;
    *b = tmp;
}

// True if patient 'a' should be served before patient 'b'
static int comesBefore(const Patient *a, const Patient *b) {
    if (a->priority != b->priority) return a->priority < b->priority;
    return a->arrival_order < b->arrival_order;
}

static void heapifyUp(TriageQueue *tq, int idx) {
    while (idx > 0) {
        int parent = (idx - 1) / 2;
        if (comesBefore(tq->heap[idx], tq->heap[parent])) {
            swapPtr(&tq->heap[idx], &tq->heap[parent]);
            idx = parent;
        } else {
            break;
        }
    }
}

static void heapifyDown(TriageQueue *tq, int idx) {
    while (1) {
        int best = idx;
        int left = 2 * idx + 1;
        int right = 2 * idx + 2;

        if (left < tq->size && comesBefore(tq->heap[left], tq->heap[best])) best = left;
        if (right < tq->size && comesBefore(tq->heap[right], tq->heap[best])) best = right;
        if (best == idx) break;

        swapPtr(&tq->heap[idx], &tq->heap[best]);
        idx = best;
    }
}

void initQueue(TriageQueue *tq) {
    tq->size = 0;
}

int addToQueue(TriageQueue *tq, Patient *p) {
    if (!tq || !p || tq->size >= MAX_QUEUE) return 0;
    for (int i = 0; i < tq->size; i++) {
        if (tq->heap[i]->id == p->id) return 0; // Block duplicate ID in queue
    }
    tq->heap[tq->size] = p;
    heapifyUp(tq, tq->size);
    tq->size++;
    return 1;
}

Patient* popNextPatient(TriageQueue *tq) {
    if (!tq || tq->size == 0) return NULL;
    Patient *top = tq->heap[0];
    tq->size--;
    if (tq->size > 0) {
        tq->heap[0] = tq->heap[tq->size];
        heapifyDown(tq, 0);
    }
    top->is_treated = 1;
    stampCurrentTime(top->last_attended, DATE_LEN);
    return top;
}

int markAttended(TriageQueue *tq, Patient *p) {
    if (!p) return 0;
    int was_waiting = !p->is_treated;
    if (was_waiting) removeFromQueue(tq, p->id);
    p->is_treated = 1;
    stampCurrentTime(p->last_attended, DATE_LEN);
    return was_waiting ? 1 : 2;
}

int escalateUrgency(TriageQueue *tq, int id, Priority new_p) {
    for (int i = 0; i < tq->size; i++) {
        if (tq->heap[i]->id == id) {
            if (new_p >= tq->heap[i]->priority) return -1;
            tq->heap[i]->priority = new_p;
            heapifyUp(tq, i);
            return 1;
        }
    }
    return 0;
}

int removeFromQueue(TriageQueue *tq, int id) {
    for (int i = 0; i < tq->size; i++) {
        if (tq->heap[i]->id == id) {
            tq->size--;
            if (i < tq->size) {
                tq->heap[i] = tq->heap[tq->size];
                heapifyUp(tq, i);
                heapifyDown(tq, i);
            }
            return 1;
        }
    }
    return 0;
}

// Builds a sorted copy of waiting patients so we never change the real heap
int getSortedWaiting(const TriageQueue *tq, Patient *out[]) {
    for (int i = 0; i < tq->size; i++) out[i] = tq->heap[i];
    for (int i = 0; i < tq->size - 1; i++) {
        for (int j = i + 1; j < tq->size; j++) {
            if (comesBefore(out[j], out[i])) swapPtr(&out[i], &out[j]);
        }
    }
    return tq->size;
}

int findQueuePosition(const TriageQueue *tq, int id) {
    Patient *sorted[MAX_QUEUE];
    int count = getSortedWaiting(tq, sorted);
    for (int i = 0; i < count; i++) {
        if (sorted[i]->id == id) return i + 1;
    }
    return 0;
}

void showWaitingQueue(const TriageQueue *tq) {
    if (tq->size == 0) {
        printf("\n[Waiting queue is currently empty]\n");
        return;
    }
    Patient *sorted[MAX_QUEUE];
    int count = getSortedWaiting(tq, sorted);

    printf("\n--- Waiting Queue (%d Patient%s) ---\n", count, count == 1 ? "" : "s");
    printf("%-4s | %-6s | %-20s | %-30s | %-8s\n",
           "Pos", "RegID", "Name", "Condition", "Severity");
    printf("--------------------------------------------------------------------------------\n");
    for (int i = 0; i < count; i++) {
        Patient *p = sorted[i];
        printf("%-4d | %-6d | %-20.20s | %-30.30s | %-8s\n",
               i + 1, p->id, p->name, p->symptom, priorityText(p->priority));
    }
}

// ============================================================
// 5. Binary File Save & Load (patients.dat)
// ============================================================

int savePatients(const Patient *head, const char *filename) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) return 0;

    int count = 0;
    for (const Patient *c = head; c != NULL; c = c->next) count++;

    unsigned int magic = FILE_MAGIC;
    if (fwrite(&magic, sizeof(magic), 1, fp) != 1 ||
        fwrite(&count, sizeof(count), 1, fp) != 1) {
        fclose(fp);
        return 0;
    }

    for (const Patient *c = head; c != NULL; c = c->next) {
        DiskPatient rec;
        memset(&rec, 0, sizeof(rec));
        rec.id = c->id;
        snprintf(rec.name, NAME_LEN, "%s", c->name);
        rec.age = c->age;
        snprintf(rec.symptom, SYMPTOM_LEN, "%s", c->symptom);
        rec.priority = c->priority;
        rec.arrival_order = c->arrival_order;
        rec.is_treated = c->is_treated;
        snprintf(rec.last_attended, DATE_LEN, "%s", c->last_attended);
        snprintf(rec.next_visit, DATE_LEN, "%s", c->next_visit);
        snprintf(rec.prescription, LOG_LEN, "%s", c->prescription);
        rec.history = c->history;

        if (fwrite(&rec, sizeof(rec), 1, fp) != 1) {
            fclose(fp);
            return 0;
        }
    }
    fclose(fp);
    return 1;
}

int loadPatients(Patient **head, const char *filename, int *max_id, long *max_arrival) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) return 0;

    unsigned int magic = 0;
    int count = 0;
    if (fread(&magic, sizeof(magic), 1, fp) != 1 || magic != FILE_MAGIC ||
        fread(&count, sizeof(count), 1, fp) != 1 || count < 0) {
        fclose(fp);
        return 0;
    }

    Patient *temp_head = NULL;
    int best_id = 1000;
    long best_arrival = 0;

    for (int i = 0; i < count; i++) {
        DiskPatient rec;
        if (fread(&rec, sizeof(rec), 1, fp) != 1) {
            freePatientList(&temp_head);
            fclose(fp);
            return 0;
        }
        rec.name[NAME_LEN - 1] = '\0';
        rec.symptom[SYMPTOM_LEN - 1] = '\0';
        rec.last_attended[DATE_LEN - 1] = '\0';
        rec.next_visit[DATE_LEN - 1] = '\0';
        rec.prescription[LOG_LEN - 1] = '\0';

        Priority prio = (rec.priority >= CRITICAL && rec.priority <= NORMAL) ? rec.priority : NORMAL;
        Patient *p = createPatient(rec.id, rec.name, rec.age, rec.symptom, prio, rec.arrival_order);
        if (!p) {
            freePatientList(&temp_head);
            fclose(fp);
            return 0;
        }
        p->is_treated = rec.is_treated ? 1 : 0;
        snprintf(p->last_attended, DATE_LEN, "%s", rec.last_attended);
        snprintf(p->next_visit, DATE_LEN, "%s", rec.next_visit);
        snprintf(p->prescription, LOG_LEN, "%s", rec.prescription);
        p->history = rec.history;
        if (p->history.top < -1) p->history.top = -1;
        if (p->history.top >= MAX_HISTORY) p->history.top = MAX_HISTORY - 1;
        for (int j = 0; j <= p->history.top; j++) p->history.logs[j][LOG_LEN - 1] = '\0';

        addPatientToList(&temp_head, p);
        if (p->id > best_id) best_id = p->id;
        if (p->arrival_order > best_arrival) best_arrival = p->arrival_order;
    }

    fclose(fp);
    freePatientList(head);
    *head = temp_head;
    if (max_id) *max_id = best_id;
    if (max_arrival) *max_arrival = best_arrival;
    return 1;
}
