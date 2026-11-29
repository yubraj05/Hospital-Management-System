# Simplified C Version (Viva-Friendly) + Desktop GUI

This folder (`simple_c_version/`) has **all the same features and bug fixes** as the main C project, written with simpler, easier-to-explain logic for a SEM 3 viva—and includes its own standalone **Python `Tkinter` GUI**.

## Files
* `hospital.h` — Structs (`Patient`, `HistoryStack`, `TriageQueue`, `SymptomInfo`) and function declarations.
* `hospital.c` — Clean implementations of the **Singly Linked List**, **LIFO Stack**, **Min-Heap**, duplicate check-in guard, and `patients.dat` file save/load.
* `main.c` — Terminal CLI (`hospital_triage.exe`) for the **Patient Portal** and **Admin / Staff Panel**.
* `api.c` — Simple `--api` JSON bridge (`hospital_gui_core.exe`) used by `gui.py`.
* `gui.py` — Standalone `Tkinter` desktop GUI for this simplified C backend.

## What Was Simplified (Without Losing Features or Safety)
1. **Fixed-size heap array (`Patient *heap[200]`):** Removes `malloc` + `realloc` heap resizing and `freeTriageQueue`.
2. **Simple selection sort on a local array (`getSortedWaiting`):** Replaces temporary heap cloning (`memcpy` + `malloc`) for `findQueuePosition` and `showWaitingQueue`.
3. **`fgets` + `sscanf` (`getNumber` / `getText`):** Replaces `strtol` + `endptr` pointer math while still preventing invalid input bugs and `EOF` infinite loops.

## Build & Run
```powershell
cd simple_c_version

# Run Desktop GUI
gcc -Wall -Wextra -Wpedantic -std=c11 api.c hospital.c -o hospital_gui_core.exe
python gui.py

# Or run Terminal CLI
gcc -Wall -Wextra -Wpedantic -std=c11 main.c hospital.c -o hospital_triage.exe
.\hospital_triage.exe
```
