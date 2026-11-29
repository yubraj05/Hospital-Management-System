#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include "hospital.h"

#define FILE_MAGIC 0x484F5333  // "HOS3"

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
} PatientDiskRecord;

static const SymptomInfo SYMPTOM_CATALOG[] = {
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

static const int SYMPTOM_COUNT = (int)(sizeof(SYMPTOM_CATALOG) / sizeof(SYMPTOM_CATALOG[0]));

// ============================================================
// Records (Singly Linked List), History Stack & File I/O
// ============================================================

const char* priorityLabel(Priority p) {
    switch (p) {
        case CRITICAL: return "CRITICAL";
        case HIGH:     return "HIGH";
        case NORMAL:   return "NORMAL";
        default:       return "UNKNOWN";
    }
}

void getCurrentTimestamp(char *buf, int size) {
    if (!buf || size <= 0) return;
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info) {
        strftime(buf, (size_t)size, "%d-%m-%Y %I:%M %p", tm_info);
    } else {
        snprintf(buf, (size_t)size, "Recorded");
    }
}

static int containsIgnoreCase(const char *haystack, const char *needle) {
    if (!haystack || !needle || *needle == '\0') return 0;
    size_t nlen = strlen(needle);
    size_t hlen = strlen(haystack);
    if (nlen > hlen) return 0;

    for (size_t i = 0; i <= hlen - nlen; i++) {
        size_t j = 0;
        while (j < nlen &&
               tolower((unsigned char)haystack[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == nlen) return 1;
    }
    return 0;
}

static void normalizeNameCopy(const char *src, char *dst, int dst_size) {
    if (!dst || dst_size <= 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    const char *p = src;
    while (*p && isspace((unsigned char)*p)) p++;

    int out = 0;
    int in_space = 0;
    while (*p && out < dst_size - 1) {
        if (isspace((unsigned char)*p)) {
            in_space = 1;
        } else {
            if (in_space && out > 0 && out < dst_size - 1) {
                dst[out++] = ' ';
            }
            dst[out++] = *p;
            in_space = 0;
        }
        p++;
    }
    dst[out] = '\0';
}

static int equalsNormalizedName(const char *a, const char *b) {
    char na[NAME_LEN], nb[NAME_LEN];
    normalizeNameCopy(a, na, NAME_LEN);
    normalizeNameCopy(b, nb, NAME_LEN);
    if (na[0] == '\0' || nb[0] == '\0') return 0;

    for (int i = 0; ; i++) {
        int ca = tolower((unsigned char)na[i]);
        int cb = tolower((unsigned char)nb[i]);
        if (ca != cb) return 0;
        if (ca == '\0') return 1;
    }
}

Patient* createPatient(int id, const char *name, int age, const char *symptom,
                       Priority p, long arrival_order) {
    Patient *node = (Patient*)malloc(sizeof(Patient));
    if (!node) return NULL;

    node->id = id;
    normalizeNameCopy(name, node->name, NAME_LEN);
    node->age = age;
    snprintf(node->symptom, SYMPTOM_LEN, "%s", symptom ? symptom : "");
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

void insertPatientRecord(Patient **head, Patient *new_patient) {
    if (!new_patient) return;
    if (*head == NULL) {
        *head = new_patient;
        return;
    }
    Patient *curr = *head;
    while (curr->next != NULL) {
        curr = curr->next;
    }
    curr->next = new_patient;
}

Patient* findPatientById(Patient *head, int id) {
    for (Patient *curr = head; curr != NULL; curr = curr->next) {
        if (curr->id == id) return curr;
    }
    return NULL;
}

Patient* findPatientByNameAndAge(Patient *head, const char *name, int age) {
    Patient *attended_match = NULL;
    for (Patient *curr = head; curr != NULL; curr = curr->next) {
        if (curr->age == age && equalsNormalizedName(curr->name, name)) {
            if (!curr->is_treated) {
                return curr; // Prioritize any already-waiting match
            }
            if (!attended_match) {
                attended_match = curr;
            }
        }
    }
    return attended_match;
}

int findPatientsByName(Patient *head, const char *query, Patient **matches, int max_matches) {
    if (!query || !matches || max_matches <= 0) return 0;
    int count = 0;
    for (Patient *curr = head; curr != NULL && count < max_matches; curr = curr->next) {
        if (containsIgnoreCase(curr->name, query)) {
            matches[count++] = curr;
        }
    }
    return count;
}

CheckInResult registerOrRequeuePatient(Patient **records, TriageQueue *tq,
                                       int *next_id, long *arrival_counter,
                                       const char *name, int age,
                                       const SymptomInfo *info, Patient **out_patient) {
    if (out_patient) *out_patient = NULL;
    if (!records || !tq || !next_id || !arrival_counter || !info) return CHECKIN_ERROR;

    char clean_name[NAME_LEN];
    normalizeNameCopy(name, clean_name, NAME_LEN);
    if (clean_name[0] == '\0') return CHECKIN_ERROR;

    Patient *existing = findPatientByNameAndAge(*records, clean_name, age);
    if (existing) {
        if (out_patient) *out_patient = existing;
        if (!existing->is_treated) {
            return CHECKIN_DUPLICATE_WAITING;
        }
        (*arrival_counter)++;
        existing->is_treated = 0;
        snprintf(existing->symptom, SYMPTOM_LEN, "%s", info->label);
        existing->priority = info->priority;
        existing->arrival_order = *arrival_counter;

        char log_entry[LOG_LEN];
        snprintf(log_entry, LOG_LEN, "Re-checked in: %s [%s]",
                 info->label, priorityLabel(info->priority));
        pushHistory(existing, log_entry);
        enqueueTriage(tq, existing);
        return CHECKIN_REQUEUED;
    }

    int assigned_id = (*next_id)++;
    (*arrival_counter)++;
    Patient *p = createPatient(assigned_id, clean_name, age, info->label,
                               info->priority, *arrival_counter);
    if (!p) return CHECKIN_ERROR;

    char init_log[LOG_LEN];
    snprintf(init_log, LOG_LEN, "Checked in: %s [%s]",
             info->label, priorityLabel(info->priority));
    pushHistory(p, init_log);
    insertPatientRecord(records, p);
    enqueueTriage(tq, p);
    if (out_patient) *out_patient = p;
    return CHECKIN_NEW;
}

int removePatientRecord(Patient **head, int id) {
    Patient *curr = *head;
    Patient *prev = NULL;

    while (curr != NULL && curr->id != id) {
        prev = curr;
        curr = curr->next;
    }
    if (!curr) return 0;

    if (prev == NULL) {
        *head = curr->next;
    } else {
        prev->next = curr->next;
    }
    free(curr);
    return 1;
}

void displayAllPatients(const Patient *head) {
    if (!head) {
        printf("\n[No patient records found]\n");
        return;
    }
    printf("\n%-6s | %-20s | %-3s | %-28s | %-8s | %-8s\n",
           "RegID", "Name", "Age", "Condition", "Severity", "Status");
    printf("---------------------------------------------------------------------------------------\n");
    for (const Patient *curr = head; curr != NULL; curr = curr->next) {
        printf("%-6d | %-20.20s | %-3d | %-28.28s | %-8s | %-8s\n",
               curr->id,
               curr->name,
               curr->age,
               curr->symptom,
               priorityLabel(curr->priority),
               curr->is_treated ? "Attended" : "Waiting");
    }
}

void pushHistory(Patient *p, const char *note) {
    if (!p || !note || note[0] == '\0') return;
    if (p->history.top >= MAX_HISTORY - 1) {
        printf("[Warning] History log full for Reg ID %d.\n", p->id);
        return;
    }
    p->history.top++;
    snprintf(p->history.logs[p->history.top], LOG_LEN, "%s", note);
}

int popHistory(Patient *p, char *removed_note) {
    if (!p || p->history.top < 0) return 0;
    if (removed_note) {
        snprintf(removed_note, LOG_LEN, "%s", p->history.logs[p->history.top]);
    }
    p->history.top--;
    return 1;
}

void recordDoctorNote(Patient *p, const char *note) {
    if (!p || !note || note[0] == '\0') return;
    snprintf(p->prescription, LOG_LEN, "%s", note);
    char log_entry[LOG_LEN];
    snprintf(log_entry, LOG_LEN, "Rx/Note: %s", note);
    pushHistory(p, log_entry);
}

void syncPrescriptionAfterUndo(Patient *p, const char *undone) {
    if (!p || !undone) return;
    if (strncmp(undone, "Rx/Note: ", 9) == 0 &&
        strcmp(undone + 9, p->prescription) == 0) {
        p->prescription[0] = '\0';
        for (int i = p->history.top; i >= 0; i--) {
            if (strncmp(p->history.logs[i], "Rx/Note: ", 9) == 0) {
                snprintf(p->prescription, LOG_LEN, "%s", p->history.logs[i] + 9);
                break;
            }
        }
    }
}

void printPatientHistory(const Patient *p) {
    if (!p) return;
    printf("\n--- History for %s (Reg ID: %d | %s | %s) ---\n",
           p->name, p->id, p->symptom, priorityLabel(p->priority));
    if (p->history.top < 0) {
        printf("  No notes recorded yet.\n");
        return;
    }
    for (int i = p->history.top; i >= 0; i--) {
        printf("  [%d] %s%s\n", p->history.top - i + 1, p->history.logs[i],
               (i == p->history.top) ? "  <-- (Latest)" : "");
    }
}

int saveRecordsToFile(const Patient *head, const char *filename) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) return 0;

    int count = 0;
    for (const Patient *curr = head; curr != NULL; curr = curr->next) {
        count++;
    }

    unsigned int magic = FILE_MAGIC;
    if (fwrite(&magic, sizeof(unsigned int), 1, fp) != 1 ||
        fwrite(&count, sizeof(int), 1, fp) != 1) {
        fclose(fp);
        return 0;
    }

    for (const Patient *curr = head; curr != NULL; curr = curr->next) {
        PatientDiskRecord rec;
        memset(&rec, 0, sizeof(PatientDiskRecord));
        rec.id = curr->id;
        snprintf(rec.name, NAME_LEN, "%s", curr->name);
        rec.age = curr->age;
        snprintf(rec.symptom, SYMPTOM_LEN, "%s", curr->symptom);
        rec.priority = curr->priority;
        rec.arrival_order = curr->arrival_order;
        rec.is_treated = curr->is_treated;
        snprintf(rec.last_attended, DATE_LEN, "%s", curr->last_attended);
        snprintf(rec.next_visit, DATE_LEN, "%s", curr->next_visit);
        snprintf(rec.prescription, LOG_LEN, "%s", curr->prescription);
        rec.history = curr->history;

        if (fwrite(&rec, sizeof(PatientDiskRecord), 1, fp) != 1) {
            fclose(fp);
            return 0;
        }
    }

    fclose(fp);
    return 1;
}

int loadRecordsFromFile(Patient **head, const char *filename,
                        int *max_id_out, long *max_arrival_out) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) return 0;

    unsigned int magic = 0;
    int count = 0;
    if (fread(&magic, sizeof(unsigned int), 1, fp) != 1 || magic != FILE_MAGIC ||
        fread(&count, sizeof(int), 1, fp) != 1 || count < 0) {
        fclose(fp);
        return 0;
    }

    Patient *temp_head = NULL;
    Patient *temp_tail = NULL;
    int max_id = 1000;
    long max_arrival = 0;

    for (int i = 0; i < count; i++) {
        PatientDiskRecord rec;
        if (fread(&rec, sizeof(PatientDiskRecord), 1, fp) != 1) {
            freeAllRecords(&temp_head);
            fclose(fp);
            return 0;
        }

        rec.name[NAME_LEN - 1] = '\0';
        rec.symptom[SYMPTOM_LEN - 1] = '\0';
        rec.last_attended[DATE_LEN - 1] = '\0';
        rec.next_visit[DATE_LEN - 1] = '\0';
        rec.prescription[LOG_LEN - 1] = '\0';

        Priority prio = rec.priority;
        if (prio < CRITICAL || prio > NORMAL) prio = NORMAL;

        Patient *node = createPatient(rec.id, rec.name, rec.age, rec.symptom,
                                      prio, rec.arrival_order);
        if (!node) {
            freeAllRecords(&temp_head);
            fclose(fp);
            return 0;
        }

        node->is_treated = rec.is_treated ? 1 : 0;
        snprintf(node->last_attended, DATE_LEN, "%s", rec.last_attended);
        snprintf(node->next_visit, DATE_LEN, "%s", rec.next_visit);
        snprintf(node->prescription, LOG_LEN, "%s", rec.prescription);
        node->history = rec.history;
        if (node->history.top < -1) node->history.top = -1;
        if (node->history.top >= MAX_HISTORY) node->history.top = MAX_HISTORY - 1;
        for (int j = 0; j <= node->history.top; j++) {
            node->history.logs[j][LOG_LEN - 1] = '\0';
        }

        if (temp_head == NULL) {
            temp_head = node;
            temp_tail = node;
        } else {
            temp_tail->next = node;
            temp_tail = node;
        }

        if (rec.id > max_id) max_id = rec.id;
        if (rec.arrival_order > max_arrival) max_arrival = rec.arrival_order;
    }

    fclose(fp);
    freeAllRecords(head);
    *head = temp_head;
    if (max_id_out) *max_id_out = max_id;
    if (max_arrival_out) *max_arrival_out = max_arrival;
    return 1;
}

