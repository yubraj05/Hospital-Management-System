#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include "hospital.h"

#define DATA_FILE "patients.dat"
#define INITIAL_TRIAGE_CAPACITY 64
#define MAX_SEARCH_MATCHES 20

typedef struct {
    Patient *records;
    TriageQueue *triage;
    int next_id;
    long arrival_counter;
} HospitalApp;

static void flushLineRemainder(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF);
}

// Reads a line safely and trims newline; returns 0 on EOF.
static int readString(const char *prompt, char *buf, int size) {
    if (prompt) printf("%s", prompt);
    if (!fgets(buf, size, stdin)) return 0;

    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        flushLineRemainder();
    }
    return 1;
}

// Returns 1 on valid int, 0 on invalid input, -1 on EOF.
static int readInt(const char *prompt, int *out) {
    char line[64];
    if (!readString(prompt, line, sizeof(line))) return -1;

    char *p = line;
    while (isspace((unsigned char)*p)) p++;
    if (*p == '\0') return 0;

    char *endptr = NULL;
    long val = strtol(p, &endptr, 10);
    while (endptr && isspace((unsigned char)*endptr)) endptr++;
    if (endptr == p || *endptr != '\0' || val < INT_MIN || val > INT_MAX) {
        return 0;
    }
    *out = (int)val;
    return 1;
}

static void saveAppState(const HospitalApp *app) {
    if (!saveRecordsToFile(app->records, DATA_FILE)) {
        printf("[Warning] Could not save data to %s.\n", DATA_FILE);
    }
}

static void printCheckInSlip(const HospitalApp *app, const Patient *p) {
    int pos = getQueuePosition(app->triage, p->id);
    printf("\n====================================================\n");
    printf("               CHECK-IN CONFIRMATION                \n");
    printf("====================================================\n");
    printf("  Registration ID : %d\n", p->id);
    printf("  Patient Name    : %s (Age %d)\n", p->name, p->age);
    printf("  Condition       : %s\n", p->symptom);
    printf("  Priority Level  : %s\n", priorityLabel(p->priority));
    if (pos > 0) {
        printf("  Queue Position  : #%d (%d patient%s ahead)\n",
               pos, pos - 1, (pos - 1 == 1) ? "" : "s");
    }
    printf("====================================================\n");
    printf("  Please keep your Registration ID (%d) handy.\n", p->id);
}

static void handlePatientCheckIn(HospitalApp *app) {
    char name[NAME_LEN];
    int age = 0;
    int sym_choice = 0;

    printf("\n--- Patient Self Check-In ---\n");
    if (!readString("Enter Full Name: ", name, NAME_LEN) || name[0] == '\0') {
        printf("[Error] Name cannot be empty.\n");
        return;
    }

    if (readInt("Enter Age: ", &age) != 1 || age < 0 || age > 120) {
        printf("[Error] Please enter a valid age (0-120).\n");
        return;
    }

    printSymptomMenu();
    if (readInt("Select Option (1-10): ", &sym_choice) != 1) {
        printf("[Error] Invalid selection.\n");
        return;
    }

    const SymptomInfo *info = getSymptomByChoice(sym_choice);
    if (!info) {
        printf("[Error] Please choose a number from 1 to %d.\n", getSymptomCount());
        return;
    }

    Patient *p = NULL;
    CheckInResult res = registerOrRequeuePatient(&app->records, app->triage,
                                                 &app->next_id, &app->arrival_counter,
                                                 name, age, info, &p);
    if (res == CHECKIN_DUPLICATE_WAITING && p) {
        printf("\n[Duplicate] %s (Age %d) is already waiting in queue (Reg ID: %d).\n",
               p->name, p->age, p->id);
        return;
    }
    if (res == CHECKIN_ERROR || !p) {
        printf("[Error] Could not register patient (check name or memory).\n");
        return;
    }

    saveAppState(app);
    if (res == CHECKIN_REQUEUED) {
        printf("\n[Welcome Back] Existing record (Reg ID: %d) re-queued.\n", p->id);
    }
    printCheckInSlip(app, p);
}

