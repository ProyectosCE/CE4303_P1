from serial_handler import SerialReceiver
from state import UiState
from ui_components import QueueView, CanalView
from utils import autodetect_port, priority_color
import tkinter as tk
from tkinter import ttk
import threading
from queue import Queue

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

    def _build_ui(self):
        self.root.title("Scheduling Ships GUI")
        self.queue_view.grid(row=0, column=0, padx=10, pady=10)
        self.canal_view.grid(row=1, column=0, padx=10, pady=10)

    def _poll_queue(self):
        while not self.queue.empty():
            message = self.queue.get()
            if message["type"] == "status":
                self.state.status = message["text"]
                self.state.connected = message["connected"]
                self.state.port = message["port"]
            # Aquí puedes manejar otros tipos de mensajes
        self.root.after(100, self._poll_queue)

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