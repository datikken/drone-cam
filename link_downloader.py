#!/usr/bin/env python3
"""Link Downloader — download images/videos from URLs into a chosen folder,
with a list of downloaded files (name, type, format, date, size)."""

import os
import re
import datetime
import mimetypes
import threading
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

try:
    import requests
except ImportError:
    requests = None

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".gif", ".webp", ".bmp", ".svg", ".tiff", ".avif"}
VIDEO_EXTS = {".mp4", ".webm", ".mkv", ".avi", ".mov", ".flv", ".m4v", ".3gp"}


def human_size(n):
    n = float(n)
    for unit in ("B", "KB", "MB", "GB"):
        if n < 1024:
            return f"{n:.1f} {unit}" if unit != "B" else f"{int(n)} B"
        n /= 1024
    return f"{n:.1f} TB"


def guess_ext(url, content_type, path_hint=None):
    if path_hint:
        m = re.search(r"\.([A-Za-z0-9]{1,5})$", path_hint)
        if m:
            return "." + m.group(1).lower()
    ct = (content_type or "").split(";")[0].strip().lower()
    mapping = {
        "image/jpeg": ".jpg", "image/png": ".png", "image/gif": ".gif",
        "image/webp": ".webp", "image/bmp": ".bmp", "image/svg+xml": ".svg",
        "image/tiff": ".tiff", "image/avif": ".avif",
        "video/mp4": ".mp4", "video/webm": ".webm", "video/x-matroska": ".mkv",
        "video/avi": ".avi", "video/quicktime": ".mov", "video/x-flv": ".flv",
        "video/mp2t": ".m4v", "video/3gpp": ".3gp",
    }
    if ct in mapping:
        return mapping[ct]
    ext = mimetypes.guess_extension(ct)
    if ext:
        return ext
    return ".bin"



ALLOWED_EXTS = IMAGE_EXTS | VIDEO_EXTS

def is_allowed(url, content_type, ext):
    """Only image/video content is allowed; never HTML/pages."""
    ct = (content_type or "").split(";")[0].strip().lower()
    if ct.startswith(("text/html", "application/xhtml", "application/xml", "text/plain", "application/json")):
        return False
    if ct.startswith("image/") or ct.startswith("video/"):
        return True
    path_hint = url.split("?")[0].rstrip("/").split("/")[-1]
    m = re.search(r"\.([A-Za-z0-9]{1,5})$", path_hint)
    url_ext = "." + m.group(1).lower() if m else None
    if url_ext in ALLOWED_EXTS:
        return True
    if url_ext in (".html", ".htm", ".php", ".aspx", ".jsp", ".txt", ".json", ".xml"):
        return False
    if ext.lower() in ALLOWED_EXTS and ct == "":
        return True
    if ct == "":
        return False
    return False


def valid_magic(path):
    """Check file magic bytes; reject HTML/text content."""
    try:
        with open(path, "rb") as f:
            head = f.read(64)
    except OSError:
        return False
    if head[:5].upper().startswith(b"<?XML") or b"<!DOCTYPE" in head.upper() or b"<html" in head.lower() or b"<?xml" in head.lower():
        return False
    return True


def type_of(ext):
    e = ext.lower()
    if e in IMAGE_EXTS:
        return "image"
    if e in VIDEO_EXTS:
        return "video"
    return "other"


