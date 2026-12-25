from __future__ import annotations

import json
import os
import queue
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

from .altium import AltiumError, AltiumLauncher
from .easyeda import EasyEDAClient
from .grouping import KimiRunner, PROMPT_PRESETS, auto_group_variant
from .library import (
    DownloadManager,
    list_components,
    load_grouping,
    load_manifest,
    save_grouping,
    variant_from_manifest,
)
from .models import SearchResult
from .npnp import NPNPConverter
from .settings import AppSettings


class EasyAltiumApp(tk.Tk):
    def __init__(self) -> None:
        super().__init__()
        self.title("EasyAltiumLib — EasyEDA to Altium")
        self.geometry("1180x860")
        self.minsize(940, 700)
        self.settings_data = AppSettings.load()
        self.client = EasyEDAClient()
        self.manager = DownloadManager(self.settings_data)
        self.altium = AltiumLauncher(self.settings_data)
        self.results: dict[str, SearchResult] = {}
        self.components: dict[str, tuple[Path, dict]] = {}
        self.current_root: Path | None = None
        self.current_grouping: dict = {}
        self.current_lcsc = ""
        self.events: queue.Queue = queue.Queue()
        self.busy_jobs = 0
        self._build()
        self._refresh_components()
        self.after(100, self._process_events)

    def _build(self) -> None:
        self.columnconfigure(0, weight=1)
        self.rowconfigure(1, weight=1)
        heading = ttk.Frame(self, padding=(12, 10, 12, 4))
        heading.grid(row=0, column=0, sticky="ew")
        ttk.Label(heading, text="EasyAltiumLib", font=("Segoe UI", 18, "bold")).pack(side=tk.LEFT)
        ttk.Label(heading, text="EasyEDA source • native Altium libraries • multipart pin grouping").pack(side=tk.LEFT, padx=18)
        self.notebook = ttk.Notebook(self)
        self.notebook.grid(row=1, column=0, sticky="nsew", padx=12, pady=6)
        self.library_tab = ttk.Frame(self.notebook, padding=8)
        self.grouping_tab = ttk.Frame(self.notebook, padding=8)
        self.settings_tab = ttk.Frame(self.notebook, padding=12)
        self.notebook.add(self.library_tab, text="Library")
        self.notebook.add(self.grouping_tab, text="Pin grouping")
        self.notebook.add(self.settings_tab, text="Settings")
        self._build_library_tab()
        self._build_grouping_tab()
        self._build_settings_tab()
        status = ttk.Frame(self, padding=(12, 2, 12, 10))
        status.grid(row=2, column=0, sticky="nsew")
        status.columnconfigure(0, weight=1)
        self.status_var = tk.StringVar(value="Ready")
        ttk.Label(status, textvariable=self.status_var).grid(row=0, column=0, sticky="w")
        self.progress = ttk.Progressbar(status, mode="indeterminate", length=160)
        self.progress.grid(row=0, column=1, sticky="e")
        self.log = tk.Text(status, height=8, wrap=tk.WORD, state=tk.DISABLED, font=("Consolas", 9))
        self.log.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(5, 0))
        self.protocol("WM_DELETE_WINDOW", self.destroy)

    def _build_library_tab(self) -> None:
        tab = self.library_tab
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(1, weight=1)
        search = ttk.Frame(tab)
        search.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        search.columnconfigure(1, weight=1)
        ttk.Label(search, text="EasyEDA / LCSC search").grid(row=0, column=0, padx=(0, 8))
        self.search_var = tk.StringVar(value="TLV320AIC3254")
        entry = ttk.Entry(search, textvariable=self.search_var)
        entry.grid(row=0, column=1, sticky="ew")
        entry.bind("<Return>", lambda _: self._search())
        self.search_button = ttk.Button(search, text="Search", command=self._search)
        self.search_button.grid(row=0, column=2, padx=6)
        ttk.Button(search, text="Download selected", command=self._download_selected).grid(row=0, column=3)
        columns = ("mpn", "lcsc", "footprint", "manufacturer", "model")
        self.results_tree = ttk.Treeview(tab, columns=columns, show="headings", selectmode="extended")
        headings = {
            "mpn": "Manufacturer part",
            "lcsc": "LCSC ID",
            "footprint": "EasyEDA footprint",
            "manufacturer": "Manufacturer",
            "model": "3D",
        }
        widths = {"mpn": 220, "lcsc": 90, "footprint": 310, "manufacturer": 180, "model": 55}
        for column in columns:
            self.results_tree.heading(column, text=headings[column])
            self.results_tree.column(column, width=widths[column], anchor=tk.W)
        self.results_tree.grid(row=1, column=0, sticky="nsew")
        scroll = ttk.Scrollbar(tab, orient=tk.VERTICAL, command=self.results_tree.yview)
        scroll.grid(row=1, column=1, sticky="ns")
        self.results_tree.configure(yscrollcommand=scroll.set)
        self.results_tree.bind("<<TreeviewSelect>>", lambda _: self._show_selected_result())
        actions = ttk.Frame(tab)
        actions.grid(row=2, column=0, sticky="ew", pady=8)
        ttk.Button(actions, text="Open component folder", command=self._open_selected_folder).pack(side=tk.LEFT)
        ttk.Button(actions, text="Place in active Altium schematic", command=self._place_selected).pack(side=tk.LEFT, padx=6)
        self.place_shared_var = tk.BooleanVar(value=False)
        ttk.Checkbutton(actions, text="Use shared library", variable=self.place_shared_var).pack(side=tk.LEFT)
        ttk.Label(actions, text="Original files remain unchanged; grouped symbols are written separately.").pack(side=tk.RIGHT)
        self.detail = tk.Text(tab, height=7, wrap=tk.WORD, state=tk.DISABLED)
        self.detail.grid(row=3, column=0, sticky="ew")

    def _build_grouping_tab(self) -> None:
        tab = self.grouping_tab
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(4, weight=1)
        selectors = ttk.Frame(tab)
        selectors.grid(row=0, column=0, sticky="ew")
        selectors.columnconfigure(1, weight=1)
        selectors.columnconfigure(3, weight=1)
        ttk.Label(selectors, text="Component").grid(row=0, column=0, padx=(0, 5))
        self.component_var = tk.StringVar()
        self.component_combo = ttk.Combobox(selectors, textvariable=self.component_var, state="readonly")
        self.component_combo.grid(row=0, column=1, sticky="ew", padx=(0, 12))
        self.component_combo.bind("<<ComboboxSelected>>", lambda _: self._component_selected())
        ttk.Label(selectors, text="Variant").grid(row=0, column=2, padx=(0, 5))
        self.variant_var = tk.StringVar()
        self.variant_combo = ttk.Combobox(selectors, textvariable=self.variant_var, state="readonly")
        self.variant_combo.grid(row=0, column=3, sticky="ew", padx=(0, 5))
        self.variant_combo.bind("<<ComboboxSelected>>", lambda _: self._variant_selected())
        ttk.Button(selectors, text="Refresh", command=self._refresh_components).grid(row=0, column=4)
        self.layout_var = tk.StringVar()
        ttk.Label(selectors, textvariable=self.layout_var, foreground="#4a5a6a").grid(row=0, column=5, padx=(12, 0))
        prompt_row = ttk.Frame(tab)
        prompt_row.grid(row=1, column=0, sticky="ew", pady=(10, 4))
        ttk.Label(prompt_row, text="Prompt preset").pack(side=tk.LEFT)
        self.preset_var = tk.StringVar(value="Functional groups")
        preset = ttk.Combobox(prompt_row, textvariable=self.preset_var, state="readonly", values=list(PROMPT_PRESETS), width=24)
        preset.pack(side=tk.LEFT, padx=8)
        preset.bind("<<ComboboxSelected>>", lambda _: self._preset_selected())
        ttk.Button(prompt_row, text="Open pins.md", command=self._open_pins_md).pack(side=tk.RIGHT)
        self.prompt_text = tk.Text(tab, height=4, wrap=tk.WORD)
        self.prompt_text.grid(row=2, column=0, sticky="ew")
        self.prompt_text.insert("1.0", PROMPT_PRESETS["Functional groups"])
        grouping_actions = ttk.Frame(tab)
        grouping_actions.grid(row=3, column=0, sticky="ew", pady=6)
        ttk.Button(grouping_actions, text="Apply offline groups", command=self._apply_offline).pack(side=tk.LEFT)
        ttk.Button(grouping_actions, text="Run Kimi Code", command=self._run_kimi).pack(side=tk.LEFT, padx=5)
        ttk.Button(grouping_actions, text="Validate && save", command=self._save_current_grouping).pack(side=tk.LEFT)
        ttk.Button(grouping_actions, text="Build grouped SchLib", command=lambda: self._build_grouped(False)).pack(side=tk.LEFT, padx=5)
        ttk.Button(grouping_actions, text="Build + sync shared", command=lambda: self._build_grouped(True)).pack(side=tk.LEFT)
        editor_frame = ttk.Frame(tab)
        editor_frame.grid(row=4, column=0, sticky="nsew")
        editor_frame.columnconfigure(0, weight=1)
        editor_frame.rowconfigure(0, weight=1)
        self.group_json = tk.Text(editor_frame, wrap=tk.NONE, font=("Consolas", 10), undo=True)
        self.group_json.grid(row=0, column=0, sticky="nsew")
        json_scroll = ttk.Scrollbar(editor_frame, orient=tk.VERTICAL, command=self.group_json.yview)
        json_scroll.grid(row=0, column=1, sticky="ns")
        self.group_json.configure(yscrollcommand=json_scroll.set)

    def _build_settings_tab(self) -> None:
        tab = self.settings_tab
        tab.columnconfigure(1, weight=1)
        data = self.settings_data
        self.setting_vars = {
            "download_dir": tk.StringVar(value=data.download_dir),
            "altium_exe": tk.StringVar(value=data.altium_exe),
            "symbol_template_lib": tk.StringVar(value=data.symbol_template_lib),
            "shared_schlib": tk.StringVar(value=data.shared_schlib),
            "shared_pcblib": tk.StringVar(value=data.shared_pcblib),
            "kimi_command": tk.StringVar(value=data.kimi_command),
            "include_shared": tk.BooleanVar(value=data.include_shared),
            "download_3d": tk.BooleanVar(value=data.download_3d),
            "keep_model_logo": tk.BooleanVar(value=data.keep_model_logo),
            "auto_group": tk.BooleanVar(value=data.auto_group),
            "auto_launch_regroup": tk.BooleanVar(value=data.auto_launch_regroup),
            "grouping_provider": tk.StringVar(value=data.grouping_provider),
        }
        row = 0
        row = self._path_setting(row, "Downloaded components", "download_dir", directory=True)
        row = self._path_setting(row, "Altium X2.EXE", "altium_exe", filetypes=[("Altium Designer", "X2.EXE"), ("Executable", "*.exe")])
        row = self._path_setting(row, "Symbol template SchLib", "symbol_template_lib", filetypes=[("Schematic library", "*.SchLib")])
        row = self._path_setting(row, "Shared SchLib", "shared_schlib", shared="sch")
        row = self._path_setting(row, "Shared PcbLib", "shared_pcblib", shared="pcb")
        ttk.Label(tab, text="Kimi Code command").grid(row=row, column=0, sticky="w", pady=5)
        ttk.Entry(tab, textvariable=self.setting_vars["kimi_command"]).grid(row=row, column=1, sticky="ew", pady=5)
        ttk.Label(tab, text="For example: kimi, or kimi -m <model>").grid(row=row, column=2, sticky="w", padx=6)
        row += 1
        options = ttk.LabelFrame(tab, text="Download and grouping options", padding=8)
        options.grid(row=row, column=0, columnspan=3, sticky="ew", pady=12)
        ttk.Checkbutton(options, text="Include new parts in the shared SchLib/PcbLib pair", variable=self.setting_vars["include_shared"]).grid(row=0, column=0, sticky="w")
        ttk.Checkbutton(options, text="Download STEP models in addition to embedding them in PcbLib", variable=self.setting_vars["download_3d"]).grid(row=1, column=0, sticky="w")
        ttk.Checkbutton(options, text="Keep EasyEDA logo and attribution on 3D models", variable=self.setting_vars["keep_model_logo"]).grid(row=2, column=0, sticky="w")
        ttk.Checkbutton(options, text="Generate functional groups automatically after download", variable=self.setting_vars["auto_group"]).grid(row=3, column=0, sticky="w")
        provider = ttk.Frame(options)
        provider.grid(row=4, column=0, sticky="w", pady=4)
        ttk.Label(provider, text="Automatic grouping provider").pack(side=tk.LEFT)
        ttk.Combobox(provider, textvariable=self.setting_vars["grouping_provider"], state="readonly", values=("offline", "kimi"), width=12).pack(side=tk.LEFT, padx=8)
        ttk.Checkbutton(options, text="Launch Altium regrouping automatically after grouping", variable=self.setting_vars["auto_launch_regroup"]).grid(row=5, column=0, sticky="w")
        row += 1
        buttons = ttk.Frame(tab)
        buttons.grid(row=row, column=0, columnspan=3, sticky="ew")
        ttk.Button(buttons, text="Save settings", command=self._save_settings).pack(side=tk.LEFT)
        ttk.Button(buttons, text="Test npnp converter", command=self._test_converter).pack(side=tk.LEFT, padx=6)
        ttk.Button(buttons, text="Open download folder", command=lambda: self._open_path(Path(self.setting_vars["download_dir"].get()))).pack(side=tk.LEFT)
        notice = (
            "Source attribution: JLCEDA/EasyEDA Official Library (https://lceda.cn/, https://easyeda.com).\n"
            "Conversion: npnp by Ref42 (https://github.com/ref42/npnp). npnp is licensed for non-commercial use; "
            "commercial use requires written permission from Ref42. Verify symbols, pin mapping, footprints, and 3D models before manufacturing."
        )
        ttk.Label(tab, text=notice, wraplength=900, foreground="#7a4d00").grid(row=row + 1, column=0, columnspan=3, sticky="w", pady=20)

    def _path_setting(self, row: int, label: str, key: str, directory: bool = False, filetypes=None, shared: str = "") -> int:
        ttk.Label(self.settings_tab, text=label).grid(row=row, column=0, sticky="w", pady=5)
        ttk.Entry(self.settings_tab, textvariable=self.setting_vars[key]).grid(row=row, column=1, sticky="ew", pady=5)
        command = lambda: self._browse_setting(key, directory, filetypes, shared)
        ttk.Button(self.settings_tab, text="Browse", command=command).grid(row=row, column=2, padx=6)
        return row + 1

    def _browse_setting(self, key: str, directory: bool, filetypes, shared: str) -> None:
        if directory:
            value = filedialog.askdirectory(initialdir=self.setting_vars[key].get())
        else:
            value = filedialog.asksaveasfilename(initialfile=Path(self.setting_vars[key].get()).name, filetypes=filetypes or [("Altium library", "*.SchLib *.PcbLib"), ("All files", "*.*")])
        if not value:
            return
        self.setting_vars[key].set(value)
        if shared:
            path = Path(value)
            other = "shared_pcblib" if shared == "sch" else "shared_schlib"
            suffix = ".PcbLib" if shared == "sch" else ".SchLib"
            self.setting_vars[other].set(str(path.with_suffix(suffix)))

    def _save_settings(self) -> None:
        for key, variable in self.setting_vars.items():
            setattr(self.settings_data, key, variable.get())
        if self.settings_data.include_shared and not self.settings_data.shared_pair_is_valid():
            messagebox.showerror("Invalid shared pair", "Shared SchLib and PcbLib must be in the same folder and have the same base name.")
            return False
        self.settings_data.save()
        self._refresh_components()
        self._write_log(f"Settings saved to {AppSettings.path()}")
        return True

    def _test_converter(self) -> None:
        self._run_async(lambda: NPNPConverter().version(), lambda result: self._write_log(f"npnp converter: {result}"))

    def _search(self) -> None:
        keyword = self.search_var.get().strip()
        if not keyword:
            return
        def work():
            return self.client.search(keyword)
        self._run_async(work, self._show_results, f"Searching EasyEDA for {keyword}")

    def _show_results(self, results: list[SearchResult]) -> None:
        self.results_tree.delete(*self.results_tree.get_children())
        self.results = {result.lcsc_id or str(index): result for index, result in enumerate(results)}
        for key, result in self.results.items():
            self.results_tree.insert("", tk.END, iid=key, values=(result.mpn, result.lcsc_id, result.footprint, result.manufacturer, "Yes" if result.has_3d else "No"))
        self._write_log(f"EasyEDA returned {len(results)} component(s)")

    def _selected_results(self) -> list[SearchResult]:
        return [self.results[key] for key in self.results_tree.selection() if key in self.results]

    def _show_selected_result(self) -> None:
        selected = self._selected_results()
        if not selected:
            return
        item = selected[0]
        root = self.manager.component_root(item)
        text = (
            f"{item.mpn} ({item.lcsc_id})\n{item.description}\n"
            f"Footprint: {item.footprint}\nDatasheet: {item.datasheet_url or 'Resolve during download'}\n"
            f"Destination: {root}"
        )
        self._set_text(self.detail, text)

    def _download_selected(self) -> None:
        items = self._selected_results()
        if not items:
            messagebox.showinfo("Select components", "Select one or more EasyEDA search results first.")
            return
        def work():
            roots = []
            for item in items:
                roots.append(str(self.manager.download(item, self._thread_log)))
            return roots
        def done(roots):
            self._refresh_components()
            self._write_log("Downloaded: " + ", ".join(roots))
        self._run_async(work, done, f"Downloading {len(items)} component(s)")

    def _open_selected_folder(self) -> None:
        selected = self._selected_results()
        if selected:
            self._open_path(self.manager.component_root(selected[0]))
        elif self.current_root:
            self._open_path(self.current_root)

    def _place_selected(self) -> None:
        selected = self._selected_results()
        if not selected:
            messagebox.showinfo("Select a component", "Select a downloaded search result first.")
            return
        item = selected[0]
        root = self.manager.component_root(item)
        if not (root / "manifest.json").is_file():
            messagebox.showinfo("Not downloaded", "Download this component before placing it.")
            return
        self._run_async(
            lambda: self.altium.place(root, item.lcsc_id, self.place_shared_var.get()),
            lambda _: self._write_log(f"{item.lcsc_id}: placed in the active schematic"),
            "Launching Altium placement",
        )

    def _refresh_components(self) -> None:
        selected = self.component_var.get()
        self.components = {name: (root, manifest) for name, root, manifest in list_components(self.settings_data.download_dir)}
        values = list(self.components)
        self.component_combo.configure(values=values)
        if selected in self.components:
            self.component_var.set(selected)
        elif values:
            self.component_var.set(values[0])
        else:
            self.component_var.set("")
        self._component_selected()

    def _component_selected(self) -> None:
        name = self.component_var.get()
        if name not in self.components:
            self.current_root = None
            self.variant_combo.configure(values=[])
            self.variant_var.set("")
            self.group_json.delete("1.0", tk.END)
            return
        self.current_root, manifest = self.components[name]
        variants = [f"{item['mpn']} ({item['lcsc_id']})" for item in manifest["variants"]]
        self.variant_combo.configure(values=variants)
        current = next((label for label in variants if self.current_lcsc and self.current_lcsc in label), variants[0] if variants else "")
        self.variant_var.set(current)
        self._variant_selected()

    def _variant_selected(self) -> None:
        if not self.current_root:
            return
        try:
            self.current_grouping = load_grouping(self.current_root)
            label = self.variant_var.get()
            variant = next(item for item in self.current_grouping["variants"] if f"{item['mpn']} ({item['lcsc_id']})" == label)
            self.current_lcsc = variant["lcsc_id"]
            self.layout_var.set(f"{variant.get('component_type') or 'auto'} • {variant.get('layout', 'multipart')}")
            self._set_text(self.group_json, json.dumps(variant, indent=2, ensure_ascii=False))
        except (OSError, ValueError, StopIteration) as error:
            self._write_log(f"Grouping load error: {error}")

    def _preset_selected(self) -> None:
        prompt = PROMPT_PRESETS.get(self.preset_var.get(), "")
        if prompt:
            self._set_text(self.prompt_text, prompt)

    def _save_current_grouping(self, show_success: bool = False) -> bool:
        if not self.current_root or not self.current_lcsc:
            return False
        try:
            edited = json.loads(self.group_json.get("1.0", tk.END))
            if edited.get("lcsc_id") != self.current_lcsc:
                raise ValueError("Do not change the selected variant's LCSC ID")
            for index, variant in enumerate(self.current_grouping["variants"]):
                if variant["lcsc_id"] == self.current_lcsc:
                    self.current_grouping["variants"][index] = edited
                    break
            save_grouping(self.current_root, self.current_grouping)
            self.current_grouping = load_grouping(self.current_root)
            self.components[self.component_var.get()] = (self.current_root, load_manifest(self.current_root))
            if show_success:
                self._write_log(f"Grouping saved: {self.current_root / 'pins.md'}")
            return True
        except (ValueError, OSError, json.JSONDecodeError) as error:
            messagebox.showerror("Invalid grouping", str(error))
            return False

    def _apply_offline(self) -> None:
        try:
            edited = json.loads(self.group_json.get("1.0", tk.END))
            edited = auto_group_variant(edited)
            self.layout_var.set(f"{edited.get('component_type') or 'auto'} • {edited.get('layout', 'multipart')}")
            self._set_text(self.group_json, json.dumps(edited, indent=2, ensure_ascii=False))
            self._save_current_grouping(True)
        except (ValueError, json.JSONDecodeError) as error:
            messagebox.showerror("Invalid grouping", str(error))

    def _run_kimi(self) -> None:
        if not self.current_root or not self._save_current_grouping():
            return
        root = self.current_root
        prompt = self.prompt_text.get("1.0", tk.END).strip()
        if not prompt:
            messagebox.showinfo("Prompt required", "Enter a grouping prompt or select a preset.")
            return
        def done(_):
            self.current_grouping = load_grouping(root)
            self._variant_selected()
            self._write_log("Kimi Code grouping completed and validated")
        self._run_async(lambda: KimiRunner(self.settings_data.kimi_command).group(root, prompt), done, "Running Kimi Code")

    def _build_grouped(self, sync_shared: bool) -> None:
        if not self.current_root:
            return
        root = self.current_root
        lcsc_id = self.current_lcsc
        if not self._save_current_grouping():
            return
        if sync_shared and not self._save_settings():
            return
        def done(paths):
            self._write_log("Altium libraries updated: " + ", ".join(str(path) for path in paths))
        self._run_async(lambda: self.altium.regroup(root, lcsc_id, sync_shared), done, "Building multipart component in Altium")

    def _open_pins_md(self) -> None:
        if self.current_root:
            self._open_path(self.current_root / "pins.md")

    def _open_path(self, path: Path) -> None:
        try:
            path.mkdir(parents=True, exist_ok=True) if path.suffix == "" else path.parent.mkdir(parents=True, exist_ok=True)
            os.startfile(path)
        except OSError as error:
            messagebox.showerror("Open path", str(error))

    def _run_async(self, work, done=None, message: str = "Working") -> None:
        self._set_busy(True, message)
        def runner():
            try:
                result = work()
                self.events.put(("done", done, result, message))
            except Exception as error:
                self.events.put(("error", None, error, message))
        threading.Thread(target=runner, daemon=True).start()

    def _process_events(self) -> None:
        try:
            while True:
                kind, callback, payload, message = self.events.get_nowait()
                if kind == "log":
                    self._write_log(str(payload))
                    continue
                self._set_busy(False, "Ready")
                if kind == "error":
                    self._write_log(f"{message} failed: {payload}")
                    messagebox.showerror(message, str(payload))
                else:
                    if callback:
                        try:
                            callback(payload)
                        except Exception as error:
                            self._write_log(f"Interface update failed: {error}")
                    self.status_var.set("Ready")
        except queue.Empty:
            pass
        self.after(100, self._process_events)

    def _set_busy(self, active: bool, message: str) -> None:
        self.busy_jobs = max(0, self.busy_jobs + (1 if active else -1))
        self.status_var.set(message)
        if self.busy_jobs:
            self.progress.start(12)
        else:
            self.progress.stop()

    def _thread_log(self, message: str) -> None:
        self.events.put(("log", None, message, "Working"))

    def _write_log(self, message: str) -> None:
        self.log.configure(state=tk.NORMAL)
        self.log.insert(tk.END, message.rstrip() + "\n")
        self.log.see(tk.END)
        self.log.configure(state=tk.DISABLED)
        self.status_var.set(message.splitlines()[0][:180])

    @staticmethod
    def _set_text(widget: tk.Text, value: str) -> None:
        previous_state = widget.cget("state")
        widget.configure(state=tk.NORMAL)
        widget.delete("1.0", tk.END)
        widget.insert("1.0", value)
        widget.configure(state=previous_state)


def main() -> None:
    app = EasyAltiumApp()
    app.mainloop()