static void printPatientSummaryCard(const HospitalApp *app, const Patient *p) {
    printf("\n----------------------------------------------------\n");
    printf("  PATIENT RECORD: %s (Reg ID: %d | Age %d)\n", p->name, p->id, p->age);
    printf("----------------------------------------------------\n");
    printf("  Condition      : %s\n", p->symptom);
    printf("  Severity       : %s\n", priorityLabel(p->priority));
    if (p->is_treated) {
        printf("  Status         : Attended / Under Care\n");
    } else {
        int pos = getQueuePosition(app->triage, p->id);
        printf("  Status         : Waiting in Queue (#%d | %d ahead of you)\n",
               pos, (pos > 0) ? pos - 1 : 0);
    }
    printf("  Last Attended  : %s\n",
           p->last_attended[0] ? p->last_attended : "Not attended yet");
    printf("  Doctor Rx/Note : %s\n",
           p->prescription[0] ? p->prescription : "No prescription recorded yet");
    printf("  Next Visit     : %s\n",
           p->next_visit[0] ? p->next_visit : "Not scheduled");
    printf("----------------------------------------------------\n");
}

static void handlePatientLookup(const HospitalApp *app) {
    int id = 0;
    if (readInt("\nEnter your Registration ID: ", &id) != 1) {
        printf("[Error] Invalid Registration ID.\n");
        return;
    }

    Patient *p = findPatientById(app->records, id);
    if (!p) {
        printf("[Not Found] No record found for Registration ID %d.\n", id);
        return;
    }

    printPatientSummaryCard(app, p);

    while (1) {
        printf("\n--- My Menu (Reg ID: %d | %s) ---\n", p->id, p->name);
        printf("  1. Check Status & Doctor Prescription\n");
        printf("  2. Last Attended & Next Visit Date\n");
        printf("  3. View Full Visit History\n");
        printf("  0. Back\n");

        int opt = -1;
        int rc = readInt("Select Option: ", &opt);
        if (rc == -1 || opt == 0) break;
        if (rc == 0) {
            printf("[Error] Please enter a number.\n");
            continue;
        }

        switch (opt) {
            case 1:
                printf("\n--- Status & Prescription ---\n");
                if (p->is_treated) {
                    printf("  Status         : Attended / Under Care\n");
                } else {
                    int pos = getQueuePosition(app->triage, p->id);
                    printf("  Status         : Waiting in Queue (#%d | %d ahead of you)\n",
                           pos, (pos > 0) ? pos - 1 : 0);
                }
                printf("  Doctor Rx/Note : %s\n",
                       p->prescription[0] ? p->prescription : "No prescription recorded yet");
                break;

            case 2:
                printf("\n--- Visit Schedule ---\n");
                printf("  Last Attended  : %s\n",
                       p->last_attended[0] ? p->last_attended : "Not attended yet");
                printf("  Next Visit     : %s\n",
                       p->next_visit[0] ? p->next_visit : "Not scheduled");
                printf("  Doctor Rx/Note : %s\n",
                       p->prescription[0] ? p->prescription : "No prescription recorded yet");
                break;

            case 3:
                printPatientHistory(p);
                break;

            default:
                printf("[Error] Invalid option.\n");
        }
    }
}

static void runPatientPortal(HospitalApp *app) {
    while (1) {
        printf("\n====================================================\n");
        printf("                  PATIENT PORTAL                    \n");
        printf("====================================================\n");
        printf("  1. New Patient Check-In\n");
        printf("  2. My Status, Prescription & Next Visit (by ID)\n");
        printf("  0. Back to Main Menu\n");

        int choice = -1;
        int rc = readInt("Select Option: ", &choice);
        if (rc == -1 || choice == 0) break;
        if (rc == 0) {
            printf("[Error] Please enter a number.\n");
            continue;
        }

        switch (choice) {
            case 1: handlePatientCheckIn(app); break;
            case 2: handlePatientLookup(app); break;
            default: printf("[Error] Invalid option.\n");
        }
    }
}

static void handleAttendNext(HospitalApp *app) {
    Patient *next = treatNextPatient(app->triage);
    if (!next) {
        printf("\n[Info] No patients waiting in the queue.\n");
        return;
    }

    printf("\n>>> Calling Next Patient <<<\n");
    printf("  Reg ID    : %d\n", next->id);
    printf("  Name      : %s (Age %d)\n", next->name, next->age);
    printf("  Condition : %s [%s]\n", next->symptom, priorityLabel(next->priority));
    printf("  Attended  : %s\n", next->last_attended);

    char note[LOG_LEN];
    if (readString("Doctor prescription/note (or Enter to skip): ", note, LOG_LEN) &&
        note[0] != '\0') {
        recordDoctorNote(next, note);
    } else {
        pushHistory(next, "Attended by doctor");
    }

    char next_date[DATE_LEN];
    if (readString("Next visit date (e.g. 05-12-2026, or Enter to skip): ",
                   next_date, DATE_LEN) && next_date[0] != '\0') {
        snprintf(next->next_visit, DATE_LEN, "%s", next_date);
    }

    saveAppState(app);
    printf("[Done] Patient %d marked as attended.\n", next->id);
}