void freeAllRecords(Patient **head) {
    Patient *curr = *head;
    while (curr != NULL) {
        Patient *next = curr->next;
        free(curr);
        curr = next;
    }
    *head = NULL;
}

// ============================================================
// Symptom Catalog & Triage Min-Heap Priority Queue
// ============================================================

int getSymptomCount(void) {
    return SYMPTOM_COUNT;
}

void printSymptomMenu(void) {
    printf("\nWhat brings you in today? Select an option:\n");
    for (int i = 0; i < SYMPTOM_COUNT; i++) {
        printf("  %2d. %s\n", SYMPTOM_CATALOG[i].code, SYMPTOM_CATALOG[i].label);
    }
}

const SymptomInfo* getSymptomByChoice(int choice) {
    if (choice < 1 || choice > SYMPTOM_COUNT) return NULL;
    return &SYMPTOM_CATALOG[choice - 1];
}

static void swapNodes(Patient **a, Patient **b) {
    Patient *temp = *a;
    *a = *b;
    *b = temp;
}

// Min-Heap comparator: lower priority value wins; arrival_order breaks ties (FCFS)
static int hasHigherUrgency(const Patient *a, const Patient *b) {
    if (a->priority != b->priority) {
        return a->priority < b->priority;
    }
    return a->arrival_order < b->arrival_order;
}

