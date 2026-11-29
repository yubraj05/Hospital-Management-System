#ifndef HOSPITAL_H
#define HOSPITAL_H

#define MAX_HISTORY 20
#define MAX_QUEUE   200
#define NAME_LEN    50
#define SYMPTOM_LEN 50
#define LOG_LEN     128
#define DATE_LEN    32

// Lower number = higher urgency
typedef enum {
    CRITICAL = 1,
    HIGH     = 2,
    NORMAL   = 3
} Priority;

// Array-based LIFO stack for one patient's notes
typedef struct {
    char logs[MAX_HISTORY][LOG_LEN];
    int top;
} HistoryStack;

// Singly linked list node for one patient
typedef struct Patient {
    int id;
    char name[NAME_LEN];
    int age;
    char symptom[SYMPTOM_LEN];
    Priority priority;
    long arrival_order;
    int is_treated;                 // 0 = Waiting, 1 = Attended
    char last_attended[DATE_LEN];
    char next_visit[DATE_LEN];
    char prescription[LOG_LEN];
    HistoryStack history;
    struct Patient *next;
} Patient;

// Lookup table entry for symptom -> priority
typedef struct {
    int code;
    const char *label;
    Priority priority;
} SymptomInfo;

// Fixed-size Min-Heap priority queue of Patient pointers
typedef struct {
    Patient *heap[MAX_QUEUE];
    int size;
} TriageQueue;

// Helper & Symptom functions
const char* priorityText(Priority p);
void stampCurrentTime(char *buf, int size);
void trimSpaces(char *str);
void showSymptomMenu(void);
const SymptomInfo* getSymptom(int choice);

// Linked List & History Stack functions
Patient* createPatient(int id, const char *name, int age, const char *symptom,
                       Priority p, long arrival_order);
void addPatientToList(Patient **head, Patient *p);
Patient* findById(Patient *head, int id);
Patient* findByNameAndAge(Patient *head, const char *name, int age);
int searchByName(Patient *head, const char *query, Patient *matches[], int max_matches);
int deletePatientFromList(Patient **head, int id);
void showAllPatients(const Patient *head);
void freePatientList(Patient **head);

void pushNote(Patient *p, const char *note);
int popNote(Patient *p, char *removed_note);
void savePrescriptionNote(Patient *p, const char *note);
void showHistory(const Patient *p);

// Min-Heap Triage Queue functions
void initQueue(TriageQueue *tq);
int addToQueue(TriageQueue *tq, Patient *p);
Patient* popNextPatient(TriageQueue *tq);
int markAttended(TriageQueue *tq, Patient *p);
int escalateUrgency(TriageQueue *tq, int id, Priority new_p);
int removeFromQueue(TriageQueue *tq, int id);
int findQueuePosition(const TriageQueue *tq, int id);
int getSortedWaiting(const TriageQueue *tq, Patient *out[]);
void showWaitingQueue(const TriageQueue *tq);

// File Save & Load
int savePatients(const Patient *head, const char *filename);
int loadPatients(Patient **head, const char *filename, int *max_id, long *max_arrival);

#endif