static Patient* selectPatientByQuery(Patient *head) {
    char query[NAME_LEN];
    if (!readString("\nEnter Registration ID or Name: ", query, NAME_LEN) || query[0] == '\0') {
        printf("[Error] Search query cannot be empty.\n");
        return NULL;
    }

    char *endptr = NULL;
    long id_val = strtol(query, &endptr, 10);
    if (endptr != query && *endptr == '\0' && id_val >= INT_MIN && id_val <= INT_MAX) {
        Patient *p = findPatientById(head, (int)id_val);
        if (!p) printf("[Not Found] No patient with Reg ID %d.\n", (int)id_val);
        return p;
    }

    Patient *matches[MAX_SEARCH_MATCHES];
    int count = findPatientsByName(head, query, matches, MAX_SEARCH_MATCHES);
    if (count == 0) {
        printf("[Not Found] No patient matching \"%s\".\n", query);
        return NULL;
    }
    if (count == 1) {
        return matches[0];
    }

    printf("\nMultiple patients matched:\n");
    for (int i = 0; i < count; i++) {
        printf("  %d. [ID %d] %s (%s)\n",
               i + 1, matches[i]->id, matches[i]->name, matches[i]->symptom);
    }
    int pick = 0;
    if (readInt("Select patient number: ", &pick) != 1 || pick < 1 || pick > count) {
        printf("[Error] Invalid selection.\n");
        return NULL;
    }
    return matches[pick - 1];
}

static void handleManagePatient(HospitalApp *app) {
    Patient *p = selectPatientByQuery(app->records);
    if (!p) return;

    while (1) {
        printf("\n--- Managing: %s (Reg ID: %d | %s | %s | %s) ---\n",
               p->name, p->id, p->symptom, priorityLabel(p->priority),
               p->is_treated ? "Attended" : "Waiting");
        printf("  1. View Full Details & History\n");
        printf("  2. Add / Update Prescription Note\n");
        printf("  3. Set / Update Next Visit Date\n");
        printf("  4. Mark as Attended\n");
        printf("  5. Undo Last History Note\n");
        printf("  6. Escalate Urgency\n");
        printf("  7. Discharge / Remove Patient\n");
        printf("  0. Back\n");

        int action = -1;
        int rc = readInt("Choose Action: ", &action);
        if (rc == -1 || action == 0) break;
        if (rc == 0) {
            printf("[Error] Please enter a number.\n");
            continue;
        }

        switch (action) {
            case 1:
                printPatientSummaryCard(app, p);
                printPatientHistory(p);
                break;

            case 2: {
                char note[LOG_LEN];
                if (readString("Enter prescription/note: ", note, LOG_LEN) && note[0] != '\0') {
                    recordDoctorNote(p, note);
                    int status = markPatientAttended(app->triage, p);
                    saveAppState(app);
                    if (status == 1) {
                        printf("[Saved] Prescription/note updated & patient marked as Attended.\n");
                    } else {
                        printf("[Saved] Prescription/note updated.\n");
                    }
                } else {
                    printf("[Info] Empty note discarded.\n");
                }
                break;
            }

            case 3: {
                char next_date[DATE_LEN];
                if (readString("Enter next visit date (e.g. 05-12-2026): ",
                               next_date, DATE_LEN) && next_date[0] != '\0') {
                    snprintf(p->next_visit, DATE_LEN, "%s", next_date);
                    int status = markPatientAttended(app->triage, p);
                    saveAppState(app);
                    if (status == 1) {
                        printf("[Saved] Next visit set to %s & patient marked as Attended.\n",
                               p->next_visit);
                    } else {
                        printf("[Saved] Next visit set to %s.\n", p->next_visit);
                    }
                } else {
                    printf("[Info] Next visit date unchanged.\n");
                }
                break;
            }

            case 4: {
                if (p->is_treated) {
                    printf("[Info] Patient %d is already marked as Attended (Last: %s).\n",
                           p->id, p->last_attended[0] ? p->last_attended : "N/A");
                    break;
                }
                markPatientAttended(app->triage, p);
                pushHistory(p, "Marked as attended by staff");
                saveAppState(app);
                printf("[Updated] Patient %d marked as Attended.\n", p->id);
                break;
            }

            case 5: {
                char undone[LOG_LEN];
                if (popHistory(p, undone)) {
                    syncPrescriptionAfterUndo(p, undone);
                    saveAppState(app);
                    printf("[Removed] \"%s\"\n", undone);
                } else {
                    printf("[Info] No notes to undo.\n");
                }
                break;
            }

            case 6: {
                if (p->is_treated) {
                    printf("[Info] Patient has already been attended.\n");
                    break;
                }
                int level = 0;
                if (readInt("New Urgency (1: CRITICAL, 2: HIGH): ", &level) != 1 ||
                    (level != 1 && level != 2)) {
                    printf("[Error] Invalid urgency level.\n");
                    break;
                }
                int res = escalatePatientPriority(app->triage, p->id, (Priority)level);
                if (res == 1) {
                    pushHistory(p, "Urgency escalated by staff");
                    saveAppState(app);
                    printf("[Updated] Priority raised to %s.\n", priorityLabel((Priority)level));
                } else if (res == -1) {
                    printf("[Info] Patient already has equal or higher urgency.\n");
                } else {
                    printf("[Error] Patient not found in waiting queue.\n");
                }
                break;
            }

            case 7: {
                int id = p->id;
                removeFromTriageById(app->triage, id);
                if (removePatientRecord(&app->records, id)) {
                    saveAppState(app);
                    printf("[Discharged] Patient %d removed from records.\n", id);
                }
                return;
            }

            default:
                printf("[Error] Invalid option.\n");
        }
    }
}