static void heapifyUp(TriageQueue *tq, int idx) {
    while (idx > 0) {
        int parent = (idx - 1) / 2;
        if (hasHigherUrgency(tq->heap[idx], tq->heap[parent])) {
            swapNodes(&tq->heap[idx], &tq->heap[parent]);
            idx = parent;
        } else {
            break;
        }
    }
}

static void heapifyDown(TriageQueue *tq, int idx) {
    while (1) {
        int smallest = idx;
        int left = 2 * idx + 1;
        int right = 2 * idx + 2;

        if (left < tq->size && hasHigherUrgency(tq->heap[left], tq->heap[smallest])) {
            smallest = left;
        }
        if (right < tq->size && hasHigherUrgency(tq->heap[right], tq->heap[smallest])) {
            smallest = right;
        }
        if (smallest != idx) {
            swapNodes(&tq->heap[idx], &tq->heap[smallest]);
            idx = smallest;
        } else {
            break;
        }
    }
}

TriageQueue* initTriageQueue(int capacity) {
    if (capacity <= 0) capacity = 32;
    TriageQueue *tq = (TriageQueue*)malloc(sizeof(TriageQueue));
    if (!tq) return NULL;
    tq->heap = (Patient**)malloc(sizeof(Patient*) * (size_t)capacity);
    if (!tq->heap) {
        free(tq);
        return NULL;
    }
    tq->size = 0;
    tq->capacity = capacity;
    return tq;
}

