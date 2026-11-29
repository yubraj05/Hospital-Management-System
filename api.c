#include <stdio.h>
#include <string.h>
#include "hospital.h"

#define DATA_FILE "patients.dat"

typedef struct {
    Patient *head;
    TriageQueue triage;
    int next_id;
    long arrival_counter;
} ApiApp;

static void printJsonStr(const char *s) {
    putchar('"');
    for (int i = 0; s && s[i] != '\0'; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') printf("\\\"");
        else if (c == '\\') printf("\\\\");
        else if (c == '\n') printf("\\n");
        else if (c == '\r') printf("\\r");
        else if (c == '\t') printf("\\t");
        else if (c >= 0x20) putchar(c);
    }
    putchar('"');
}

static void printJsonError(const char *msg) {
    printf("{\"ok\":false,\"error\":");
    printJsonStr(msg);
    printf("}\n");
}

static int parseIntArg(const char *s, int *out) {
    char extra;
    return s && sscanf(s, " %d %c", out, &extra) == 1;
}

static void printPatientJson(const ApiApp *app, const Patient *p) {
    int pos = p->is_treated ? 0 : findQueuePosition(&app->triage, p->id);
    printf("{\"id\":%d,\"name\":", p->id);
    printJsonStr(p->name);
    printf(",\"age\":%d,\"symptom\":", p->age);
    printJsonStr(p->symptom);
    printf(",\"priority\":");
    printJsonStr(priorityText(p->priority));
    printf(",\"priority_code\":%d,\"is_treated\":%s,\"queue_pos\":%d,\"last_attended\":",
           (int)p->priority, p->is_treated ? "true" : "false", pos);
    printJsonStr(p->last_attended);
    printf(",\"next_visit\":");
    printJsonStr(p->next_visit);
    printf(",\"prescription\":");
    printJsonStr(p->prescription);
    printf(",\"history\":[");
    for (int i = p->history.top; i >= 0; i--) {
        if (i < p->history.top) putchar(',');
        printJsonStr(p->history.logs[i]);
    }
    printf("]}");
}

