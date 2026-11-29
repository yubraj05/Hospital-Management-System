#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "hospital.h"

#define DATA_FILE "patients.dat"
#define INITIAL_TRIAGE_CAPACITY 64

typedef struct {
    Patient *records;
    TriageQueue *triage;
    int next_id;
    long arrival_counter;
} ApiContext;

static void printJsonString(const char *s) {
    putchar('"');
    if (s) {
        for (const unsigned char *p = (const unsigned char*)s; *p; p++) {
            if (*p == '"') printf("\\\"");
            else if (*p == '\\') printf("\\\\");
            else if (*p == '\n') printf("\\n");
            else if (*p == '\r') printf("\\r");
            else if (*p == '\t') printf("\\t");
            else if (*p < 0x20) printf("\\u%04x", *p);
            else putchar(*p);
        }
    }
    putchar('"');
}

static void printPatientJson(const ApiContext *app, const Patient *p) {
    int pos = p->is_treated ? 0 : getQueuePosition(app->triage, p->id);
    printf("{\"id\":%d,\"name\":", p->id);
    printJsonString(p->name);
    printf(",\"age\":%d,\"symptom\":", p->age);
    printJsonString(p->symptom);
    printf(",\"priority\":");
    printJsonString(priorityLabel(p->priority));
    printf(",\"priority_code\":%d,\"is_treated\":%s,\"queue_pos\":%d,\"last_attended\":",
           (int)p->priority, p->is_treated ? "true" : "false", pos);
    printJsonString(p->last_attended);
    printf(",\"next_visit\":");
    printJsonString(p->next_visit);
    printf(",\"prescription\":");
    printJsonString(p->prescription);
    printf(",\"history\":[");
    for (int i = p->history.top; i >= 0; i--) {
        if (i < p->history.top) putchar(',');
        printJsonString(p->history.logs[i]);
    }
    printf("]}");
}

static void printJsonError(const char *msg) {
    printf("{\"ok\":false,\"error\":");
    printJsonString(msg);
    printf("}\n");
}

static int parseStrictIntArg(const char *s, int *out) {
    if (!s || *s == '\0') return 0;
    char *endptr = NULL;
    long val = strtol(s, &endptr, 10);
    if (endptr == s || *endptr != '\0' || val < INT_MIN || val > INT_MAX) return 0;
    *out = (int)val;
    return 1;
}