int enqueueTriage(TriageQueue *tq, Patient *p) {
    if (!tq || !p) return 0;
    for (int i = 0; i < tq->size; i++) {
        if (tq->heap[i]->id == p->id) {
            return 0; // Already present in waiting queue
        }
    }
    if (tq->size >= tq->capacity) {
        int new_cap = tq->capacity * 2;
        Patient **grown = (Patient**)realloc(tq->heap, sizeof(Patient*) * (size_t)new_cap);
        if (!grown) return 0;
        tq->heap = grown;
        tq->capacity = new_cap;
    }
    int idx = tq->size++;
    tq->heap[idx] = p;
    heapifyUp(tq, idx);
    return 1;
}

Patient* treatNextPatient(TriageQueue *tq) {
    if (!tq || tq->size == 0) return NULL;
    Patient *top_patient = tq->heap[0];
    tq->size--;
    if (tq->size > 0) {
        tq->heap[0] = tq->heap[tq->size];
        heapifyDown(tq, 0);
    }
    top_patient->is_treated = 1;
    getCurrentTimestamp(top_patient->last_attended, DATE_LEN);
    return top_patient;
}

int markPatientAttended(TriageQueue *tq, Patient *p) {
    if (!p) return 0;
    int was_waiting = !p->is_treated;
    if (was_waiting && tq) {
        removeFromTriageById(tq, p->id);
    }
    p->is_treated = 1;
    getCurrentTimestamp(p->last_attended, DATE_LEN);
    return was_waiting ? 1 : 2;
}

