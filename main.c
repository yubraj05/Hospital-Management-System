#include <stdio.h>
#include <string.h>
#include "hospital.h"

#define DATA_FILE "patients.dat"
#define MAX_MATCHES 20

typedef struct {
    Patient *head;
    TriageQueue triage;
    int next_id;
    long arrival_counter;
} AppState;

// ============================================================
// Safe Input Helpers (fgets + sscanf)
// ============================================================

static void clearRestOfLine(void) {
    int c;
    while ((c = getchar()) != '\n' && c != EOF);
}

// Reads a text line cleanly; returns 0 on EOF
static int getText(const char *prompt, char *buf, int size) {
    printf("%s", prompt);
    if (!fgets(buf, size, stdin)) return 0;

    int len = (int)strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        clearRestOfLine();
    }
    return 1;
}

// Reads one integer cleanly; returns 1 = ok, 0 = bad input, -1 = EOF
static int getNumber(const char *prompt, int *out) {
    char line[64];
    char extra;
    if (!getText(prompt, line, sizeof(line))) return -1;
    if (sscanf(line, " %d %c", out, &extra) != 1) return 0;
    return 1;
}

static void saveNow(const AppState *app) {
    if (!savePatients(app->head, DATA_FILE)) {
        printf("[Warning] Could not save to %s.\n", DATA_FILE);
    }
}

// ============================================================
// Patient Portal
// ============================================================

static void checkInPatient(AppState *app) {
    char name[NAME_LEN];
    int age = 0, choice = 0;

    printf("\n--- Patient Self Check-In ---\n");
    if (!getText("Enter Full Name: ", name, NAME_LEN)) return;
    trimSpaces(name);
    if (name[0] == '\0') {
        printf("[Error] Name cannot be empty.\n");
        return;
    }

    if (getNumber("Enter Age: ", &age) != 1 || age < 0 || age > 120) {
        printf("[Error] Please enter a valid age (0-120).\n");
        return;
    }

    showSymptomMenu();
    if (getNumber("Select Option (1-10): ", &choice) != 1) {
        printf("[Error] Invalid selection.\n");
        return;
    }
    const SymptomInfo *info = getSymptom(choice);
    if (!info) {
        printf("[Error] Please choose a number from 1 to 10.\n");
        return;
    }

    // Duplicate check: block if same Name + Age is already waiting
    Patient *existing = findByNameAndAge(app->head, name, age);
    if (existing != NULL) {
        if (!existing->is_treated) {
            printf("\n[Duplicate] %s (Age %d) is already waiting in queue (Reg ID: %d).\n",
                   existing->name, existing->age, existing->id);
            return;
        }
        // Returning attended patient: re-queue existing record
        app->arrival_counter++;
        existing->is_treated = 0;
        snprintf(existing->symptom, SYMPTOM_LEN, "%s", info->label);
        existing->priority = info->priority;
        existing->arrival_order = app->arrival_counter;

        char msg[LOG_LEN];
        snprintf(msg, LOG_LEN, "Re-checked in: %s [%s]", info->label, priorityText(info->priority));
        pushNote(existing, msg);
        addToQueue(&app->triage, existing);
        saveNow(app);

        int pos = findQueuePosition(&app->triage, existing->id);
        printf("\n[Welcome Back] Reg ID: %d | Priority: %s | Queue Pos: #%d (%d ahead)\n",
               existing->id, priorityText(existing->priority), pos, pos - 1);
        return;
    }

    int new_id = app->next_id++;
    app->arrival_counter++;
    Patient *p = createPatient(new_id, name, age, info->label, info->priority, app->arrival_counter);
    if (!p) {
        printf("[Error] Out of memory.\n");
        return;
    }

    char log_msg[LOG_LEN];
    snprintf(log_msg, LOG_LEN, "Checked in: %s [%s]", info->label, priorityText(info->priority));
    pushNote(p, log_msg);
    addPatientToList(&app->head, p);
    if (!addToQueue(&app->triage, p)) {
        printf("[Warning] Waiting queue is full (max %d).\n", MAX_QUEUE);
    }
    saveNow(app);

    int pos = findQueuePosition(&app->triage, p->id);
    printf("\n====================================================\n");
    printf("               CHECK-IN CONFIRMATION                \n");
    printf("====================================================\n");
    printf("  Registration ID : %d\n", p->id);
    printf("  Patient Name    : %s (Age %d)\n", p->name, p->age);
    printf("  Condition       : %s\n", p->symptom);
    printf("  Priority Level  : %s\n", priorityText(p->priority));
    if (pos > 0) {
        printf("  Queue Position  : #%d (%d patient(s) ahead)\n", pos, pos - 1);
    }
    printf("====================================================\n");
}