static void runAdminPanel(HospitalApp *app) {
    while (1) {
        printf("\n====================================================\n");
        printf("                ADMIN / STAFF PANEL                 \n");
        printf("====================================================\n");
        printf("  1. Attend Next Patient\n");
        printf("  2. View Waiting Queue\n");
        printf("  3. Manage a Patient (Search / Rx / History / Discharge)\n");
        printf("  4. View All Patients\n");
        printf("  0. Back to Main Menu\n");

        int choice = -1;
        int rc = readInt("Select Option: ", &choice);
        if (rc == -1 || choice == 0) break;
        if (rc == 0) {
            printf("[Error] Please enter a number.\n");
            continue;
        }

        switch (choice) {
            case 1: handleAttendNext(app); break;
            case 2: displayWaitingQueue(app->triage); break;
            case 3: handleManagePatient(app); break;
            case 4: displayAllPatients(app->records); break;
            default: printf("[Error] Invalid option.\n");
        }
    }
}

int main(void) {
    HospitalApp app;
    app.records = NULL;
    app.triage = initTriageQueue(INITIAL_TRIAGE_CAPACITY);
    app.next_id = 1001;
    app.arrival_counter = 0;

    if (!app.triage) {
        fprintf(stderr, "Fatal: Could not initialize triage queue.\n");
        return 1;
    }

    int max_id = 1000;
    if (loadRecordsFromFile(&app.records, DATA_FILE, &max_id, &app.arrival_counter)) {
        app.next_id = max_id + 1;
        int restored_waiting = 0;
        for (Patient *curr = app.records; curr != NULL; curr = curr->next) {
            if (!curr->is_treated && enqueueTriage(app.triage, curr)) {
                restored_waiting++;
            }
        }
        printf("[System] Loaded saved records (%d waiting in queue).\n", restored_waiting);
    }

    while (1) {
        printf("\n====================================================\n");
        printf("         HOSPITAL TRIAGE & PATIENT SYSTEM           \n");
        printf("====================================================\n");
        printf("  1. Patient Portal (Check-In & My Status)\n");
        printf("  2. Admin / Staff Panel\n");
        printf("  0. Save & Exit\n");

        int choice = -1;
        int rc = readInt("Select Option: ", &choice);
        if (rc == -1 || choice == 0) {
            saveAppState(&app);
            printf("[System] Records saved. Goodbye!\n");
            break;
        }
        if (rc == 0) {
            printf("[Error] Please enter a number.\n");
            continue;
        }

        switch (choice) {
            case 1: runPatientPortal(&app); break;
            case 2: runAdminPanel(&app); break;
            default: printf("[Error] Invalid option.\n");
        }
    }

    freeTriageQueue(app.triage);
    freeAllRecords(&app.records);
    return 0;
}
