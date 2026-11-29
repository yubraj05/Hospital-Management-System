import json
import os
import subprocess
import tkinter as tk
from tkinter import messagebox, simpledialog, ttk

BASE_DIR = os.path.dirname(os.path.abspath(__file__))

PRIORITY_COLORS = {
    "CRITICAL": ("#FDE8E8", "#991B1B"),
    "HIGH": ("#FEF3C7", "#92400E"),
    "NORMAL": ("#DCFCE7", "#166534"),
}


def find_backend_exe() -> str:
    for name in ("hospital_core.exe", "hospital.exe"):
        path = os.path.join(BASE_DIR, name)
        if os.path.exists(path):
            return path
    raise FileNotFoundError(
        "Backend executable not found. Compile with: gcc main.c hospital.c -o hospital_core.exe"
    )


class HospitalBackend:
    def __init__(self) -> None:
        self.exe_path = find_backend_exe()

    def call(self, *args: str) -> dict:
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        proc = subprocess.run(
            [self.exe_path, "--api", *args],
            cwd=BASE_DIR,
            capture_output=True,
            text=True,
            creationflags=flags,
        )
        raw = (proc.stdout or "").strip()
        if not raw:
            raise RuntimeError(proc.stderr.strip() or "No response from backend.")
        data = json.loads(raw)
        if not data.get("ok", False):
            raise ValueError(data.get("error", "Operation failed."))
        return data


