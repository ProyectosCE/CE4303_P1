from serial_handler import SerialReceiver
from state import UiState
from ui_components import QueueView, CanalView
from utils import autodetect_port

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

        self.serial_sender = SerialCommandSender(self.serial_receiver)

        # Ventana principal ttkbootstrap
        self.root = tb.Window(themename="darkly")

        self.root.title("Scheduling Ships")

        self.root.geometry("1000x600")

        self.queue_view = None
        self.canal_view = None
        self.right_view = None

    def _render_all(self):

        seq = self.state.last_seq

        if seq is None:
            self.last_var.set("Último update: —")
        else:
            self.last_var.set(f"Último update: {seq}")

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
        )

    def _apply_state(self, s):

        self.state.last_update_monotonic = time.monotonic()

        self.state.last_seq = int(
            s.get("seq", self.state.last_seq)
        )

        self.state.intr = int(
            s.get("intr", 0)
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

        self.state.ships = s.get(
            "ships",
            self.state.ships,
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

        self.root.minsize(950, 420)

        # CONTENEDOR PRINCIPAL
        container = tb.Frame(
            self.root,
            padding=12,
            bootstyle="dark",
        )

        container.grid(
            row=0,
            column=0,
            sticky="nsew",
        )

        self.root.grid_rowconfigure(
            0,
            weight=1,
        )

        self.root.grid_columnconfigure(
            0,
            weight=1,
        )

        # TOP BAR
        top = tb.Frame(
            container,
            bootstyle="dark",
        )

        top.grid(
            row=0,
            column=0,
            sticky="ew",
        )

        container.grid_columnconfigure(
            0,
            weight=1,
        )

        self.status_var = tk.StringVar(
            value=self.state.status
        )

        self.port_var = tk.StringVar(
            value=""
        )

        self.last_var = tk.StringVar(
            value="Último update: —"
        )

        tb.Label(
            top,
            textvariable=self.status_var,
            bootstyle="info",
        ).grid(
            row=0,
            column=0,
            sticky="w",
        )

        tb.Label(
            top,
            textvariable=self.port_var,
            bootstyle="secondary",
        ).grid(
            row=0,
            column=1,
            sticky="w",
            padx=(16, 0),
        )

        tb.Label(
            top,
            textvariable=self.last_var,
            bootstyle="secondary",
        ).grid(
            row=0,
            column=2,
            sticky="e",
        )

        top.grid_columnconfigure(
            2,
            weight=1,
        )

        self.intr_label = tb.Label(
            top,
            text="INTRUSIÓN: INACTIVA",
            bootstyle="success",
            font=("TkDefaultFont", 10, "bold"),
        )

        self.intr_label.grid(
            row=1,
            column=0,
            sticky="w",
            pady=(10, 12),
        )

        # MAIN CONTENT
        main = tb.Frame(
            container,
            bootstyle="dark",
        )

        main.grid(
            row=2,
            column=0,
            sticky="nsew",
        )

        container.grid_rowconfigure(
            2,
            weight=1,
        )

        main.grid_columnconfigure(
            0,
            weight=1,
        )

        main.grid_columnconfigure(
            1,
            weight=2,
        )

        main.grid_columnconfigure(
            2,
            weight=1,
        )

        main.grid_rowconfigure(
            0,
            weight=1,
        )

        # LEFT QUEUE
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

        # CANAL
        self.canal_view = CanalView(main)

        self.canal_view.grid(
            row=0,
            column=1,
            sticky="nsew",
            padx=(0, 12),
        )

        # RIGHT QUEUE
        self.right_view = QueueView(
            main,
            "Cola Derecha",
        )

        self.right_view.grid(
            row=0,
            column=2,
            sticky="nsew",
        )

    def run(self):

        if self.port:

            print(
                f"Inicializando receptor serial en "
                f"{self.port} a {self.baud} baud..."
            )

            self.serial_receiver.start()

        else:

            print(
                "No se detectó un puerto serial."
            )

        self._build_ui()

        self._poll_queue()

        self._add_generate_ship_button()

        self.root.mainloop()

        self.stop_event.set()

        self.serial_receiver.join()

        self.serial_sender.stop()

    def _add_generate_ship_button(self):
        # Crear un botón para generar barcos
        generate_button = tb.Button(
            self.root,
            text="Generar Barco",
            bootstyle="dark",
            command=self._generate_ship,
        )
        generate_button.grid(row=3, column=0, pady=10)  # Cambiar de pack a grid para evitar conflictos

    def _generate_ship(self):
        # Generar barco aleatorio y enviarlo
        command = self.serial_sender.generate_random_command()
        print(f"Barco enviado: {command}")