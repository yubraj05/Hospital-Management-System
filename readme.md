# Hospital Triage & Patient Management System

A lightweight **Hospital Triage & Patient Management System** built in **C (C11)** with a **Python (`Tkinter`) Desktop GUI** and an **interactive Terminal CLI**.

The system automates emergency prioritization using symptom-based severity assessment, prevents duplicate waiting-queue check-ins, tracks prescriptions and follow-up dates, and persists all patient records across runs.

---

## Features

### Patient Portal
* **Self Check-In:** Enter Name, Age, and select from 10 plain-language symptoms/conditions (no manual ID or vitals entry required).
* **Auto Registration ID & Severity:** Automatically assigns sequential IDs (`1001`, `1002`, ...) and classifies priority (`CRITICAL`, `HIGH`, `NORMAL`).
* **Duplicate Prevention & Re-Check-In:** Blocks duplicate check-ins while a patient (matching normalized name + age) is already waiting, and cleanly re-queues returning attended patients under their existing ID.
* **Personal ID Lookup:** Enter a Registration ID to view a patient-only dashboard with:
  * Current status & live queue position
  * Doctor's prescription / note
  * Last attended timestamp & next visit date
  * Full visit & prescription history

### Admin / Staff Panel
* **Attend Next Patient:** Calls the highest-urgency waiting patient from the priority queue, stamps `last_attended`, and records prescription + next visit date.
* **View Waiting Queue:** Displays waiting patients in exact priority + FCFS service order.
* **Manage Patient (Search by ID or Name):**
  * View full details & history
  * Add/update prescription or set next visit date *(automatically marks a waiting patient as `Attended`)*
  * Explicitly mark as `Attended`
  * Escalate urgency (`CRITICAL` / `HIGH`)
  * Undo last note (automatically restores previous prescription if needed)
  * Discharge / remove patient record

---

## Project Structure

| File | Purpose |
|---|---|
| `hospital.h` | Shared header with constants, structs (`Patient`, `HistoryStack`, `TriageQueue`, `SymptomInfo`), and prototypes |
| `hospital.c` | Core C backend: Linked List, LIFO History Stack, Min-Heap Priority Queue, duplicate check-in guard, and `patients.dat` binary I/O |
| `main.c` | Standalone interactive Terminal CLI |
| `api.c` | Stateless `--api <command>` JSON bridge used by the Python GUI |
| `gui.py` | Python `Tkinter` / `ttk` desktop GUI (`Patient Portal` + `Admin / Staff Panel`) |
| `hospital.exe` | Compiled Terminal CLI (`main.c` + `hospital.c`) |
| `hospital_core.exe` | Compiled GUI backend (`api.c` + `hospital.c`) |
| `patients.dat` | Binary runtime data file created/updated automatically |
| `Hospital_Triage_Project_Documentation.pdf` | Detailed project report (files, problem statement, objectives, flowchart, and data structures) |

---

## Requirements

* **C Compiler:** `gcc` (MinGW or GCC supporting C11)
* **Python:** Python 3.x with built-in `tkinter` *(no third-party `pip` packages required)*

---

## Build & Run

### 1. Run the Desktop GUI (Recommended)
Compile the GUI backend (if not already built) and launch `gui.py`:
```powershell
gcc -Wall -Wextra -Wpedantic -std=c11 api.c hospital.c -o hospital_core.exe
python gui.py
```

### 2. Run the Terminal CLI
Compile and run `hospital.exe`:
```powershell
gcc -Wall -Wextra -Wpedantic -std=c11 main.c hospital.c -o hospital.exe
.\hospital.exe
```

> **Note:** Both interfaces read and write the same `patients.dat` file—avoid keeping both open and modifying records at the same time.

---

## Data Structures Used

* **Binary Min-Heap (`TriageQueue`):** Priority queue ordered by `(priority, arrival_order)` supporting `O(log n)` enqueue, extract-min, and decrease-key escalation.
* **Singly Linked List (`Patient *records`):** Master record list for waiting and attended patients with ID/name search and discharge removal.
* **LIFO Array Stack (`HistoryStack`):** Per-patient note and prescription audit trail (`MAX_HISTORY = 20`) with `O(1)` push/pop undo.
* **Static Lookup Array (`SYMPTOM_CATALOG`):** `O(1)` mapping from symptom code (`1–10`) to clinical label and severity tier.