static void showPatientSummary(const AppState *app, const Patient *p) {
    printf("\n----------------------------------------------------\n");
    printf("  PATIENT RECORD: %s (Reg ID: %d | Age %d)\n", p->name, p->id, p->age);
    printf("----------------------------------------------------\n");
    printf("  Condition      : %s\n", p->symptom);
    printf("  Severity       : %s\n", priorityText(p->priority));
    if (p->is_treated) {
        printf("  Status         : Attended / Under Care\n");
    } else {
        int pos = findQueuePosition(&app->triage, p->id);
        printf("  Status         : Waiting in Queue (#%d | %d ahead of you)\n",
               pos, (pos > 0) ? pos - 1 : 0);
    }
    printf("  Last Attended  : %s\n", p->last_attended[0] ? p->last_attended : "Not attended yet");
    printf("  Doctor Rx/Note : %s\n", p->prescription[0] ? p->prescription : "No prescription recorded yet");
    printf("  Next Visit     : %s\n", p->next_visit[0] ? p->next_visit : "Not scheduled");
    printf("----------------------------------------------------\n");
}

static void lookupPatientById(const AppState *app) {
    int id = 0;
    if (getNumber("\nEnter your Registration ID: ", &id) != 1) {
        printf("[Error] Invalid Registration ID.\n");
        return;
    }
    Patient *p = findById(app->head, id);
    if (!p) {
        printf("[Not Found] No record found for Reg ID %d.\n", id);
        return;
    }

    showPatientSummary(app, p);
    while (1) {
        printf("\n--- My Menu (Reg ID: %d | %s) ---\n", p->id, p->name);
        printf("  1. Check Status & Doctor Prescription\n");
        printf("  2. Last Attended & Next Visit Date\n");
        printf("  3. View Full Visit History\n");
        printf("  0. Back\n");

        int opt = -1;
        int rc = getNumber("Select Option: ", &opt);
        if (rc == -1 || opt == 0) break;
        if (rc == 0) { printf("[Error] Enter a number.\n"); continue; }

        if (opt == 1) {
            if (p->is_treated) printf("\n  Status         : Attended / Under Care\n");
            else {
                int pos = findQueuePosition(&app->triage, p->id);
                printf("\n  Status         : Waiting (#%d | %d ahead)\n", pos, pos > 0 ? pos - 1 : 0);
            }
            printf("  Doctor Rx/Note : %s\n", p->prescription[0] ? p->prescription : "None yet");
        } else if (opt == 2) {
            printf("\n  Last Attended  : %s\n", p->last_attended[0] ? p->last_attended : "Not attended yet");
            printf("  Next Visit     : %s\n", p->next_visit[0] ? p->next_visit : "Not scheduled");
            printf("  Doctor Rx/Note : %s\n", p->prescription[0] ? p->prescription : "None yet");
        } else if (opt == 3) {
            showHistory(p);
        } else {
            printf("[Error] Invalid option.\n");
        }
    }
}

static void patientPortal(AppState *app) {
    while (1) {
        printf("\n====================================================\n");
        printf("                  PATIENT PORTAL                    \n");
        printf("====================================================\n");
        printf("  1. New Patient Check-In\n");
        printf("  2. My Status, Prescription & Next Visit (by ID)\n");
        printf("  0. Back to Main Menu\n");

        int choice = -1;
        int rc = getNumber("Select Option: ", &choice);
        if (rc == -1 || choice == 0) break;
        if (rc == 0) { printf("[Error] Enter a number.\n"); continue; }

        if (choice == 1) checkInPatient(app);
        else if (choice == 2) lookupPatientById(app);
        else printf("[Error] Invalid option.\n");
    }
}