static int runApiCommand(ApiContext *app, int argc, char **argv) {
    if (argc < 3) {
        printJsonError("Missing API command.");
        return 1;
    }
    const char *cmd = argv[2];

    if (strcmp(cmd, "symptoms") == 0) {
        int count = getSymptomCount();
        printf("{\"ok\":true,\"symptoms\":[");
        for (int i = 1; i <= count; i++) {
            const SymptomInfo *s = getSymptomByChoice(i);
            if (i > 1) putchar(',');
            printf("{\"code\":%d,\"label\":", s->code);
            printJsonString(s->label);
            printf(",\"priority\":");
            printJsonString(priorityLabel(s->priority));
            putchar('}');
        }
        printf("]}\n");
        return 0;
    }

    if (strcmp(cmd, "checkin") == 0) {
        if (argc < 6) {
            printJsonError("Usage: checkin <name> <age> <symptom_code>");
            return 1;
        }
        const char *name = argv[3];
        int age = 0, sym_code = 0;
        if (name[0] == '\0') {
            printJsonError("Name cannot be empty.");
            return 1;
        }
        if (!parseStrictIntArg(argv[4], &age) || age < 0 || age > 120) {
            printJsonError("Age must be between 0 and 120.");
            return 1;
        }
        if (!parseStrictIntArg(argv[5], &sym_code)) {
            printJsonError("Invalid symptom code.");
            return 1;
        }
        const SymptomInfo *info = getSymptomByChoice(sym_code);
        if (!info) {
            printJsonError("Symptom code out of range.");
            return 1;
        }

        Patient *p = NULL;
        CheckInResult res = registerOrRequeuePatient(&app->records, app->triage,
                                                     &app->next_id, &app->arrival_counter,
                                                     name, age, info, &p);
        if (res == CHECKIN_DUPLICATE_WAITING && p) {
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "%s (Age %d) is already in the waiting queue (Reg ID: %d).",
                     p->name, p->age, p->id);
            printJsonError(msg);
            return 1;
        }
        if (res == CHECKIN_ERROR || !p) {
            printJsonError("Could not register patient.");
            return 1;
        }
        saveRecordsToFile(app->records, DATA_FILE);

        printf("{\"ok\":true,\"requeued\":%s,\"patient\":",
               res == CHECKIN_REQUEUED ? "true" : "false");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "status") == 0) {
        int id = 0;
        if (argc < 4 || !parseStrictIntArg(argv[3], &id)) {
            printJsonError("Invalid Registration ID.");
            return 1;
        }
        Patient *p = findPatientById(app->records, id);
        if (!p) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "queue") == 0) {
        int count = 0;
        Patient **ordered = getOrderedWaitingList(app->triage, &count);
        printf("{\"ok\":true,\"queue\":[");
        for (int i = 0; i < count; i++) {
            if (i > 0) putchar(',');
            printPatientJson(app, ordered[i]);
        }
        printf("]}\n");
        free(ordered);
        return 0;
    }

    if (strcmp(cmd, "all") == 0) {
        printf("{\"ok\":true,\"patients\":[");
        int first = 1;
        for (Patient *curr = app->records; curr != NULL; curr = curr->next) {
            if (!first) putchar(',');
            first = 0;
            printPatientJson(app, curr);
        }
        printf("]}\n");
        return 0;
    }

    if (strcmp(cmd, "attend_next") == 0) {
        Patient *next = treatNextPatient(app->triage);
        if (!next) {
            printJsonError("No patients waiting in the queue.");
            return 1;
        }
        const char *note = (argc >= 4) ? argv[3] : "";
        const char *next_date = (argc >= 5) ? argv[4] : "";
        if (note[0] != '\0') {
            recordDoctorNote(next, note);
        } else {
            pushHistory(next, "Attended by doctor");
        }
        if (next_date[0] != '\0') {
            snprintf(next->next_visit, DATE_LEN, "%s", next_date);
        }
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, next);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "add_rx") == 0) {
        int id = 0;
        if (argc < 5 || !parseStrictIntArg(argv[3], &id) || argv[4][0] == '\0') {
            printJsonError("Valid patient ID and prescription note required.");
            return 1;
        }
        Patient *p = findPatientById(app->records, id);
        if (!p) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        recordDoctorNote(p, argv[4]);
        int attended_status = markPatientAttended(app->triage, p);
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"transitioned\":%s,\"patient\":",
               attended_status == 1 ? "true" : "false");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "set_next_date") == 0) {
        int id = 0;
        if (argc < 5 || !parseStrictIntArg(argv[3], &id) || argv[4][0] == '\0') {
            printJsonError("Valid patient ID and next visit date required.");
            return 1;
        }
        Patient *p = findPatientById(app->records, id);
        if (!p) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        snprintf(p->next_visit, DATE_LEN, "%s", argv[4]);
        int attended_status = markPatientAttended(app->triage, p);
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"transitioned\":%s,\"patient\":",
               attended_status == 1 ? "true" : "false");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "mark_attended") == 0) {
        int id = 0;
        if (argc < 4 || !parseStrictIntArg(argv[3], &id)) {
            printJsonError("Invalid patient ID.");
            return 1;
        }
        Patient *p = findPatientById(app->records, id);
        if (!p) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        if (p->is_treated) {
            printJsonError("Patient is already marked as Attended.");
            return 1;
        }
        markPatientAttended(app->triage, p);
        pushHistory(p, "Marked as attended by staff");
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "undo_note") == 0) {
        int id = 0;
        if (argc < 4 || !parseStrictIntArg(argv[3], &id)) {
            printJsonError("Invalid patient ID.");
            return 1;
        }
        Patient *p = findPatientById(app->records, id);
        if (!p) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        char undone[LOG_LEN];
        if (!popHistory(p, undone)) {
            printJsonError("No notes to undo.");
            return 1;
        }
        syncPrescriptionAfterUndo(p, undone);
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"removed\":");
        printJsonString(undone);
        printf(",\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "escalate") == 0) {
        int id = 0, level = 0;
        if (argc < 5 || !parseStrictIntArg(argv[3], &id) ||
            !parseStrictIntArg(argv[4], &level) || (level != 1 && level != 2)) {
            printJsonError("Valid waiting ID and urgency level (1 or 2) required.");
            return 1;
        }
        Patient *p = findPatientById(app->records, id);
        if (!p) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        if (p->is_treated) {
            printJsonError("Patient has already been attended.");
            return 1;
        }
        int res = escalatePatientPriority(app->triage, id, (Priority)level);
        if (res == -1) {
            printJsonError("Patient already has equal or higher urgency.");
            return 1;
        }
        if (res == 0) {
            printJsonError("Patient not found in waiting queue.");
            return 1;
        }
        pushHistory(p, "Urgency escalated by staff");
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "discharge") == 0) {
        int id = 0;
        if (argc < 4 || !parseStrictIntArg(argv[3], &id)) {
            printJsonError("Invalid patient ID.");
            return 1;
        }
        removeFromTriageById(app->triage, id);
        if (!removePatientRecord(&app->records, id)) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        saveRecordsToFile(app->records, DATA_FILE);
        printf("{\"ok\":true,\"id\":%d}\n", id);
        return 0;
    }

    printJsonError("Unknown API command.");
    return 1;
}

int main(int argc, char **argv) {
    ApiContext app;
    app.records = NULL;
    app.triage = initTriageQueue(INITIAL_TRIAGE_CAPACITY);
    app.next_id = 1001;
    app.arrival_counter = 0;

    if (!app.triage) {
        printJsonError("Could not initialize triage queue.");
        return 1;
    }

    int max_id = 1000;
    if (loadRecordsFromFile(&app.records, DATA_FILE, &max_id, &app.arrival_counter)) {
        app.next_id = max_id + 1;
        for (Patient *curr = app.records; curr != NULL; curr = curr->next) {
            if (!curr->is_treated) {
                enqueueTriage(app.triage, curr);
            }
        }
    }

    if (argc < 2 || strcmp(argv[1], "--api") != 0) {
        printJsonError("GUI backend requires --api <command>.");
        freeTriageQueue(app.triage);
        freeAllRecords(&app.records);
        return 1;
    }

    int exit_code = runApiCommand(&app, argc, argv);
    freeTriageQueue(app.triage);
    freeAllRecords(&app.records);
    return exit_code;
}
