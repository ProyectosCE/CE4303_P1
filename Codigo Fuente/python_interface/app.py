from serial_handler import SerialReceiver
from state import UiState
from ui_components import QueueView, CanalView
from utils import autodetect_port, priority_color
import tkinter as tk
from tkinter import ttk
import threading
from queue import Queue
import time

class App:
    def __init__(self, port=None, baud=115200):
        self.port = port or autodetect_port()
        self.baud = baud
        self.state = UiState()
        self.queue = Queue()
        self.stop_event = threading.Event()
        self.serial_receiver = SerialReceiver(
            out_queue=self.queue,
            stop_event=self.stop_event,
            port=self.port,
            baud=self.baud,
        )
        self.root = tk.Tk()
        self.queue_view = QueueView(self.root, "Cola de Barcos")
        self.canal_view = CanalView(self.root)

    def _render_all(self):
        seq = self.state.last_seq
        if seq is None:
            self.last_var.set("Último update: —")
        else:
            self.last_var.set(f"Último update: {seq}")

        if self.state.intr:
            self.intr_label.configure(text="INTRUSIÓN: ACTIVA", bg="#4a1f1f", fg="#ffffff")
        else:
            self.intr_label.configure(text="INTRUSIÓN: INACTIVA", bg="#ffffff", fg="#000000")

        self.queue_view.update_slots(self.state.ledL)
        self.canal_view.update_view(self.state.canLen, self.state.ships, self.state.canDir)

    def _apply_state(self, s):
        self.state.last_update_monotonic = time.monotonic()
        self.state.last_seq = int(s.get("seq", self.state.last_seq))
        self.state.intr = int(s.get("intr", 0))
        self.state.ledL = s.get("ledL", self.state.ledL)
        self.state.ledR = s.get("ledR", self.state.ledR)
        self.state.canLen = int(s.get("canLen", self.state.canLen))
        self.state.canDir = int(s.get("canDir", self.state.canDir))
        self.state.ships = s.get("ships", self.state.ships)
        self._render_all()

    def _render_status(self):
        self.status_var.set(self.state.status)
        self.port_var.set(f"Puerto: {self.state.port}" if self.state.port else "Puerto: —")

    def _poll_queue(self):
        while not self.queue.empty():
            message = self.queue.get()
            if message["type"] == "status":
                self.state.status = message["text"]
                self.state.connected = message["connected"]
                self.state.port = message["port"]
                self._render_status()
            elif message["type"] == "state":
                self._apply_state(message["state"])
        self.root.after(100, self._poll_queue)

    def _build_ui(self):
        self.root.title("Scheduling Ships GUI")
        self.root.minsize(950, 420)

        container = ttk.Frame(self.root, padding=12)
        container.grid(row=0, column=0, sticky="nsew")
        self.root.grid_rowconfigure(0, weight=1)
        self.root.grid_columnconfigure(0, weight=1)

        top = ttk.Frame(container)
        top.grid(row=0, column=0, sticky="ew")
        container.grid_columnconfigure(0, weight=1)

        self.status_var = tk.StringVar(value=self.state.status)
        self.port_var = tk.StringVar(value="")
        self.last_var = tk.StringVar(value="Último update: —")

        ttk.Label(top, textvariable=self.status_var).grid(row=0, column=0, sticky="w")
        ttk.Label(top, textvariable=self.port_var).grid(row=0, column=1, sticky="w", padx=(16, 0))
        ttk.Label(top, textvariable=self.last_var).grid(row=0, column=2, sticky="e")
        top.grid_columnconfigure(2, weight=1)

        self.intr_label = tk.Label(
            top, text="INTRUSIÓN: INACTIVA", bg="#ffffff", fg="#000000"
        )
        self.intr_label.grid(row=1, column=0, sticky="w", pady=(10, 12))

        main = ttk.Frame(container)
        main.grid(row=2, column=0, sticky="nsew")
        container.grid_rowconfigure(2, weight=1)

        main.grid_columnconfigure(0, weight=1)
        main.grid_columnconfigure(1, weight=2)
        main.grid_columnconfigure(2, weight=1)
        main.grid_rowconfigure(0, weight=1)

        self.queue_view = QueueView(main, "Cola Izquierda")
        self.queue_view.grid(row=0, column=0, sticky="nsew", padx=(0, 12))

        self.canal_view = CanalView(main)
        self.canal_view.grid(row=0, column=1, sticky="nsew", padx=(0, 12))

        self.right_view = QueueView(main, "Cola Derecha")
        self.right_view.grid(row=0, column=2, sticky="nsew")

    def run(self):
        if self.port:
            print(f"Inicializando receptor serial en {self.port} a {self.baud} baud...")
            self.serial_receiver.start()
        else:
            print("No se detectó un puerto serial.")

        self._build_ui()
        self._poll_queue()
        self.root.mainloop()
        self.stop_event.set()
        self.serial_receiver.join()