// ============================================================
// Admin / Staff Panel
// ============================================================

static void attendNext(AppState *app) {
    Patient *next = popNextPatient(&app->triage);
    if (!next) {
        printf("\n[Info] No patients waiting in the queue.\n");
        return;
    }

    printf("\n>>> Calling Next Patient <<<\n");
    printf("  Reg ID    : %d\n", next->id);
    printf("  Name      : %s (Age %d)\n", next->name, next->age);
    printf("  Condition : %s [%s]\n", next->symptom, priorityText(next->priority));
    printf("  Attended  : %s\n", next->last_attended);

    char note[LOG_LEN], date[DATE_LEN];
    if (getText("Doctor prescription/note (or Enter to skip): ", note, LOG_LEN) && note[0] != '\0') {
        savePrescriptionNote(next, note);
    } else {
        pushNote(next, "Attended by doctor");
    }
    if (getText("Next visit date (e.g. 05-12-2026, or Enter to skip): ", date, DATE_LEN) && date[0] != '\0') {
        snprintf(next->next_visit, DATE_LEN, "%s", date);
    }
    saveNow(app);
    printf("[Done] Patient %d marked as Attended.\n", next->id);
}

static Patient* pickPatient(Patient *head) {
    char query[NAME_LEN];
    int id = 0;
    if (!getText("\nEnter Registration ID or Name: ", query, NAME_LEN)) return NULL;
    trimSpaces(query);
    if (query[0] == '\0') return NULL;

    // If the whole query is an integer, look up by ID
    char extra;
    if (sscanf(query, "%d %c", &id, &extra) == 1) {
        Patient *p = findById(head, id);
        if (!p) printf("[Not Found] No patient with Reg ID %d.\n", id);
        return p;
    }

    Patient *matches[MAX_MATCHES];
    int count = searchByName(head, query, matches, MAX_MATCHES);
    if (count == 0) {
        printf("[Not Found] No patient matching \"%s\".\n", query);
        return NULL;
    }
    if (count == 1) return matches[0];

    printf("\nMultiple patients matched:\n");
    for (int i = 0; i < count; i++) {
        printf("  %d. [ID %d] %s (%s)\n", i + 1, matches[i]->id, matches[i]->name, matches[i]->symptom);
    }
    int pick = 0;
    if (getNumber("Select number: ", &pick) != 1 || pick < 1 || pick > count) {
        printf("[Error] Invalid selection.\n");
        return NULL;
    }
    return matches[pick - 1];
}