class HospitalAppGUI:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title("Hospital Triage & Patient Management System")
        self.root.geometry("1160x720")
        self.root.minsize(980, 640)
        self.root.configure(bg="#F4F7FA")

        try:
            self.api = HospitalBackend()
            self.symptoms = self.api.call("symptoms")["symptoms"]
        except Exception as exc:
            messagebox.showerror("Startup Error", str(exc))
            self.root.destroy()
            return

        self.all_patients: list[dict] = []
        self.waiting_queue: list[dict] = []
        self.selected_patient: dict | None = None
        self.active_portal_patient: dict | None = None

        self._setup_styles()
        self._build_header()
        self._build_notebook()
        self.refresh_admin_data()

    def _setup_styles(self) -> None:
        style = ttk.Style()
        style.theme_use("clam")
        style.configure("TFrame", background="#F4F7FA")
        style.configure("Card.TFrame", background="#FFFFFF", relief="solid", borderwidth=1)
        style.configure("Header.TFrame", background="#1E3A5F")
        style.configure(
            "HeaderTitle.TLabel",
            background="#1E3A5F",
            foreground="#FFFFFF",
            font=("Segoe UI", 16, "bold"),
        )
        style.configure(
            "HeaderSub.TLabel",
            background="#1E3A5F",
            foreground="#CBD5E1",
            font=("Segoe UI", 10),
        )
        style.configure(
            "CardTitle.TLabel",
            background="#FFFFFF",
            foreground="#0F172A",
            font=("Segoe UI", 12, "bold"),
        )
        style.configure(
            "CardText.TLabel",
            background="#FFFFFF",
            foreground="#334155",
            font=("Segoe UI", 10),
        )
        style.configure(
            "Muted.TLabel",
            background="#FFFFFF",
            foreground="#64748B",
            font=("Segoe UI", 9),
        )
        style.configure(
            "Primary.TButton",
            font=("Segoe UI", 10, "bold"),
            padding=(12, 6),
        )
        style.configure("Action.TButton", font=("Segoe UI", 9), padding=(8, 5))
        style.configure("Treeview", rowheight=28, font=("Segoe UI", 9))
        style.configure("Treeview.Heading", font=("Segoe UI", 9, "bold"))

    def _build_header(self) -> None:
        header = ttk.Frame(self.root, style="Header.TFrame", padding=(18, 12))
        header.pack(fill="x")

        left = ttk.Frame(header, style="Header.TFrame")
        left.pack(side="left")
        ttk.Label(
            left, text="Hospital Triage & Patient System", style="HeaderTitle.TLabel"
        ).pack(anchor="w")
        ttk.Label(
            left,
            text="Automated Priority Triage  |  Patient Self Check-In  |  Staff Management",
            style="HeaderSub.TLabel",
        ).pack(anchor="w")

        self.stats_var = tk.StringVar(value="Waiting: 0  |  Attended: 0  |  Total: 0")
        ttk.Label(
            header, textvariable=self.stats_var, style="HeaderSub.TLabel"
        ).pack(side="right", anchor="center")

    def _build_notebook(self) -> None:
        self.notebook = ttk.Notebook(self.root)
        self.notebook.pack(fill="both", expand=True, padx=14, pady=12)

        self.patient_tab = ttk.Frame(self.notebook, padding=10)
        self.admin_tab = ttk.Frame(self.notebook, padding=10)

        self.notebook.add(self.patient_tab, text="  Patient Portal  ")
        self.notebook.add(self.admin_tab, text="  Admin / Staff Panel  ")
        self.notebook.bind("<<NotebookTabChanged>>", lambda _e: self.refresh_admin_data())

        self._build_patient_portal()
        self._build_admin_panel()

    # =========================================================================
    # PATIENT PORTAL
    # =========================================================================
    def _build_patient_portal(self) -> None:
        self.patient_tab.columnconfigure(0, weight=1)
        self.patient_tab.columnconfigure(1, weight=1)
        self.patient_tab.rowconfigure(0, weight=1)

        # --- Left Card: Check-In ---
        checkin_card = ttk.Frame(self.patient_tab, style="Card.TFrame", padding=16)
        checkin_card.grid(row=0, column=0, sticky="nsew", padx=(0, 8))

        ttk.Label(checkin_card, text="New Patient Check-In", style="CardTitle.TLabel").pack(
            anchor="w", pady=(0, 10)
        )

        form = ttk.Frame(checkin_card, style="Card.TFrame", borderwidth=0)
        form.pack(fill="x")
        form.columnconfigure(1, weight=1)

        ttk.Label(form, text="Full Name:", style="CardText.TLabel").grid(
            row=0, column=0, sticky="w", pady=4, padx=(0, 8)
        )
        self.checkin_name_var = tk.StringVar()
        ttk.Entry(form, textvariable=self.checkin_name_var, font=("Segoe UI", 10)).grid(
            row=0, column=1, sticky="ew", pady=4
        )

        ttk.Label(form, text="Age:", style="CardText.TLabel").grid(
            row=1, column=0, sticky="w", pady=4, padx=(0, 8)
        )
        self.checkin_age_var = tk.StringVar()
        ttk.Entry(form, textvariable=self.checkin_age_var, width=10, font=("Segoe UI", 10)).grid(
            row=1, column=1, sticky="w", pady=4
        )

        ttk.Label(
            checkin_card,
            text="What brings you in today? (Severity is assigned automatically)",
            style="CardText.TLabel",
        ).pack(anchor="w", pady=(12, 6))

        sym_frame = tk.Frame(checkin_card, bg="#FFFFFF")
        sym_frame.pack(fill="x")
        self.symptom_var = tk.IntVar(value=self.symptoms[0]["code"] if self.symptoms else 1)

        for sym in self.symptoms:
            rb = tk.Radiobutton(
                sym_frame,
                text=f"{sym['code']}. {sym['label']}",
                variable=self.symptom_var,
                value=sym["code"],
                bg="#FFFFFF",
                fg="#1E293B",
                activebackground="#FFFFFF",
                font=("Segoe UI", 9),
                anchor="w",
            )
            rb.pack(fill="x", pady=1)

        ttk.Button(
            checkin_card,
            text="Complete Check-In",
            style="Primary.TButton",
            command=self._handle_checkin,
        ).pack(anchor="w", pady=(12, 10))

        self.slip_frame = tk.LabelFrame(
            checkin_card,
            text=" Check-In Confirmation Slip ",
            bg="#F8FAFC",
            fg="#0F172A",
            font=("Segoe UI", 9, "bold"),
            padx=10,
            pady=8,
        )
        self.slip_frame.pack(fill="both", expand=True)
        self.slip_var = tk.StringVar(
            value="Fill in your details above and click Complete Check-In to receive your Registration ID."
        )
        tk.Label(
            self.slip_frame,
            textvariable=self.slip_var,
            bg="#F8FAFC",
            fg="#334155",
            justify="left",
            anchor="nw",
            font=("Consolas", 9),
        ).pack(fill="both", expand=True)

        # --- Right Card: Personal Lookup & Dropdown Menu ---
        lookup_card = ttk.Frame(self.patient_tab, style="Card.TFrame", padding=16)
        lookup_card.grid(row=0, column=1, sticky="nsew", padx=(8, 0))

        ttk.Label(
            lookup_card,
            text="My Status, Prescription & Next Visit",
            style="CardTitle.TLabel",
        ).pack(anchor="w", pady=(0, 8))

        search_row = ttk.Frame(lookup_card, style="Card.TFrame", borderwidth=0)
        search_row.pack(fill="x", pady=(0, 10))
        ttk.Label(search_row, text="Registration ID:", style="CardText.TLabel").pack(
            side="left", padx=(0, 8)
        )
        self.lookup_id_var = tk.StringVar()
        id_entry = ttk.Entry(
            search_row, textvariable=self.lookup_id_var, width=14, font=("Segoe UI", 10)
        )
        id_entry.pack(side="left", padx=(0, 8))
        id_entry.bind("<Return>", lambda _e: self._handle_patient_lookup())
        ttk.Button(
            search_row,
            text="View My Record",
            style="Primary.TButton",
            command=self._handle_patient_lookup,
        ).pack(side="left")

        self.portal_banner_var = tk.StringVar(
            value="Enter your Registration ID to view your personal dashboard."
        )
        tk.Label(
            lookup_card,
            textvariable=self.portal_banner_var,
            bg="#EFF6FF",
            fg="#1E3A8A",
            font=("Segoe UI", 10, "bold"),
            padx=10,
            pady=8,
            anchor="w",
            justify="left",
        ).pack(fill="x", pady=(0, 10))

        # Patient-specific dropdown selector (shown only when a patient is loaded)
        view_bar = ttk.Frame(lookup_card, style="Card.TFrame", borderwidth=0)
        view_bar.pack(fill="x", pady=(0, 8))
        ttk.Label(view_bar, text="Select View:", style="CardText.TLabel").pack(
            side="left", padx=(0, 8)
        )
        self.patient_view_var = tk.StringVar(value="Summary (Status, Rx & Next Visit)")
        self.patient_view_combo = ttk.Combobox(
            view_bar,
            textvariable=self.patient_view_var,
            state="readonly",
            width=36,
            values=[
                "Summary (Status, Rx & Next Visit)",
                "Current Status & Doctor Prescription",
                "Last Attended & Next Visit Date",
                "Full Visit & Prescription History",
            ],
        )
        self.patient_view_combo.pack(side="left", fill="x", expand=True)
        self.patient_view_combo.bind("<<ComboboxSelected>>", lambda _e: self._render_portal_view())

        self.portal_detail_text = tk.Text(
            lookup_card,
            wrap="word",
            font=("Segoe UI", 10),
            bg="#F8FAFC",
            fg="#0F172A",
            relief="solid",
            borderwidth=1,
            padx=12,
            pady=10,
            state="disabled",
        )
        self.portal_detail_text.pack(fill="both", expand=True)

    def _handle_checkin(self) -> None:
        name = self.checkin_name_var.get().strip()
        age_str = self.checkin_age_var.get().strip()
        sym_code = self.symptom_var.get()

        if not name:
            messagebox.showwarning("Missing Name", "Please enter the patient's full name.")
            return
        try:
            age = int(age_str)
            if age < 0 or age > 120:
                raise ValueError
        except ValueError:
            messagebox.showwarning("Invalid Age", "Please enter a valid age between 0 and 120.")
            return

        try:
            res = self.api.call("checkin", name, str(age), str(sym_code))
        except Exception as exc:
            messagebox.showerror("Check-In Failed", str(exc))
            return

        p = res["patient"]
        self.checkin_name_var.set("")
        self.checkin_age_var.set("")
        self.lookup_id_var.set(str(p["id"]))
        self.active_portal_patient = p
        self._render_portal_view()

        pos = p["queue_pos"]
        ahead = max(0, pos - 1)
        note = "\n(Welcome back — re-checked in using your existing Registration ID.)" if res.get("requeued") else ""
        self.slip_var.set(
            f"Registration ID : {p['id']}\n"
            f"Patient Name    : {p['name']} (Age {p['age']})\n"
            f"Condition       : {p['symptom']}\n"
            f"Priority Level  : {p['priority']}\n"
            f"Queue Position  : #{pos} ({ahead} patient(s) ahead){note}\n"
            f"\nKeep Registration ID {p['id']} to check your prescription and visit date."
        )
        self.refresh_admin_data()

    def _handle_patient_lookup(self) -> None:
        pid = self.lookup_id_var.get().strip()
        if not pid:
            messagebox.showwarning("Registration ID", "Please enter your Registration ID.")
            return
        try:
            res = self.api.call("status", pid)
        except Exception as exc:
            self.active_portal_patient = None
            self.portal_banner_var.set("No record found for that Registration ID.")
            self._set_text_widget(self.portal_detail_text, str(exc))
            return

        self.active_portal_patient = res["patient"]
        self._render_portal_view()

    def _render_portal_view(self) -> None:
        p = self.active_portal_patient
        if not p:
            self._set_text_widget(
                self.portal_detail_text,
                "Look up a Registration ID to see status, doctor prescriptions, last attended date, and next visit.",
            )
            return

        status_text = (
            "Attended / Under Care"
            if p["is_treated"]
            else f"Waiting in Queue (#{p['queue_pos']} | {max(0, p['queue_pos'] - 1)} ahead)"
        )
        last_att = p["last_attended"] or "Not attended yet"
        rx = p["prescription"] or "No prescription recorded yet"
        next_v = p["next_visit"] or "Not scheduled"

        self.portal_banner_var.set(
            f"Reg ID {p['id']}  |  {p['name']} (Age {p['age']})  |  {p['symptom']} [{p['priority']}]"
        )

        mode = self.patient_view_var.get()
        if mode == "Current Status & Doctor Prescription":
            content = (
                f"Current Status\n"
                f"  {status_text}\n\n"
                f"Doctor Prescription / Note\n"
                f"  {rx}\n"
            )
        elif mode == "Last Attended & Next Visit Date":
            content = (
                f"Last Attended\n"
                f"  {last_att}\n\n"
                f"Next Visit Date\n"
                f"  {next_v}\n\n"
                f"Doctor Prescription / Note\n"
                f"  {rx}\n"
            )
        elif mode == "Full Visit & Prescription History":
            logs = p.get("history", [])
            if not logs:
                content = "No history notes recorded yet."
            else:
                lines = ["Full Visit & Prescription History (Newest First)\n"]
                for idx, entry in enumerate(logs, start=1):
                    suffix = "  <-- Latest" if idx == 1 else ""
                    lines.append(f"  [{idx}] {entry}{suffix}")
                content = "\n".join(lines)
        else:
            content = (
                f"Status         : {status_text}\n"
                f"Condition      : {p['symptom']}\n"
                f"Severity       : {p['priority']}\n\n"
                f"Last Attended  : {last_att}\n"
                f"Doctor Rx/Note : {rx}\n"
                f"Next Visit     : {next_v}\n"
            )

        self._set_text_widget(self.portal_detail_text, content)

    # =========================================================================
    # ADMIN / STAFF PANEL
    # =========================================================================
    def _build_admin_panel(self) -> None:
        top_bar = ttk.Frame(self.admin_tab, padding=(0, 0, 0, 10))
        top_bar.pack(fill="x")

        ttk.Button(
            top_bar,
            text="Attend Next Patient",
            style="Primary.TButton",
            command=self._handle_attend_next,
        ).pack(side="left", padx=(0, 12))

        ttk.Label(top_bar, text="Search (ID or Name):", font=("Segoe UI", 10)).pack(
            side="left", padx=(0, 6)
        )
        self.search_var = tk.StringVar()
        self.search_var.trace_add("write", lambda *_a: self._populate_all_tree())
        ttk.Entry(top_bar, textvariable=self.search_var, width=24, font=("Segoe UI", 10)).pack(
            side="left", padx=(0, 6)
        )
        ttk.Button(
            top_bar, text="Clear", style="Action.TButton", command=lambda: self.search_var.set("")
        ).pack(side="left", padx=(0, 8))
        ttk.Button(
            top_bar, text="Refresh", style="Action.TButton", command=self.refresh_admin_data
        ).pack(side="right")

        main_split = ttk.Panedwindow(self.admin_tab, orient="horizontal")
        main_split.pack(fill="both", expand=True)

        # --- Left Pane: Queue & All Records ---
        left_pane = ttk.Frame(main_split, padding=(0, 0, 6, 0))
        main_split.add(left_pane, weight=3)

        self.admin_tables_nb = ttk.Notebook(left_pane)
        self.admin_tables_nb.pack(fill="both", expand=True)

        queue_frame = ttk.Frame(self.admin_tables_nb)
        all_frame = ttk.Frame(self.admin_tables_nb)
        self.admin_tables_nb.add(queue_frame, text="  Waiting Queue (Priority Order)  ")
        self.admin_tables_nb.add(all_frame, text="  All Patient Records  ")

        self.queue_tree = self._create_tree(
            queue_frame,
            columns=("pos", "id", "name", "age", "symptom", "priority"),
            headings=("Pos", "Reg ID", "Name", "Age", "Condition", "Severity"),
            widths=(45, 70, 145, 45, 220, 85),
        )
        self.all_tree = self._create_tree(
            all_frame,
            columns=("id", "name", "age", "symptom", "priority", "status"),
            headings=("Reg ID", "Name", "Age", "Condition", "Severity", "Status"),
            widths=(70, 145, 45, 210, 85, 85),
        )

        # --- Right Pane: Manage Selected Patient ---
        right_pane = ttk.Frame(main_split, style="Card.TFrame", padding=14)
        main_split.add(right_pane, weight=2)

        ttk.Label(right_pane, text="Manage Selected Patient", style="CardTitle.TLabel").pack(
            anchor="w", pady=(0, 8)
        )

        self.admin_detail_text = tk.Text(
            right_pane,
            height=10,
            wrap="word",
            font=("Segoe UI", 9),
            bg="#F8FAFC",
            fg="#0F172A",
            relief="solid",
            borderwidth=1,
            padx=10,
            pady=8,
            state="disabled",
        )
        self.admin_detail_text.pack(fill="x", pady=(0, 8))

        btn_grid = ttk.Frame(right_pane, style="Card.TFrame", borderwidth=0)
        btn_grid.pack(fill="x", pady=(0, 10))
        btn_grid.columnconfigure(0, weight=1)
        btn_grid.columnconfigure(1, weight=1)

        ttk.Button(
            btn_grid,
            text="Add / Update Prescription",
            style="Action.TButton",
            command=self._handle_add_rx,
        ).grid(row=0, column=0, sticky="ew", padx=(0, 4), pady=3)

        ttk.Button(
            btn_grid,
            text="Set Next Visit Date",
            style="Action.TButton",
            command=self._handle_set_next_date,
        ).grid(row=0, column=1, sticky="ew", padx=(4, 0), pady=3)

        ttk.Button(
            btn_grid,
            text="Mark as Attended",
            style="Action.TButton",
            command=self._handle_mark_attended,
        ).grid(row=1, column=0, sticky="ew", padx=(0, 4), pady=3)

        ttk.Button(
            btn_grid,
            text="Escalate Urgency",
            style="Action.TButton",
            command=self._handle_escalate,
        ).grid(row=1, column=1, sticky="ew", padx=(4, 0), pady=3)

        ttk.Button(
            btn_grid,
            text="Undo Last Note",
            style="Action.TButton",
            command=self._handle_undo_note,
        ).grid(row=2, column=0, sticky="ew", padx=(0, 4), pady=3)

        ttk.Button(
            btn_grid,
            text="Discharge Patient",
            style="Action.TButton",
            command=self._handle_discharge,
        ).grid(row=2, column=1, sticky="ew", padx=(4, 0), pady=3)

        ttk.Label(right_pane, text="Visit & Prescription History:", style="Muted.TLabel").pack(
            anchor="w", pady=(2, 4)
        )
        self.history_list = tk.Listbox(
            right_pane,
            font=("Segoe UI", 9),
            bg="#F8FAFC",
            fg="#1E293B",
            relief="solid",
            borderwidth=1,
        )
        self.history_list.pack(fill="both", expand=True)

    def _create_tree(
        self,
        parent: ttk.Frame,
        columns: tuple[str, ...],
        headings: tuple[str, ...],
        widths: tuple[int, ...],
    ) -> ttk.Treeview:
        scroll = ttk.Scrollbar(parent, orient="vertical")
        tree = ttk.Treeview(
            parent,
            columns=columns,
            show="headings",
            selectmode="browse",
            yscrollcommand=scroll.set,
        )
        scroll.config(command=tree.yview)
        scroll.pack(side="right", fill="y")
        tree.pack(side="left", fill="both", expand=True)

        for col, heading, width in zip(columns, headings, widths):
            tree.heading(col, text=heading)
            anchor = "center" if col in ("pos", "id", "age", "priority", "status") else "w"
            tree.column(col, width=width, anchor=anchor)

        for prio, (bg, fg) in PRIORITY_COLORS.items():
            tree.tag_configure(prio, background=bg, foreground=fg)

        tree.bind("<<TreeviewSelect>>", lambda _e, t=tree: self._on_tree_select(t))
        return tree

    def refresh_admin_data(self, select_id: int | None = None) -> None:
        try:
            self.waiting_queue = self.api.call("queue")["queue"]
            self.all_patients = self.api.call("all")["patients"]
        except Exception as exc:
            messagebox.showerror("Refresh Error", str(exc))
            return

        waiting_cnt = len(self.waiting_queue)
        total_cnt = len(self.all_patients)
        attended_cnt = total_cnt - waiting_cnt
        self.stats_var.set(
            f"Waiting: {waiting_cnt}  |  Attended: {attended_cnt}  |  Total: {total_cnt}"
        )

        self._populate_queue_tree()
        self._populate_all_tree()

        target_id = select_id or (self.selected_patient["id"] if self.selected_patient else None)
        found = next((p for p in self.all_patients if p["id"] == target_id), None)
        self.selected_patient = found
        self._render_admin_detail()

        if self.active_portal_patient:
            refreshed_portal = next(
                (p for p in self.all_patients if p["id"] == self.active_portal_patient["id"]),
                None,
            )
            self.active_portal_patient = refreshed_portal
            self._render_portal_view()

    def _populate_queue_tree(self) -> None:
        for item in self.queue_tree.get_children():
            self.queue_tree.delete(item)
        for idx, p in enumerate(self.waiting_queue, start=1):
            self.queue_tree.insert(
                "",
                "end",
                iid=str(p["id"]),
                values=(idx, p["id"], p["name"], p["age"], p["symptom"], p["priority"]),
                tags=(p["priority"],),
            )

    def _populate_all_tree(self) -> None:
        for item in self.all_tree.get_children():
            self.all_tree.delete(item)
        query = self.search_var.get().strip().lower()
        for p in self.all_patients:
            if query and query not in str(p["id"]) and query not in p["name"].lower():
                continue
            status = "Attended" if p["is_treated"] else "Waiting"
            self.all_tree.insert(
                "",
                "end",
                iid=str(p["id"]),
                values=(p["id"], p["name"], p["age"], p["symptom"], p["priority"], status),
                tags=(p["priority"],),
            )

    def _on_tree_select(self, tree: ttk.Treeview) -> None:
        sel = tree.selection()
        if not sel:
            return
        pid = int(sel[0])
        self.selected_patient = next((p for p in self.all_patients if p["id"] == pid), None)
        self._render_admin_detail()

    def _render_admin_detail(self) -> None:
        self.history_list.delete(0, "end")
        p = self.selected_patient
        if not p:
            self._set_text_widget(
                self.admin_detail_text,
                "Select a patient from the Waiting Queue or All Patient Records to manage.",
            )
            return

        status = (
            "Attended"
            if p["is_treated"]
            else f"Waiting (#{p['queue_pos']} in queue)"
        )
        detail = (
            f"Reg ID        : {p['id']}\n"
            f"Name          : {p['name']} (Age {p['age']})\n"
            f"Condition     : {p['symptom']}\n"
            f"Severity      : {p['priority']}   |   Status: {status}\n"
            f"Last Attended : {p['last_attended'] or 'Not attended yet'}\n"
            f"Prescription  : {p['prescription'] or 'None recorded'}\n"
            f"Next Visit    : {p['next_visit'] or 'Not scheduled'}"
        )
        self._set_text_widget(self.admin_detail_text, detail)

        for idx, note in enumerate(p.get("history", []), start=1):
            marker = "  [Latest]" if idx == 1 else ""
            self.history_list.insert("end", f"[{idx}] {note}{marker}")

    def _require_selected(self) -> dict | None:
        if not self.selected_patient:
            messagebox.showinfo("No Selection", "Please select a patient from the table first.")
            return None
        return self.selected_patient

    def _handle_attend_next(self) -> None:
        if not self.waiting_queue:
            messagebox.showinfo("Queue Empty", "There are no patients waiting in the queue.")
            return

        next_p = self.waiting_queue[0]
        dialog = tk.Toplevel(self.root)
        dialog.title("Attend Next Patient")
        dialog.geometry("460x300")
        dialog.transient(self.root)
        dialog.grab_set()
        dialog.configure(bg="#FFFFFF", padx=16, pady=14)

        tk.Label(
            dialog,
            text=f"Next Patient: {next_p['name']} (Reg ID: {next_p['id']}, Age {next_p['age']})",
            bg="#FFFFFF",
            fg="#0F172A",
            font=("Segoe UI", 11, "bold"),
        ).pack(anchor="w")
        tk.Label(
            dialog,
            text=f"Condition: {next_p['symptom']}  [{next_p['priority']}]",
            bg="#FFFFFF",
            fg="#475569",
            font=("Segoe UI", 9),
        ).pack(anchor="w", pady=(2, 12))

        tk.Label(dialog, text="Doctor Prescription / Note (optional):", bg="#FFFFFF").pack(
            anchor="w"
        )
        rx_var = tk.StringVar()
        ttk.Entry(dialog, textvariable=rx_var, font=("Segoe UI", 10)).pack(
            fill="x", pady=(3, 10)
        )

        tk.Label(dialog, text="Next Visit Date (e.g. 05-12-2026, optional):", bg="#FFFFFF").pack(
            anchor="w"
        )
        date_var = tk.StringVar()
        ttk.Entry(dialog, textvariable=date_var, font=("Segoe UI", 10)).pack(
            fill="x", pady=(3, 16)
        )

        def confirm() -> None:
            try:
                res = self.api.call("attend_next", rx_var.get().strip(), date_var.get().strip())
                dialog.destroy()
                attended = res["patient"]
                self.refresh_admin_data(select_id=attended["id"])
                messagebox.showinfo(
                    "Attended",
                    f"Patient {attended['name']} (ID {attended['id']}) marked as Attended.",
                )
            except Exception as exc:
                messagebox.showerror("Error", str(exc), parent=dialog)

        btns = tk.Frame(dialog, bg="#FFFFFF")
        btns.pack(fill="x")
        ttk.Button(btns, text="Confirm & Mark Attended", style="Primary.TButton", command=confirm).pack(
            side="left"
        )
        ttk.Button(btns, text="Cancel", style="Action.TButton", command=dialog.destroy).pack(
            side="right"
        )

    def _handle_add_rx(self) -> None:
        p = self._require_selected()
        if not p:
            return
        note = simpledialog.askstring(
            "Prescription / Note",
            f"Enter prescription or doctor note for {p['name']} (ID {p['id']}):",
            parent=self.root,
        )
        if not note or not note.strip():
            return
        try:
            res = self.api.call("add_rx", str(p["id"]), note.strip())
            self.refresh_admin_data(select_id=p["id"])
            if res.get("transitioned"):
                messagebox.showinfo(
                    "Updated",
                    "Prescription saved and patient automatically marked as Attended.",
                )
        except Exception as exc:
            messagebox.showerror("Error", str(exc))

    def _handle_set_next_date(self) -> None:
        p = self._require_selected()
        if not p:
            return
        next_date = simpledialog.askstring(
            "Next Visit Date",
            f"Enter next visit date for {p['name']} (e.g. 05-12-2026):",
            parent=self.root,
        )
        if not next_date or not next_date.strip():
            return
        try:
            res = self.api.call("set_next_date", str(p["id"]), next_date.strip())
            self.refresh_admin_data(select_id=p["id"])
            if res.get("transitioned"):
                messagebox.showinfo(
                    "Updated",
                    "Next visit date saved and patient automatically marked as Attended.",
                )
        except Exception as exc:
            messagebox.showerror("Error", str(exc))

    def _handle_mark_attended(self) -> None:
        p = self._require_selected()
        if not p:
            return
        try:
            self.api.call("mark_attended", str(p["id"]))
            self.refresh_admin_data(select_id=p["id"])
        except Exception as exc:
            messagebox.showinfo("Status", str(exc))

    def _handle_escalate(self) -> None:
        p = self._require_selected()
        if not p:
            return
        if p["is_treated"]:
            messagebox.showinfo("Already Attended", "Only waiting patients can be escalated.")
            return
        level = simpledialog.askinteger(
            "Escalate Urgency",
            f"Enter new urgency for {p['name']} (1 = CRITICAL, 2 = HIGH):",
            minvalue=1,
            maxvalue=2,
            parent=self.root,
        )
        if level is None:
            return
        try:
            self.api.call("escalate", str(p["id"]), str(level))
            self.refresh_admin_data(select_id=p["id"])
        except Exception as exc:
            messagebox.showerror("Error", str(exc))

    def _handle_undo_note(self) -> None:
        p = self._require_selected()
        if not p:
            return
        try:
            res = self.api.call("undo_note", str(p["id"]))
            self.refresh_admin_data(select_id=p["id"])
            messagebox.showinfo("Note Removed", f"Removed: {res['removed']}")
        except Exception as exc:
            messagebox.showerror("Undo Error", str(exc))

    def _handle_discharge(self) -> None:
        p = self._require_selected()
        if not p:
            return
        if not messagebox.askyesno(
            "Confirm Discharge",
            f"Discharge and remove {p['name']} (Reg ID: {p['id']}) from records?",
        ):
            return
        try:
            self.api.call("discharge", str(p["id"]))
            self.selected_patient = None
            self.refresh_admin_data()
        except Exception as exc:
            messagebox.showerror("Error", str(exc))

    @staticmethod
    def _set_text_widget(widget: tk.Text, content: str) -> None:
        widget.config(state="normal")
        widget.delete("1.0", "end")
        widget.insert("1.0", content)
        widget.config(state="disabled")


def main() -> None:
    root = tk.Tk()
    HospitalAppGUI(root)
    root.mainloop()


if __name__ == "__main__":
    main()
