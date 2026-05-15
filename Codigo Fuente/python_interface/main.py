
import argparse
import json
import queue
import threading
import time
from dataclasses import dataclass
from typing import Any, Optional

import serial
import serial.tools.list_ports
import tkinter as tk
from tkinter import ttk


STATE_PREFIX = "@STATE "


def autodetect_port() -> Optional[str]:
	ports = list(serial.tools.list_ports.comports())
	if not ports:
		return None

	# Prefer common ESP32 USB CDC names.
	preferred_prefixes = ("/dev/ttyACM", "/dev/ttyUSB", "/dev/ttyACM0")
	for p in ports:
		if p.device.startswith(preferred_prefixes):
			return p.device

	return ports[0].device


def priority_color(priority: int) -> str:
	if priority <= 0:
		return "#2b2b2b"  # off
	if priority == 1:
		return "#2e7d32"  # green
	if priority == 2:
		return "#f9a825"  # amber
	if priority == 3:
		return "#c62828"  # red
	return "#6a1b9a"  # 4+ purple


@dataclass
class UiState:
	connected: bool = False
	port: str = ""
	status: str = "Esperando dispositivo…"
	last_seq: Optional[int] = None
	last_update_monotonic: Optional[float] = None
	intr: int = 0
	ledL: list[int] = None
	ledR: list[int] = None
	canLen: int = 0
	canDir: int = -1
	ships: list[dict[str, Any]] = None

	def __post_init__(self) -> None:
		if self.ledL is None:
			self.ledL = [0, 0, 0, 0]
		if self.ledR is None:
			self.ledR = [0, 0, 0, 0]
		if self.ships is None:
			self.ships = []


class SerialReceiver(threading.Thread):
	def __init__(
		self,
		out_queue: "queue.Queue[dict[str, Any]]",
		stop_event: threading.Event,
		port: Optional[str],
		baud: int,
		reconnect_delay_s: float = 1.0,
	) -> None:
		super().__init__(daemon=True)
		self._q = out_queue
		self._stop = stop_event
		self._port = port
		self._baud = baud
		self._reconnect_delay_s = reconnect_delay_s

	def _emit_status(self, connected: bool, port: str, text: str) -> None:
		self._q.put({"type": "status", "connected": connected, "port": port, "text": text})

	def _open_serial(self) -> Optional[serial.Serial]:
		port = self._port or autodetect_port()
		if not port:
			self._emit_status(False, "", "Esperando dispositivo…")
			return None

		try:
			ser = serial.Serial(port, self._baud, timeout=0.25)
			# Give the USB CDC a moment to settle
			time.sleep(0.2)
			try:
				ser.reset_input_buffer()
			except Exception:
				pass
			self._emit_status(True, port, f"Conectado a {port}")
			return ser
		except serial.SerialException as e:
			self._emit_status(False, port, f"No se pudo abrir {port}: {e}")
			return None

	def run(self) -> None:
		ser: Optional[serial.Serial] = None
		while not self._stop.is_set():
			if ser is None or not ser.is_open:
				ser = self._open_serial()
				if ser is None:
					time.sleep(self._reconnect_delay_s)
					continue

			try:
				raw = ser.readline()
				if not raw:
					continue

				line = raw.decode("utf-8", errors="replace").strip()
				if not line.startswith(STATE_PREFIX):
					continue

				payload = line[len(STATE_PREFIX):]
				try:
					state = json.loads(payload)
				except json.JSONDecodeError:
					# Truncated / mixed line; ignore.
					continue

				self._q.put({"type": "state", "state": state})
			except serial.SerialException:
				port = ""
				try:
					port = ser.port
				except Exception:
					pass
				try:
					ser.close()
				except Exception:
					pass
				ser = None
				self._emit_status(False, port, "Desconectado. Reintentando…")
				time.sleep(self._reconnect_delay_s)