class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Link Downloader")
        self.geometry("860x560")
        self.minsize(640, 420)

        self.folder_var = tk.StringVar(value="")
        self.url_var = tk.StringVar(value="")
        self.status_var = tk.StringVar(value="Ready")

        # Folder row
        top = ttk.Frame(self, padding=10)
        top.pack(fill="x")
        ttk.Label(top, text="Folder:").pack(side="left")
        ttk.Entry(top, textvariable=self.folder_var).pack(side="left", fill="x", expand=True)
        ttk.Button(top, text="Browse…", command=self.choose_folder).pack(side="left", padx=(6, 0))

        # URL row
        urlrow = ttk.Frame(self, padding=10)
        urlrow.pack(fill="x")
        ttk.Label(urlrow, text="Link:").pack(side="left")
        ttk.Entry(urlrow, textvariable=self.url_var).pack(side="left", fill="x", expand=True)
        ttk.Button(urlrow, text="Download", command=self.download).pack(side="left", padx=(6, 0))

        # Treeview
        cols = ("name", "type", "format", "date", "size")
        self.tree = ttk.Treeview(self, columns=cols, show="headings", height=18)
        widths = {"name": 300, "type": 80, "format": 70, "date": 150, "size": 100}
        for c in cols:
            self.tree.heading(c, text=c.capitalize())
            self.tree.column(c, width=widths[c], anchor="w" if c == "name" else "center")
        self.tree.pack(fill="both", expand=True, padx=10, pady=(0, 6))

        vs = ttk.Scrollbar(self, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscroll=vs.set)
        vs.pack(side="right", fill="y")

        bottom = ttk.Frame(self, padding=(10, 0, 10, 10))
        bottom.pack(fill="x")
        self.status_label = ttk.Label(bottom, textvariable=self.status_var)
        self.status_label.pack(side="left")
        ttk.Button(bottom, text="Remove selected", command=self.remove_selected).pack(side="right")

        # Startup: scan folder if picked
        self.after(200, self.refresh)

    def choose_folder(self):
        d = filedialog.askdirectory(title="Choose download folder")
        if d:
            self.folder_var.set(d)
            self.refresh()

    def refresh(self):
        folder = self.folder_var.get()
        for item in self.tree.get_children():
            self.tree.delete(item)
        if not folder or not os.path.isdir(folder):
            return
        files = [os.path.join(folder, f) for f in sorted(os.listdir(folder))
                 if os.path.isfile(os.path.join(folder, f))
                 and os.path.splitext(f)[1].lower() in ALLOWED_EXTS]
        for path in files:
            self._add_file(path)
        self.status_var.set(f"{len(files)} file(s) in {folder}")

    def _add_file(self, path):
        name = os.path.basename(path)
        ext = os.path.splitext(name)[1].lower()
        try:
            st = os.stat(path)
            size = human_size(st.st_size)
            date = datetime.datetime.fromtimestamp(st.st_mtime).strftime("%Y-%m-%d %H:%M")
        except OSError:
            size, date = "?", "?"
        self.tree.insert("", "end", values=(name, type_of(ext), ext.lstrip(".").upper() or "?", date, size))

    def download(self):
        url = self.url_var.get().strip()
        folder = self.folder_var.get().strip()
        if not url:
            self.status_var.set("Please enter a link.")
            return
        if not folder or not os.path.isdir(folder):
            self.status_var.set("Please choose a folder first.")
            return
        if requests is None:
            self.status_var.set("requests not installed (pip install requests)")
            return

        self.status_var.set("Downloading…")
        threading.Thread(target=self._download_worker, args=(url, folder), daemon=True).start()

    def _download_worker(self, url, folder):
        try:
            resp = requests.get(url, stream=True, timeout=60)
            resp.raise_for_status()
            ct = resp.headers.get("Content-Type", "")
            ext = guess_ext(url, ct)
            if not is_allowed(url, ct, ext):
                raise ValueError("Not allowed: this is not an image or video (HTML/pages are not saved).")
            # derive a name from URL
            path_hint = url.split("?")[0].rstrip("/").split("/")[-1]
            base = os.path.basename(path_hint)
            if not base or base.endswith("/"):
                base = "download"
            name = re.sub(r"[^A-Za-z0-9._-]", "_", base)
            if os.path.splitext(name)[1]:
                name = os.path.splitext(name)[0] + ext
            else:
                name = name + ext
            # dedupe
            out = os.path.join(folder, name)
            counter = 1
            while os.path.exists(out):
                out = os.path.join(folder, f"{os.path.splitext(name)[0]}_{counter}{ext}")
                counter += 1
            with open(out, "wb") as f:
                for chunk in resp.iter_content(chunk_size=65536):
                    if chunk:
                        f.write(chunk)
            if ext.lower() not in ALLOWED_EXTS or not valid_magic(out):
                try:
                    os.remove(out)
                except OSError:
                    pass
                raise ValueError("Saved content is not a valid image or video; file removed.")
            self.after(0, self._on_done, out)
        except Exception as e:
            self.after(0, self._on_error, str(e))

    def _on_done(self, path):
        self.refresh()
        self.status_var.set(f"Downloaded: {os.path.basename(path)}")

    def _on_error(self, err):
        self.status_var.set(f"Error: {err}")
        messagebox.showerror("Download failed", err)

    def remove_selected(self):
        sel = self.tree.selection()
        if not sel:
            return
        for item in sel:
            name = self.tree.item(item, "values")[0]
            path = os.path.join(self.folder_var.get(), name)
            if messagebox.askyesno("Confirm", f"Delete {name}?"):
                try:
                    os.remove(path)
                except OSError:
                    pass
        self.refresh()


if __name__ == "__main__":
    App().mainloop()