// Min-Heap Decrease-Key operation for escalating a waiting patient's urgency
int escalatePatientPriority(TriageQueue *tq, int patient_id, Priority new_priority) {
    if (!tq) return 0;
    for (int i = 0; i < tq->size; i++) {
        if (tq->heap[i]->id == patient_id) {
            if (new_priority >= tq->heap[i]->priority) {
                return -1;
            }
            tq->heap[i]->priority = new_priority;
            heapifyUp(tq, i);
            return 1;
        }
    }
    return 0;
}

int removeFromTriageById(TriageQueue *tq, int patient_id) {
    if (!tq) return 0;
    for (int i = 0; i < tq->size; i++) {
        if (tq->heap[i]->id == patient_id) {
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

Patient** getOrderedWaitingList(const TriageQueue *tq, int *count_out) {
    if (count_out) *count_out = 0;
    if (!tq || tq->size == 0) return NULL;

    TriageQueue temp;
    temp.heap = (Patient**)malloc(sizeof(Patient*) * (size_t)tq->size);
    if (!temp.heap) return NULL;
    memcpy(temp.heap, tq->heap, sizeof(Patient*) * (size_t)tq->size);
    temp.size = tq->size;
    temp.capacity = tq->size;

    Patient **ordered = (Patient**)malloc(sizeof(Patient*) * (size_t)tq->size);
    if (!ordered) {
        free(temp.heap);
        return NULL;
    }

    int count = 0;
    while (temp.size > 0) {
        Patient *p = temp.heap[0];
        temp.size--;
        if (temp.size > 0) {
            temp.heap[0] = temp.heap[temp.size];
            heapifyDown(&temp, 0);
        }
        ordered[count++] = p;
    }

    free(temp.heap);
    if (count_out) *count_out = count;
    return ordered;
}

int getQueuePosition(const TriageQueue *tq, int patient_id) {
    int count = 0;
    Patient **ordered = getOrderedWaitingList(tq, &count);
    if (!ordered) return 0;

    int found_pos = 0;
    for (int i = 0; i < count; i++) {
        if (ordered[i]->id == patient_id) {
            found_pos = i + 1;
            break;
        }
    }
    free(ordered);
    return found_pos;
}

void displayWaitingQueue(const TriageQueue *tq) {
    int count = 0;
    Patient **ordered = getOrderedWaitingList(tq, &count);
    if (!ordered || count == 0) {
        printf("\n[Waiting queue is currently empty]\n");
        free(ordered);
        return;
    }

    printf("\n--- Waiting Queue (%d Patient%s) ---\n", count, count == 1 ? "" : "s");
    printf("%-4s | %-6s | %-20s | %-30s | %-8s\n",
           "Pos", "RegID", "Name", "Condition", "Severity");
    printf("--------------------------------------------------------------------------------\n");

    for (int i = 0; i < count; i++) {
        Patient *p = ordered[i];
        printf("%-4d | %-6d | %-20.20s | %-30.30s | %-8s\n",
               i + 1, p->id, p->name, p->symptom, priorityLabel(p->priority));
    }

    free(ordered);
}

void freeTriageQueue(TriageQueue *tq) {
    if (!tq) return;
    free(tq->heap);
    free(tq);
}