class QueueView(ttk.Frame):
	def __init__(self, parent: tk.Widget, title: str) -> None:
		super().__init__(parent)
		ttk.Label(self, text=title, font=("TkDefaultFont", 11, "bold")).grid(
			row=0, column=0, sticky="w", pady=(0, 6)
		)

		self.canvas = tk.Canvas(self, width=140, height=220, highlightthickness=0)
		self.canvas.grid(row=1, column=0, sticky="nsew")
		self.grid_rowconfigure(1, weight=1)
		self.grid_columnconfigure(0, weight=1)

		self._slots: list[int] = []
		self._texts: list[int] = []
		self._draw_base()

	def _draw_base(self) -> None:
		self.canvas.delete("all")
		pad = 10
		w = int(self.canvas["width"])
		slot_h = 45
		gap = 8

		self._slots.clear()
		self._texts.clear()

		for i in range(4):
			y0 = pad + i * (slot_h + gap)
			y1 = y0 + slot_h
			rect = self.canvas.create_rectangle(
				pad,
				y0,
				w - pad,
				y1,
				fill=priority_color(0),
				outline="#444444",
				width=1,
			)
			txt = self.canvas.create_text(
				w // 2,
				(y0 + y1) // 2,
				text=f"Pos {i}: 0",
				fill="#e0e0e0",
				font=("TkDefaultFont", 10),
			)
			self._slots.append(rect)
			self._texts.append(txt)

		ttk.Label(self, text="(Valores = prioridad enviada al LED)").grid(
			row=2, column=0, sticky="w", pady=(6, 0)
		)

	def update_slots(self, values: list[int]) -> None:
		if not values or len(values) < 4:
			return
		for i in range(4):
			pr = int(values[i])
			self.canvas.itemconfigure(self._slots[i], fill=priority_color(pr))
			self.canvas.itemconfigure(self._texts[i], text=f"Pos {i}: {pr}")


class CanalView(ttk.Frame):
	def __init__(self, parent: tk.Widget) -> None:
		super().__init__(parent)
		ttk.Label(self, text="Canal", font=("TkDefaultFont", 11, "bold")).grid(
			row=0, column=0, sticky="w", pady=(0, 6)
		)

		self.dir_label = tk.Label(self, text="Dirección: NONE", fg="#000000")
		self.dir_label.grid(row=1, column=0, sticky="w", pady=(0, 6))

		self.canvas = tk.Canvas(self, width=420, height=220, highlightthickness=0)
		self.canvas.grid(row=2, column=0, sticky="nsew")
		self.grid_rowconfigure(2, weight=1)
		self.grid_columnconfigure(0, weight=1)

		self._static_drawn = False

	def _draw_static(self) -> None:
		self.canvas.delete("all")
		w = int(self.canvas["width"])
		h = int(self.canvas["height"])
		margin_x = 18
		top_y = int(h * 0.35)
		bottom_y = int(h * 0.65)

		self.canvas.create_line(margin_x, top_y, w - margin_x, top_y, fill="#7a7a7a", width=2)
		self.canvas.create_line(
			margin_x, bottom_y, w - margin_x, bottom_y, fill="#7a7a7a", width=2
		)
		self.canvas.create_text(
			w // 2,
			14,
			text="Posición de barcos (según snapshot OLED)",
			fill="#cfcfcf",
			font=("TkDefaultFont", 10),
		)
		self._static_drawn = True

	def update_view(self, can_len: int, ships: list[dict[str, Any]], can_dir: int) -> None:
		ships_list = ships or []
		if len(ships_list) == 0:
			self.dir_label.configure(text="Dirección: NONE", fg="#000000")
		elif int(can_dir) == 0:
			self.dir_label.configure(text="Dirección: DERECHA", fg="#2e7d32")
		elif int(can_dir) == 1:
			self.dir_label.configure(text="Dirección: IZQUIERDA", fg="#c62828")
		else:
			self.dir_label.configure(text="Dirección: NONE", fg="#000000")

		if not self._static_drawn:
			self._draw_static()
		else:
			# Redraw only dynamic elements by clearing everything and drawing again.
			self._draw_static()

		w = int(self.canvas["width"])
		h = int(self.canvas["height"])
		margin_x = 18
		top_y = int(h * 0.35)
		bottom_y = int(h * 0.65)
		center_y = (top_y + bottom_y) // 2

		length = int(can_len)
		if length <= 1:
			length = 2

		x_min = margin_x
		x_max = w - margin_x
		span = max(1, x_max - x_min)

		# Draw ships.
		for s in ships_list:
			try:
				ship_id = int(s.get("id", 0))
				direction = int(s.get("dir", 0))
				pr = int(s.get("pr", 0))
				pos = int(s.get("pos", 0))
			except Exception:
				continue

			pos = max(0, min(length - 1, pos))
			x = x_min + (pos * span) // (length - 1)

			bw = 20
			bh = 12
			y0 = center_y - bh // 2
			y1 = center_y + bh // 2
			x0 = x - bw // 2
			x1 = x + bw // 2

			self.canvas.create_rectangle(
				x0,
				y0,
				x1,
				y1,
				fill=priority_color(pr),
				outline="#1e1e1e",
				width=1,
			)

			arrow = "→" if direction == 0 else "←"
			self.canvas.create_text(
				x,
				y0 - 10,
				text=f"{ship_id}{arrow}",
				fill="#e0e0e0",
				font=("TkDefaultFont", 9),
			)