static int runCommand(ApiApp *app, int argc, char *argv[]) {
    if (argc < 3) {
        printJsonError("Missing API command.");
        return 1;
    }
    const char *cmd = argv[2];

    if (strcmp(cmd, "symptoms") == 0) {
        printf("{\"ok\":true,\"symptoms\":[");
        for (int i = 1; i <= 10; i++) {
            const SymptomInfo *s = getSymptom(i);
            if (i > 1) putchar(',');
            printf("{\"code\":%d,\"label\":", s->code);
            printJsonStr(s->label);
            printf(",\"priority\":");
            printJsonStr(priorityText(s->priority));
            putchar('}');
        }
        printf("]}\n");
        return 0;
    }

    if (strcmp(cmd, "checkin") == 0) {
        if (argc < 6) { printJsonError("Missing check-in details."); return 1; }

        char name[NAME_LEN];
        snprintf(name, NAME_LEN, "%s", argv[3]);
        trimSpaces(name);

        int age = 0, sym_code = 0;
        if (name[0] == '\0') { printJsonError("Name cannot be empty."); return 1; }
        if (!parseIntArg(argv[4], &age) || age < 0 || age > 120) {
            printJsonError("Age must be between 0 and 120.");
            return 1;
        }
        const SymptomInfo *info = parseIntArg(argv[5], &sym_code) ? getSymptom(sym_code) : NULL;
        if (!info) { printJsonError("Invalid symptom choice."); return 1; }

        Patient *existing = findByNameAndAge(app->head, name, age);
        if (existing != NULL) {
            if (!existing->is_treated) {
                char msg[160];
                snprintf(msg, sizeof(msg),
                         "%s (Age %d) is already in the waiting queue (Reg ID: %d).",
                         existing->name, existing->age, existing->id);
                printJsonError(msg);
                return 1;
            }
            app->arrival_counter++;
            existing->is_treated = 0;
            snprintf(existing->symptom, SYMPTOM_LEN, "%s", info->label);
            existing->priority = info->priority;
            existing->arrival_order = app->arrival_counter;

            char log_msg[LOG_LEN];
            snprintf(log_msg, LOG_LEN, "Re-checked in: %s [%s]",
                     info->label, priorityText(info->priority));
            pushNote(existing, log_msg);
            addToQueue(&app->triage, existing);
            savePatients(app->head, DATA_FILE);

            printf("{\"ok\":true,\"requeued\":true,\"patient\":");
            printPatientJson(app, existing);
            printf("}\n");
            return 0;
        }

        int new_id = app->next_id++;
        app->arrival_counter++;
        Patient *p = createPatient(new_id, name, age, info->label,
                                   info->priority, app->arrival_counter);
        if (!p) { printJsonError("Out of memory."); return 1; }

        char log_msg[LOG_LEN];
        snprintf(log_msg, LOG_LEN, "Checked in: %s [%s]",
                 info->label, priorityText(info->priority));
        pushNote(p, log_msg);
        addPatientToList(&app->head, p);
        addToQueue(&app->triage, p);
        savePatients(app->head, DATA_FILE);

        printf("{\"ok\":true,\"requeued\":false,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "status") == 0) {
        int id = 0;
        Patient *p = (argc >= 4 && parseIntArg(argv[3], &id)) ? findById(app->head, id) : NULL;
        if (!p) { printJsonError("Patient ID not found."); return 1; }
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "queue") == 0) {
        Patient *sorted[MAX_QUEUE];
        int count = getSortedWaiting(&app->triage, sorted);
        printf("{\"ok\":true,\"queue\":[");
        for (int i = 0; i < count; i++) {
            if (i > 0) putchar(',');
            printPatientJson(app, sorted[i]);
        }
        printf("]}\n");
        return 0;
    }

    if (strcmp(cmd, "all") == 0) {
        printf("{\"ok\":true,\"patients\":[");
        int first = 1;
        for (Patient *c = app->head; c != NULL; c = c->next) {
            if (!first) putchar(',');
            first = 0;
            printPatientJson(app, c);
        }
        printf("]}\n");
        return 0;
    }

    if (strcmp(cmd, "attend_next") == 0) {
        Patient *next = popNextPatient(&app->triage);
        if (!next) { printJsonError("No patients waiting in the queue."); return 1; }
        const char *note = (argc >= 4) ? argv[3] : "";
        const char *date = (argc >= 5) ? argv[4] : "";
        if (note[0] != '\0') savePrescriptionNote(next, note);
        else pushNote(next, "Attended by doctor");
        if (date[0] != '\0') snprintf(next->next_visit, DATE_LEN, "%s", date);
        savePatients(app->head, DATA_FILE);

        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, next);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "add_rx") == 0) {
        int id = 0;
        Patient *p = (argc >= 5 && parseIntArg(argv[3], &id)) ? findById(app->head, id) : NULL;
        if (!p || argv[4][0] == '\0') {
            printJsonError("Valid patient ID and prescription required.");
            return 1;
        }
        savePrescriptionNote(p, argv[4]);
        int transitioned = (markAttended(&app->triage, p) == 1);
        savePatients(app->head, DATA_FILE);
        printf("{\"ok\":true,\"transitioned\":%s,\"patient\":", transitioned ? "true" : "false");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "set_next_date") == 0) {
        int id = 0;
        Patient *p = (argc >= 5 && parseIntArg(argv[3], &id)) ? findById(app->head, id) : NULL;
        if (!p || argv[4][0] == '\0') {
            printJsonError("Valid patient ID and date required.");
            return 1;
        }
        snprintf(p->next_visit, DATE_LEN, "%s", argv[4]);
        int transitioned = (markAttended(&app->triage, p) == 1);
        savePatients(app->head, DATA_FILE);
        printf("{\"ok\":true,\"transitioned\":%s,\"patient\":", transitioned ? "true" : "false");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "mark_attended") == 0) {
        int id = 0;
        Patient *p = (argc >= 4 && parseIntArg(argv[3], &id)) ? findById(app->head, id) : NULL;
        if (!p) { printJsonError("Patient ID not found."); return 1; }
        if (p->is_treated) { printJsonError("Patient is already marked as Attended."); return 1; }
        markAttended(&app->triage, p);
        pushNote(p, "Marked as attended by staff");
        savePatients(app->head, DATA_FILE);
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "undo_note") == 0) {
        int id = 0;
        Patient *p = (argc >= 4 && parseIntArg(argv[3], &id)) ? findById(app->head, id) : NULL;
        if (!p) { printJsonError("Patient ID not found."); return 1; }
        char undone[LOG_LEN];
        if (!popNote(p, undone)) { printJsonError("No notes to undo."); return 1; }
        savePatients(app->head, DATA_FILE);
        printf("{\"ok\":true,\"removed\":");
        printJsonStr(undone);
        printf(",\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "escalate") == 0) {
        int id = 0, lvl = 0;
        Patient *p = (argc >= 5 && parseIntArg(argv[3], &id)) ? findById(app->head, id) : NULL;
        if (!p || !parseIntArg(argv[4], &lvl) || (lvl != 1 && lvl != 2)) {
            printJsonError("Valid patient ID and urgency (1 or 2) required.");
            return 1;
        }
        if (p->is_treated) { printJsonError("Patient has already been attended."); return 1; }
        int res = escalateUrgency(&app->triage, id, (Priority)lvl);
        if (res != 1) {
            printJsonError("Patient already has equal or higher urgency.");
            return 1;
        }
        pushNote(p, "Urgency escalated by staff");
        savePatients(app->head, DATA_FILE);
        printf("{\"ok\":true,\"patient\":");
        printPatientJson(app, p);
        printf("}\n");
        return 0;
    }

    if (strcmp(cmd, "discharge") == 0) {
        int id = 0;
        if (argc < 4 || !parseIntArg(argv[3], &id)) {
            printJsonError("Invalid patient ID.");
            return 1;
        }
        removeFromQueue(&app->triage, id);
        if (!deletePatientFromList(&app->head, id)) {
            printJsonError("Patient ID not found.");
            return 1;
        }
        savePatients(app->head, DATA_FILE);
        printf("{\"ok\":true,\"id\":%d}\n", id);
        return 0;
    }

    printJsonError("Unknown API command.");
    return 1;
}

int main(int argc, char *argv[]) {
    ApiApp app;
    app.head = NULL;
    initQueue(&app.triage);
    app.next_id = 1001;
    app.arrival_counter = 0;

    int max_id = 1000;
    if (loadPatients(&app.head, DATA_FILE, &max_id, &app.arrival_counter)) {
        app.next_id = max_id + 1;
        for (Patient *c = app.head; c != NULL; c = c->next) {
            if (!c->is_treated) addToQueue(&app.triage, c);
        }
    }

    if (argc < 2 || strcmp(argv[1], "--api") != 0) {
        printJsonError("Run via gui.py or pass --api <command>.");
        freePatientList(&app.head);
        return 1;
    }

    int code = runCommand(&app, argc, argv);
    freePatientList(&app.head);
    return code;
}
