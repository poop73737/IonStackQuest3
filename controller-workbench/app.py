import os
import re
import sys
import zipfile
import threading
import traceback
from pathlib import Path
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

APP_NAME = "Controller Workbench"
KEYWORDS = ("controller", "touchplus", "touch_plus", "touchpro", "touch_pro",
            "render_model", "rendermodel", "mesh", "model", "texture",
            "meshshellcontroller", "batteryindicator", "hand", "input")
MODEL_EXTS = (".glb", ".gltf", ".fbx", ".obj", ".mesh", ".ktx", ".ktx2", ".png", ".jpg", ".dds")
ZSTD_MAGIC = b"\x28\xb5\x2f\xfd"
PRINTABLE = re.compile(rb"[ -~]{5,}")

def safe_name(value):
    return re.sub(r"[^A-Za-z0-9._-]+", "_", value).strip("._")[:100] or "asset"

def printable_strings(data):
    out = []
    for raw in PRINTABLE.findall(data):
        try:
            text = raw.decode("utf-8", "replace").strip()
        except Exception:
            continue
        if text and text not in out:
            out.append(text)
    return out

class Workbench(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Controller Workbench")
        self.geometry("1120x720")
        self.minsize(850, 560)
        self.archive_path = None
        self.archive = None
        self.entries = []
        self.current_data = None
        self.current_name = None
        self.output_dir = Path.home() / "Downloads" / "ControllerWorkbench"
        self.output_dir.mkdir(parents=True, exist_ok=True)
        self._build_ui()

    def _build_ui(self):
        top = ttk.Frame(self, padding=12)
        top.pack(fill="x")
        ttk.Label(top, text="CONTROLLER WORKBENCH", font=("Segoe UI", 17, "bold")).pack(side="left")
        ttk.Label(top, text="Windows desktop • Offline asset inspection", foreground="#666").pack(side="left", padx=16)
        actions = ttk.Frame(self, padding=(12, 0, 12, 8))
        actions.pack(fill="x")
        ttk.Button(actions, text="Open VrShell APK", command=self.open_apk).pack(side="left")
        ttk.Button(actions, text="Open standalone asset / OBB", command=self.open_standalone).pack(side="left", padx=6)
        ttk.Button(actions, text="Open output folder", command=self.open_output).pack(side="left", padx=6)
        self.path_label = ttk.Label(self, text="No file loaded", padding=(12, 0, 12, 8))
        self.path_label.pack(fill="x")
        main = ttk.Panedwindow(self, orient="horizontal")
        main.pack(fill="both", expand=True, padx=12, pady=4)
        left = ttk.Frame(main, padding=6)
        right = ttk.Frame(main, padding=8)
        main.add(left, weight=3)
        main.add(right, weight=2)
        filter_row = ttk.Frame(left)
        filter_row.pack(fill="x", pady=(0, 6))
        ttk.Label(filter_row, text="Filter:").pack(side="left")
        self.filter_var = tk.StringVar()
        self.filter_var.trace_add("write", lambda *_: self.refresh_list())
        ttk.Entry(filter_row, textvariable=self.filter_var).pack(side="left", fill="x", expand=True, padx=6)
        cols = ("name", "size", "kind")
        self.tree = ttk.Treeview(left, columns=cols, show="headings", selectmode="browse")
        self.tree.heading("name", text="Asset path")
        self.tree.heading("size", text="Size")
        self.tree.heading("kind", text="Type")
        self.tree.column("name", width=440)
        self.tree.column("size", width=90, anchor="e")
        self.tree.column("kind", width=90)
        scroll = ttk.Scrollbar(left, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        self.tree.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")
        self.tree.bind("<<TreeviewSelect>>", self.select_entry)
        ttk.Label(right, text="Selected asset", font=("Segoe UI", 12, "bold")).pack(anchor="w")
        self.selected_label = ttk.Label(right, text="Select an asset from the list", wraplength=390)
        self.selected_label.pack(anchor="w", fill="x", pady=(4, 10))
        buttons = ttk.Frame(right)
        buttons.pack(fill="x", pady=(0, 8))
        ttk.Button(buttons, text="Extract selected", command=self.extract_selected).pack(fill="x", pady=2)
        ttk.Button(buttons, text="Scan strings", command=self.scan_selected).pack(fill="x", pady=2)
        ttk.Button(buttons, text="Decode Zstandard frames", command=self.decode_selected).pack(fill="x", pady=2)
        ttk.Button(buttons, text="Extract all controller candidates", command=self.extract_candidates).pack(fill="x", pady=2)
        ttk.Label(right, text="Inspection output", font=("Segoe UI", 12, "bold")).pack(anchor="w", pady=(10, 4))
        self.log = tk.Text(right, height=20, wrap="word", font=("Consolas", 9))
        self.log.pack(fill="both", expand=True)
        self.log.insert("end", "Ready. Open VrShell.apk or a standalone OBB/asset file.\n\n"
                               "This is a laptop-only tool. It does not connect to the Quest, "
                               "start OpenXR, or modify headset files.\n")
        self.log.configure(state="disabled")
        bottom = ttk.Label(self, text="Output: " + str(self.output_dir), padding=8, foreground="#555")
        bottom.pack(fill="x")

    def log_text(self, text):
        self.log.configure(state="normal")
        self.log.insert("end", str(text) + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def open_output(self):
        os.startfile(str(self.output_dir))

    def open_apk(self):
        path = filedialog.askopenfilename(title="Select VrShell.apk", filetypes=[("Android package", "*.apk"), ("All files", "*.*")])
        if not path:
            return
        try:
            if self.archive:
                self.archive.close()
            self.archive_path = Path(path)
            self.archive = zipfile.ZipFile(path, "r")
            self.entries = [(x.filename, x.file_size) for x in self.archive.infolist() if not x.is_dir()]
            self.path_label.configure(text=str(self.archive_path))
            self.refresh_list()
            self.log_text(f"Loaded APK: {self.archive_path.name} ({len(self.entries)} files)")
            self.log_text("Select assets to inspect. Search terms include controller, mesh, model, texture and render_model.")
        except Exception as e:
            messagebox.showerror(APP_NAME, f"Could not open APK:\n{e}")

    def open_standalone(self):
        path = filedialog.askopenfilename(title="Select OBB or asset", filetypes=[("All files", "*.*")])
        if not path:
            return
        try:
            data = Path(path).read_bytes()
            self.archive_path = Path(path)
            self.current_data = data
            self.current_name = Path(path).name
            self.archive = None
            self.entries = [(self.current_name, len(data))]
            self.path_label.configure(text=str(self.archive_path))
            self.refresh_list()
            self.tree.selection_set("0")
            self.selected_label.configure(text=f"{self.current_name} • {len(data):,} bytes")
            self.log_text(f"Loaded standalone file: {self.current_name} ({len(data):,} bytes)")
        except Exception as e:
            messagebox.showerror(APP_NAME, f"Could not open file:\n{e}")

    def refresh_list(self):
        for item in self.tree.get_children():
            self.tree.delete(item)
        query = self.filter_var.get().lower().strip()
        for idx, (name, size) in enumerate(self.entries):
            if query and query not in name.lower():
                continue
            ext = Path(name).suffix.lower() or "data"
            self.tree.insert("", "end", iid=str(idx), values=(name, f"{size:,}", ext))

    def selected_index(self):
        selection = self.tree.selection()
        if not selection:
            return None
        try:
            return int(selection[0])
        except ValueError:
            return None

    def get_data(self, index):
        name, _ = self.entries[index]
        if self.archive:
            return name, self.archive.read(name)
        return name, self.current_data

    def select_entry(self, _event=None):
        index = self.selected_index()
        if index is None:
            return
        name, size = self.entries[index]
        self.selected_label.configure(text=f"{name}\n{size:,} bytes")
        self.current_name = name
        if not self.archive:
            return
        try:
            self.current_data = self.archive.read(name)
        except Exception as e:
            self.log_text(f"Read error: {e}")

    def extract_selected(self):
        index = self.selected_index()
        if index is None:
            messagebox.showinfo(APP_NAME, "Select an asset first.")
            return
        try:
            name, data = self.get_data(index)
            target = self.output_dir / safe_name(name.replace("/", "__"))
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            self.log_text(f"Extracted: {target} ({len(data):,} bytes)")
        except Exception as e:
            messagebox.showerror(APP_NAME, str(e))

    def scan_selected(self):
        index = self.selected_index()
        if index is None:
            messagebox.showinfo(APP_NAME, "Select an asset first.")
            return
        name, data = self.get_data(index)
        strings = printable_strings(data)
        report = self.output_dir / (safe_name(name) + ".strings.txt")
        report.write_text("\n".join(strings), encoding="utf-8")
        self.log_text(f"String scan: {len(strings)} strings -> {report}")
        for line in strings[:80]:
            self.log_text("  " + line)

    def decode_selected(self):
        index = self.selected_index()
        if index is None:
            messagebox.showinfo(APP_NAME, "Select an asset first.")
            return
        name, data = self.get_data(index)
        try:
            import zstandard as zstd
        except ImportError:
            messagebox.showerror(APP_NAME, "Zstandard module is missing. Rebuild includes it; this should not happen.")
            return
        offsets = [m.start() for m in re.finditer(re.escape(ZSTD_MAGIC), data)]
        if not offsets:
            self.log_text("No Zstandard frame markers found in selected asset.")
            return
        folder = self.output_dir / (safe_name(name) + "_frames")
        folder.mkdir(parents=True, exist_ok=True)
        decoder = zstd.ZstdDecompressor()
        saved = 0
        for i, offset in enumerate(offsets):
            try:
                decoded = decoder.decompress(data[offset:], max_output_size=128 * 1024 * 1024)
                if not decoded:
                    continue
                out = folder / f"{i:03d}_{offset}.bin"
                out.write_bytes(decoded)
                saved += 1
                header = decoded[:16].hex(" ")
                self.log_text(f"Frame {i}: offset {offset:,}, decoded {len(decoded):,} bytes, header {header}")
                hits = [s for s in printable_strings(decoded) if any(k in s.lower() for k in KEYWORDS)]
                for hit in hits[:12]:
                    self.log_text("    " + hit)
            except Exception as e:
                self.log_text(f"Frame at {offset:,}: skipped ({e})")
        self.log_text(f"Decoded {saved} frame(s) to {folder}")

    def extract_candidates(self):
        if not self.archive:
            messagebox.showinfo(APP_NAME, "Open VrShell.apk first to extract multiple assets.")
            return
        candidates = [(n, s) for n, s in self.entries if any(k in n.lower() for k in KEYWORDS) or Path(n).suffix.lower() in MODEL_EXTS]
        folder = self.output_dir / "ControllerCandidates"
        folder.mkdir(parents=True, exist_ok=True)
        count = 0
        for name, _size in candidates:
            try:
                data = self.archive.read(name)
                out = folder / safe_name(name.replace("/", "__"))
                out.write_bytes(data)
                count += 1
            except Exception as e:
                self.log_text(f"Skipped {name}: {e}")
        self.log_text(f"Extracted {count} candidate assets to {folder}")
        self.log_text("Candidate names are leads only; a filename match does not prove it is a Touch Plus model.")

if __name__ == "__main__":
    try:
        Workbench().mainloop()
    except Exception:
        error = traceback.format_exc()
        try:
            Path.home().joinpath("Desktop", "ControllerWorkbench-crash.txt").write_text(error, encoding="utf-8")
        except Exception:
            pass
        raise