static void managePatient(AppState *app) {
    Patient *p = pickPatient(app->head);
    if (!p) return;

    while (1) {
        printf("\n--- Managing: %s (Reg ID: %d | %s | %s | %s) ---\n",
               p->name, p->id, p->symptom, priorityText(p->priority),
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
        int rc = getNumber("Choose Action: ", &action);
        if (rc == -1 || action == 0) break;
        if (rc == 0) { printf("[Error] Enter a number.\n"); continue; }

        if (action == 1) {
            showPatientSummary(app, p);
            showHistory(p);
        } else if (action == 2) {
            char note[LOG_LEN];
            if (getText("Enter prescription/note: ", note, LOG_LEN) && note[0] != '\0') {
                savePrescriptionNote(p, note);
                int moved = (markAttended(&app->triage, p) == 1);
                saveNow(app);
                printf("[Saved] Prescription updated%s.\n", moved ? " & patient marked Attended" : "");
            }
        } else if (action == 3) {
            char date[DATE_LEN];
            if (getText("Enter next visit date (e.g. 05-12-2026): ", date, DATE_LEN) && date[0] != '\0') {
                snprintf(p->next_visit, DATE_LEN, "%s", date);
                int moved = (markAttended(&app->triage, p) == 1);
                saveNow(app);
                printf("[Saved] Next visit set%s.\n", moved ? " & patient marked Attended" : "");
            }
        } else if (action == 4) {
            if (p->is_treated) {
                printf("[Info] Already marked as Attended (Last: %s).\n",
                       p->last_attended[0] ? p->last_attended : "N/A");
            } else {
                markAttended(&app->triage, p);
                pushNote(p, "Marked as attended by staff");
                saveNow(app);
                printf("[Updated] Patient %d marked as Attended.\n", p->id);
            }
        } else if (action == 5) {
            char undone[LOG_LEN];
            if (popNote(p, undone)) {
                saveNow(app);
                printf("[Removed] \"%s\"\n", undone);
            } else {
                printf("[Info] No notes to undo.\n");
            }
        } else if (action == 6) {
            int lvl = 0;
            if (p->is_treated) {
                printf("[Info] Patient has already been attended.\n");
            } else if (getNumber("New Urgency (1: CRITICAL, 2: HIGH): ", &lvl) != 1 || (lvl != 1 && lvl != 2)) {
                printf("[Error] Invalid urgency level.\n");
            } else {
                int res = escalateUrgency(&app->triage, p->id, (Priority)lvl);
                if (res == 1) {
                    pushNote(p, "Urgency escalated by staff");
                    saveNow(app);
                    printf("[Updated] Priority raised to %s.\n", priorityText((Priority)lvl));
                } else {
                    printf("[Info] Patient already has equal or higher urgency.\n");
                }
            }
        } else if (action == 7) {
            int id = p->id;
            removeFromQueue(&app->triage, id);
            deletePatientFromList(&app->head, id);
            saveNow(app);
            printf("[Discharged] Patient %d removed.\n", id);
            return;
        } else {
            printf("[Error] Invalid option.\n");
        }
    }
}

static void adminPanel(AppState *app) {
    while (1) {
        printf("\n====================================================\n");
        printf("                ADMIN / STAFF PANEL                 \n");
        printf("====================================================\n");
        printf("  1. Attend Next Patient\n");
        printf("  2. View Waiting Queue\n");
        printf("  3. Manage a Patient\n");
        printf("  4. View All Patients\n");
        printf("  0. Back to Main Menu\n");

        int choice = -1;
        int rc = getNumber("Select Option: ", &choice);
        if (rc == -1 || choice == 0) break;
        if (rc == 0) { printf("[Error] Enter a number.\n"); continue; }

        if (choice == 1) attendNext(app);
        else if (choice == 2) showWaitingQueue(&app->triage);
        else if (choice == 3) managePatient(app);
        else if (choice == 4) showAllPatients(app->head);
        else printf("[Error] Invalid option.\n");
    }
}

int main(void) {
    AppState app;
    app.head = NULL;
    initQueue(&app.triage);
    app.next_id = 1001;
    app.arrival_counter = 0;

    int max_id = 1000;
    if (loadPatients(&app.head, DATA_FILE, &max_id, &app.arrival_counter)) {
        app.next_id = max_id + 1;
        int waiting = 0;
        for (Patient *c = app.head; c != NULL; c = c->next) {
            if (!c->is_treated && addToQueue(&app.triage, c)) waiting++;
        }
        printf("[System] Loaded saved records (%d waiting).\n", waiting);
    }

    while (1) {
        printf("\n====================================================\n");
        printf("         HOSPITAL TRIAGE & PATIENT SYSTEM           \n");
        printf("====================================================\n");
        printf("  1. Patient Portal (Check-In & My Status)\n");
        printf("  2. Admin / Staff Panel\n");
        printf("  0. Save & Exit\n");

        int choice = -1;
        int rc = getNumber("Select Option: ", &choice);
        if (rc == -1 || choice == 0) {
            saveNow(&app);
            printf("[System] Records saved. Goodbye!\n");
            break;
        }
        if (rc == 0) { printf("[Error] Enter a number.\n"); continue; }

        if (choice == 1) patientPortal(&app);
        else if (choice == 2) adminPanel(&app);
        else printf("[Error] Invalid option.\n");
    }

    freePatientList(&app.head);
    return 0;
}
