import serial
import time
from typing import Optional
from queue import Queue
import threading
from utils import autodetect_port

class SerialReceiver(threading.Thread):
    def __init__(
        self,
        out_queue: Queue,
        stop_event: threading.Event,
        port: Optional[str],
        baud: int,
        reconnect_delay_s: float = 1.0,
    ) -> None:
        super().__init__(daemon=True)
        self._q = out_queue
        self._stop_event = stop_event  # Renombrado para evitar conflicto con _stop de threading.Thread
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
            time.sleep(0.2)
            self._emit_status(True, port, f"Conectado a {port}")
            return ser
        except serial.SerialException as e:
            self._emit_status(False, port, f"No se pudo abrir {port}: {e}")
            return None

    def run(self) -> None:
        ser: Optional[serial.Serial] = None
        while not self._stop_event.is_set():  # Actualizado para usar _stop_event
            if ser is None or not ser.is_open:
                ser = self._open_serial()
                if not ser:
                    time.sleep(self._reconnect_delay_s)
                    continue

            try:
                # Logic for reading from serial port
                pass
            except serial.SerialException:
                ser = None