class App:
	def __init__(self, port: Optional[str], baud: int) -> None:
		self.root = tk.Tk()
		self.root.title("Scheduling Ships — Monitor")
		self.root.minsize(950, 420)

		self.style = ttk.Style()
		try:
			self.style.theme_use("clam")
		except Exception:
			pass

		self.ui_state = UiState()
		self.q: "queue.Queue[dict[str, Any]]" = queue.Queue()
		self.stop_event = threading.Event()

		self.receiver = SerialReceiver(self.q, self.stop_event, port=port, baud=baud)
		self.receiver.start()

		self._build_ui()
		self._schedule_poll()
		self.root.protocol("WM_DELETE_WINDOW", self.on_close)

	def _build_ui(self) -> None:
		container = ttk.Frame(self.root, padding=12)
		container.grid(row=0, column=0, sticky="nsew")
		self.root.grid_rowconfigure(0, weight=1)
		self.root.grid_columnconfigure(0, weight=1)

		# Top status row
		top = ttk.Frame(container)
		top.grid(row=0, column=0, sticky="ew")
		container.grid_columnconfigure(0, weight=1)

		self.status_var = tk.StringVar(value=self.ui_state.status)
		self.port_var = tk.StringVar(value="")
		self.last_var = tk.StringVar(value="Último update: —")

		ttk.Label(top, textvariable=self.status_var).grid(row=0, column=0, sticky="w")
		ttk.Label(top, textvariable=self.port_var).grid(row=0, column=1, sticky="w", padx=(16, 0))
		ttk.Label(top, textvariable=self.last_var).grid(row=0, column=2, sticky="e")
		top.grid_columnconfigure(2, weight=1)

		self.intr_label = tk.Label(
			container,
			text="INTRUSIÓN: INACTIVA",
			bg="#1f1f1f",
			fg="#cfcfcf",
			padx=10,
			pady=4,
		)
		self.intr_label.grid(row=1, column=0, sticky="w", pady=(10, 12))

		# Main 3-column layout
		main = ttk.Frame(container)
		main.grid(row=2, column=0, sticky="nsew")
		container.grid_rowconfigure(2, weight=1)

		main.grid_columnconfigure(0, weight=1)
		main.grid_columnconfigure(1, weight=2)
		main.grid_columnconfigure(2, weight=1)
		main.grid_rowconfigure(0, weight=1)

		self.left_view = QueueView(main, "Cola Izquierda")
		self.left_view.grid(row=0, column=0, sticky="nsew", padx=(0, 12))

		self.canal_view = CanalView(main)
		self.canal_view.grid(row=0, column=1, sticky="nsew", padx=(0, 12))

		self.right_view = QueueView(main, "Cola Derecha")
		self.right_view.grid(row=0, column=2, sticky="nsew")

	def _schedule_poll(self) -> None:
		self.root.after(40, self._poll_queue)

	def _poll_queue(self) -> None:
		drained = 0
		try:
			while True:
				msg = self.q.get_nowait()
				drained += 1

				if msg.get("type") == "status":
					self.ui_state.connected = bool(msg.get("connected"))
					self.ui_state.port = str(msg.get("port") or "")
					self.ui_state.status = str(msg.get("text") or "")
					self._render_status()
				elif msg.get("type") == "state":
					state = msg.get("state") or {}
					self._apply_state(state)
		except queue.Empty:
			pass

		# If we drained many messages, schedule a sooner redraw.
		self._schedule_poll()

	def _render_status(self) -> None:
		self.status_var.set(self.ui_state.status)
		if self.ui_state.port:
			self.port_var.set(f"Puerto: {self.ui_state.port}")
		else:
			self.port_var.set("")

	def _apply_state(self, s: dict[str, Any]) -> None:
		self.ui_state.last_update_monotonic = time.monotonic()
		try:
			self.ui_state.last_seq = int(s.get("seq"))
		except Exception:
			self.ui_state.last_seq = None

		try:
			self.ui_state.intr = int(s.get("intr", 0))
		except Exception:
			self.ui_state.intr = 0

		# LEDs
		ledL = s.get("ledL")
		ledR = s.get("ledR")
		if isinstance(ledL, list) and len(ledL) >= 4:
			self.ui_state.ledL = [int(x) for x in ledL[:4]]
		if isinstance(ledR, list) and len(ledR) >= 4:
			self.ui_state.ledR = [int(x) for x in ledR[:4]]

		# Canal
		try:
			self.ui_state.canLen = int(s.get("canLen", 0))
		except Exception:
			self.ui_state.canLen = 0

		try:
			self.ui_state.canDir = int(s.get("canDir", -1))
		except Exception:
			self.ui_state.canDir = -1

		ships = s.get("ships")
		if isinstance(ships, list):
			self.ui_state.ships = ships
		else:
			self.ui_state.ships = []

		# Render
		self._render_all()

	def _render_all(self) -> None:
		seq = self.ui_state.last_seq
		if seq is None:
			self.last_var.set("Último update: —")
		else:
			self.last_var.set(f"Último update: seq={seq}")

		if self.ui_state.intr:
			self.intr_label.configure(text="INTRUSIÓN: ACTIVA", bg="#4a1f1f", fg="#ffffff")
		else:
			self.intr_label.configure(text="INTRUSIÓN: INACTIVA", bg="#1f1f1f", fg="#cfcfcf")

		self.left_view.update_slots(self.ui_state.ledL)
		self.right_view.update_slots(self.ui_state.ledR)
		self.canal_view.update_view(self.ui_state.canLen, self.ui_state.ships, self.ui_state.canDir)

	def on_close(self) -> None:
		self.stop_event.set()
		self.root.destroy()

	def run(self) -> None:
		self.root.mainloop()


def main() -> int:
	parser = argparse.ArgumentParser(description="GUI para Scheduling Ships (ESP32 → Serial → Tkinter)")
	parser.add_argument("--port", default=None, help="Puerto serial (ej: /dev/ttyACM0). Si se omite, autodetecta")
	parser.add_argument("--baud", type=int, default=115200, help="Baudrate (default: 115200)")
	args = parser.parse_args()

	app = App(port=args.port, baud=args.baud)
	app.run()
	return 0


if __name__ == "__main__":
	raise SystemExit(main())

