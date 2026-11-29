#ifndef HOSPITAL_H
#define HOSPITAL_H

#define MAX_HISTORY 20
#define NAME_LEN 50
#define SYMPTOM_LEN 50
#define LOG_LEN 128
#define DATE_LEN 32

typedef enum {
    CRITICAL = 1,
    HIGH = 2,
    NORMAL = 3
} Priority;

typedef struct {
    char logs[MAX_HISTORY][LOG_LEN];
    int top;
} HistoryStack;

typedef struct Patient {
    int id;
    char name[NAME_LEN];
    int age;
    char symptom[SYMPTOM_LEN];
    Priority priority;
    long arrival_order;
    int is_treated;                  // 0 = Waiting, 1 = Attended
    char last_attended[DATE_LEN];    // Timestamp of last attendance
    char next_visit[DATE_LEN];       // Follow-up date set by doctor
    char prescription[LOG_LEN];      // Latest doctor prescription/note
    HistoryStack history;
    struct Patient *next;
} Patient;

typedef struct {
    int code;
    const char *label;
    Priority priority;
} SymptomInfo;

typedef struct {
    Patient **heap;
    int size;
    int capacity;
} TriageQueue;

typedef enum {
    CHECKIN_ERROR = 0,
    CHECKIN_NEW = 1,
    CHECKIN_REQUEUED = 2,
    CHECKIN_DUPLICATE_WAITING = -1
} CheckInResult;

// --- Records, History Stack & Persistence ---
const char* priorityLabel(Priority p);
void getCurrentTimestamp(char *buf, int size);
Patient* createPatient(int id, const char *name, int age, const char *symptom,
                       Priority p, long arrival_order);
void insertPatientRecord(Patient **head, Patient *new_patient);
Patient* findPatientById(Patient *head, int id);
Patient* findPatientByNameAndAge(Patient *head, const char *name, int age);
int findPatientsByName(Patient *head, const char *query, Patient **matches, int max_matches);
CheckInResult registerOrRequeuePatient(Patient **records, TriageQueue *tq,
                                       int *next_id, long *arrival_counter,
                                       const char *name, int age,
                                       const SymptomInfo *info, Patient **out_patient);
int removePatientRecord(Patient **head, int id);
void displayAllPatients(const Patient *head);

void pushHistory(Patient *p, const char *note);
int popHistory(Patient *p, char *removed_note);
void recordDoctorNote(Patient *p, const char *note);
void syncPrescriptionAfterUndo(Patient *p, const char *undone);
void printPatientHistory(const Patient *p);

int saveRecordsToFile(const Patient *head, const char *filename);
int loadRecordsFromFile(Patient **head, const char *filename,
                        int *max_id_out, long *max_arrival_out);
void freeAllRecords(Patient **head);

// --- Symptom Catalog & Triage Min-Heap ---
int getSymptomCount(void);
void printSymptomMenu(void);
const SymptomInfo* getSymptomByChoice(int choice);

TriageQueue* initTriageQueue(int capacity);
int enqueueTriage(TriageQueue *tq, Patient *p);
Patient* treatNextPatient(TriageQueue *tq);
int markPatientAttended(TriageQueue *tq, Patient *p);
int escalatePatientPriority(TriageQueue *tq, int patient_id, Priority new_priority);
int removeFromTriageById(TriageQueue *tq, int patient_id);
int getQueuePosition(const TriageQueue *tq, int patient_id);
Patient** getOrderedWaitingList(const TriageQueue *tq, int *count_out);
void displayWaitingQueue(const TriageQueue *tq);
void freeTriageQueue(TriageQueue *tq);

#endif
