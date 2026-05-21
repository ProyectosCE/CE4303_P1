from serial_handler import SerialReceiver
from state import UiState
from ui_components import QueueView, CanalView
from utils import autodetect_port, list_serial_ports

import tkinter as tk
import ttkbootstrap as tb

import threading
from queue import Queue
import time

from serial_command_sender import SerialCommandSender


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

        self.serial_sender = SerialCommandSender(
            self.serial_receiver
        )

        self.root = tb.Window(themename="darkly")
        self.root.title("Scheduling Ships")
        self.root.geometry("1200x720")
        self.root.minsize(1050, 560)

        self.queue_view = None
        self.canal_view = None
        self.right_view = None

        self.status_var = tk.StringVar(value=self.state.status)
        self.port_var = tk.StringVar(value="")
        self.last_var = tk.StringVar(value="Último update: —")
        self.scheduler_var = tk.StringVar(value="Calendarizador: —")
        self.flow_var = tk.StringVar(value="Flujo: —")
        self.tick_var = tk.StringVar(value="Tick: —")
        self.selected_port_var = tk.StringVar(value=self.port or "")

    def _render_all(self):

        seq = self.state.last_seq

        if seq is None:
            self.last_var.set("Último update: —")
        else:
            self.last_var.set(f"Último update: {seq}")

        self.scheduler_var.set(
            f"Calendarizador: {self.state.scheduler or '—'}"
        )

        self.flow_var.set(
            f"Flujo: {self.state.flow or '—'}"
        )

        self.tick_var.set(
            f"Tick: {self.state.tick}"
        )

        if self.state.intr:
            self.intr_label.configure(
                text="INTRUSIÓN: ACTIVA",
                bootstyle="danger",
            )
        else:
            self.intr_label.configure(
                text="INTRUSIÓN: INACTIVA",
                bootstyle="success",
            )

        self.queue_view.update_slots(self.state.ledL)
        self.right_view.update_slots(self.state.ledR)

        self.canal_view.update_view(
            self.state.canLen,
            self.state.ships,
            self.state.canDir,
            self.state.canDirText,
            self.state.activeDirectionText,
            self.state.activeCount,
            self.state.completed,
            self.state.totalShips,
        )

    def _apply_state(self, s):

        self.state.last_update_monotonic = time.monotonic()

        
 

        self.state.last_seq = int(
            s.get("seq", self.state.last_seq or 0)
        )

        self.state.intr = int(
            s.get("intr", 0)
        )

        self.state.scheduler = str(
            s.get("scheduler", self.state.scheduler)
        )

        self.state.flow = str(
            s.get("flow", self.state.flow)
        )

        self.state.tick = int(
            s.get("tick", self.state.tick)
        )

        self.state.ledL = s.get(
            "ledL",
            self.state.ledL,
        )

        self.state.ledR = s.get(
            "ledR",
            self.state.ledR,
        )

        self.state.canLen = int(
            s.get("canLen", self.state.canLen)
        )

        self.state.canDir = int(
            s.get("canDir", self.state.canDir)
        )

        self.state.activeCount = int(
            s.get("activeCount", self.state.activeCount)
        )

        self.state.completed = int(
            s.get("completed", self.state.completed)
        )

        self.state.totalShips = int(
            s.get("totalShips", self.state.totalShips)
        )

        self.state.ships = s.get(
            "ships",
            self.state.ships,
        )

        self.state.canDirText = str(s.get("canDirText", self.state.canDirText)
        )

        self.state.activeDirectionText = str(
            s.get("activeDirectionText", self.state.activeDirectionText)
        )

        self._render_all()

    def _render_status(self):

        self.status_var.set(
            self.state.status
        )

        self.port_var.set(
            f"Puerto: {self.state.port}"
            if self.state.port
            else "Puerto: —"
        )

    def _poll_queue(self):

        while not self.queue.empty():

            message = self.queue.get()

            if message["type"] == "status":

                self.state.status = message["text"]
                self.state.connected = message["connected"]
                self.state.port = message["port"]

                self._render_status()

            elif message["type"] == "state":

                self._apply_state(
                    message["state"]
                )

        self.root.after(100, self._poll_queue)

    def _build_ui(self):

        self.root.grid_rowconfigure(0, weight=1)
        self.root.grid_columnconfigure(0, weight=1)

        container = tb.Frame(
            self.root,
            padding=14,
            bootstyle="dark",
        )

        container.grid(
            row=0,
            column=0,
            sticky="nsew",
        )

        container.grid_rowconfigure(2, weight=1)
        container.grid_columnconfigure(0, weight=1)

        top_card = tb.Frame(
            container,
            padding=12,
            bootstyle="secondary",
        )

        top_card.grid(
            row=0,
            column=0,
            sticky="ew",
            pady=(0, 12),
        )

        top_card.grid_columnconfigure(1, weight=1)

        title = tb.Label(
            top_card,
            text="Scheduling Ships · Monitor ESP32",
            font=("TkDefaultFont", 15, "bold"),
            bootstyle="info",
        )

        title.grid(
            row=0,
            column=0,
            sticky="w",
        )

        self.status_label = tb.Label(
            top_card,
            textvariable=self.status_var,
            bootstyle="light",
            font=("TkDefaultFont", 10),
        )

        self.status_label.grid(
            row=1,
            column=0,
            sticky="w",
            pady=(8, 0),
        )

        self.last_label = tb.Label(
            top_card,
            textvariable=self.last_var,
            bootstyle="secondary",
        )

        self.last_label.grid(
            row=0,
            column=2,
            sticky="e",
        )

        self.port_label = tb.Label(
            top_card,
            textvariable=self.port_var,
            bootstyle="secondary",
        )

        self.port_label.grid(
            row=1,
            column=2,
            sticky="e",
            pady=(8, 0),
        )

        controls = tb.Frame(
            container,
            padding=12,
            bootstyle="secondary",
        )

        controls.grid(
            row=1,
            column=0,
            sticky="ew",
            pady=(0, 12),
        )

        for col in range(9):
            controls.grid_columnconfigure(col, weight=0)

        controls.grid_columnconfigure(8, weight=1)

        tb.Label(
            controls,
            text="Puerto:",
            bootstyle="secondary",
            font=("TkDefaultFont", 10, "bold"),
        ).grid(
            row=0,
            column=0,
            sticky="w",
            padx=(0, 6),
        )

        self.port_combo = tb.Combobox(
            controls,
            textvariable=self.selected_port_var,
            values=list_serial_ports(),
            width=22,
            state="readonly",
        )

        self.port_combo.grid(
            row=0,
            column=1,
            sticky="w",
            padx=(0, 8),
        )

        tb.Button(
            controls,
            text="Refrescar",
            bootstyle="secondary-outline",
            command=self._refresh_ports,
        ).grid(
            row=0,
            column=2,
            sticky="w",
            padx=(0, 8),
        )

        tb.Button(
            controls,
            text="Conectar",
            bootstyle="success-outline",
            command=self._connect_selected_port,
        ).grid(
            row=0,
            column=3,
            sticky="w",
            padx=(0, 16),
        )

        tb.Button(
            controls,
            text="Generar barco (A)",
            bootstyle="primary",
            command=self._generate_ship,
        ).grid(
            row=0,
            column=4,
            sticky="w",
            padx=(0, 8),
        )

        tb.Button(
            controls,
            text="Cerrar ejecución ESP32",
            bootstyle="danger-outline",
            command=self._shutdown_esp32,
        ).grid(
            row=0,
            column=5,
            sticky="w",
            padx=(0, 16),
        )

        tb.Label(
            controls,
            textvariable=self.scheduler_var,
            bootstyle="info",
            font=("TkDefaultFont", 10, "bold"),
        ).grid(
            row=0,
            column=6,
            sticky="w",
            padx=(0, 16),
        )

        tb.Label(
            controls,
            textvariable=self.flow_var,
            bootstyle="secondary",
            font=("TkDefaultFont", 10, "bold"),
        ).grid(
            row=0,
            column=7,
            sticky="w",
            padx=(0, 16),
        )

        tb.Label(
            controls,
            textvariable=self.tick_var,
            bootstyle="secondary",
            font=("TkDefaultFont", 10, "bold"),
        ).grid(
            row=0,
            column=8,
            sticky="e",
        )

        self.intr_label = tb.Label(
            controls,
            text="INTRUSIÓN: INACTIVA",
            bootstyle="success",
            font=("TkDefaultFont", 10, "bold"),
        )

        self.intr_label.grid(
            row=1,
            column=0,
            columnspan=9,
            sticky="w",
            pady=(12, 0),
        )

        main = tb.Frame(
            container,
            bootstyle="dark",
        )

        main.grid(
            row=2,
            column=0,
            sticky="nsew",
        )

        main.grid_columnconfigure(0, weight=1, uniform="main")
        main.grid_columnconfigure(1, weight=4, uniform="main")
        main.grid_columnconfigure(2, weight=1, uniform="main")
        main.grid_rowconfigure(0, weight=1)

        self.queue_view = QueueView(
            main,
            "Cola Izquierda",
        )

        self.queue_view.grid(
            row=0,
            column=0,
            sticky="nsew",
            padx=(0, 12),
        )

        self.canal_view = CanalView(main)

        self.canal_view.grid(
            row=0,
            column=1,
            sticky="nsew",
            padx=(0, 12),
        )

        self.right_view = QueueView(
            main,
            "Cola Derecha",
        )

        self.right_view.grid(
            row=0,
            column=2,
            sticky="nsew",
        )

        self.root.bind_all(
            "<KeyPress-a>",
            self._on_generate_key,
        )

        self.root.bind_all(
            "<KeyPress-A>",
            self._on_generate_key,
        )

        self.root.protocol(
            "WM_DELETE_WINDOW",
            self._on_close,
        )

    def _refresh_ports(self):
        ports = list_serial_ports()
        self.port_combo.configure(values=ports)

        if ports and self.selected_port_var.get() not in ports:
            self.selected_port_var.set(ports[0])

        if not ports:
            self.selected_port_var.set("")
            self.state.status = "No se detectaron puertos seriales"
            self._render_status()

    def _connect_selected_port(self):
        port = self.selected_port_var.get().strip()

        if not port:
            self.state.status = "Seleccione un puerto antes de conectar"
            self._render_status()
            return

        self.port = port
        self.serial_receiver.set_port(port)

        if not self.serial_receiver.is_alive():
            self.serial_receiver.start()

    def _generate_ship(self):
        command = self.serial_sender.generate_random_command()
        self.state.status = f"Barco enviado: {command}"
        self._render_status()

    def _on_generate_key(self, event):
        widget = self.root.focus_get()

        if widget is not None:
            widget_class = widget.winfo_class()

            if widget_class in ("Entry", "TEntry", "TCombobox"):
                return

        self._generate_ship()

    def _shutdown_esp32(self):
        command = self.serial_sender.send_shutdown()
        self.state.status = f"Comando enviado: {command}"
        self._render_status()

    def run(self):

        self._build_ui()
        self._render_status()
        self._refresh_ports()

        if self.port:
            print(
                f"Inicializando receptor serial en "
                f"{self.port} a {self.baud} baud..."
            )

            if not self.serial_receiver.is_alive():
                self.serial_receiver.start()

        else:
            print("No se detectó un puerto serial.")

        self._poll_queue()

        self.root.mainloop()

    def _on_close(self):
        self.stop_event.set()
        self.serial_receiver.close_serial()

        try:
            if self.serial_receiver.is_alive():
                self.serial_receiver.join(timeout=1.0)
        except RuntimeError:
            pass

        self.serial_sender.stop()
        self.root.destroy()