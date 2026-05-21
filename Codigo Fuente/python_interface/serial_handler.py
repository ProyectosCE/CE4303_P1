import json
import serial
import time
import threading

from typing import Optional
from queue import Queue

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
        self._stop_event = stop_event

        self._port = port
        self._baud = baud
        self._reconnect_delay_s = reconnect_delay_s

        self._ser: Optional[serial.Serial] = None
        self._serial_lock = threading.Lock()

    def _emit_status(
        self,
        connected: bool,
        port: str,
        text: str,
    ) -> None:

        self._q.put(
            {
                "type": "status",
                "connected": connected,
                "port": port,
                "text": text,
            }
        )

    def set_port(
        self,
        port: Optional[str],
    ) -> None:

        with self._serial_lock:
            self._port = port

            if self._ser is not None:
                try:
                    self._ser.close()
                except Exception:
                    pass

                self._ser = None

        self._emit_status(
            False,
            port or "",
            f"Puerto seleccionado: {port or '—'}",
        )

    def close_serial(self) -> None:
        with self._serial_lock:
            if self._ser is not None:
                try:
                    self._ser.close()
                except Exception:
                    pass

                self._ser = None

    def _open_serial(self) -> Optional[serial.Serial]:

        port = self._port or autodetect_port()

        if not port:
            self._emit_status(
                False,
                "",
                "Esperando dispositivo…",
            )
            return None

        try:
            ser = serial.Serial(
                port,
                self._baud,
                timeout=0.10,
                write_timeout=0.50,
            )

            time.sleep(0.2)

            self._emit_status(
                True,
                port,
                f"Conectado a {port}",
            )

            return ser

        except serial.SerialException as e:
            self._emit_status(
                False,
                port,
                f"No se pudo abrir {port}: {e}",
            )
            return None

    def send(
        self,
        text: str,
    ) -> bool:

        if not text:
            return False

        with self._serial_lock:
            if self._ser is None or not self._ser.is_open:
                self._emit_status(
                    False,
                    self._port or "",
                    "No hay puerto serial abierto para enviar",
                )
                return False

            try:
                if not text.endswith("\n"):
                    text += "\n"

                self._ser.write(
                    text.encode("utf-8")
                )

                self._ser.flush()

                print(f"[TX] {text.strip()}")

                return True

            except serial.SerialException as e:
                self._emit_status(
                    False,
                    self._port or "",
                    f"Error enviando por serial: {e}",
                )
                return False

            except Exception as e:
                print(f"[SERIAL SEND ERROR] {e}")
                return False

    def _parse_snapshot(
        self,
        payload: dict,
    ) -> dict:

        queues = payload.get("queues", {})
        canal = payload.get("canal", {})

        can_dir_text = payload.get(
            "canDirText",
            canal.get("activeDirectionText", "NONE"),
        )

        active_direction_text = canal.get(
            "activeDirectionText",
            can_dir_text,
        )

        ships = canal.get("ships", [])

        normalized_ships = []

        for ship in ships:
            item = dict(ship)

            item["dirText"] = ship.get(
                "dirText",
                ship.get("directionText", "NONE"),
            )

            normalized_ships.append(item)

        state = {
            "seq": payload.get("seq", 0),
            "intr": payload.get("intrusion", 0),

            "scheduler": canal.get("scheduler", "—"),
            "flow": canal.get("flow", "—"),
            "tick": canal.get("tick", 0),

            "ledL": queues.get(
                "leftPriorities",
                [0, 0, 0, 0],
            ),

            "ledR": queues.get(
                "rightPriorities",
                [0, 0, 0, 0],
            ),

            "canLen": canal.get(
                "positionCount",
                128,
            ),

            "canDir": canal.get(
                "activeDirection",
                payload.get("canDir", -1),
            ),

            "canDirText": can_dir_text,

            "activeDirectionText": active_direction_text,

            "activeCount": canal.get(
                "activeCount",
                0,
            ),

            "completed": canal.get(
                "completed",
                0,
            ),

            "totalShips": canal.get(
                "totalShips",
                0,
            ),

            "ships": normalized_ships,
        }

        return state


    def _handle_ack(
        self,
        decoded: str,
    ) -> None:

        json_text = decoded[len("@ACK"):].strip()

        if not json_text:
            return

        try:
            payload = json.loads(json_text)
        except json.JSONDecodeError:
            print(f"[ACK RAW] {json_text}")
            return

        print(f"[ACK] {payload}")

        status = payload.get("status", "")
        command = payload.get("command", payload.get("type", ""))
        message = payload.get("message", "")

        if command:
            text = f"{command}: {status} {message}".strip()
        else:
            text = f"ACK: {status} {message}".strip()

        self._q.put(
            {
                "type": "status",
                "connected": True,
                "port": self._port or "",
                "text": text,
            }
        )

    def run(self) -> None:

        while not self._stop_event.is_set():

            with self._serial_lock:
                current = self._ser

            if current is None or not current.is_open:
                ser = self._open_serial()

                if not ser:
                    time.sleep(
                        self._reconnect_delay_s
                    )
                    continue

                with self._serial_lock:
                    self._ser = ser

            try:
                with self._serial_lock:
                    ser = self._ser

                if ser is None:
                    continue

                line = ser.readline()

                if not line:
                    continue

                decoded = line.decode(
                    "utf-8",
                    errors="ignore",
                ).strip()

                if not decoded:
                    continue

                print(decoded)

                if decoded.startswith("@ACK"):
                    self._handle_ack(decoded)
                    continue

                if not decoded.startswith("@STATE"):
                    continue

                json_text = decoded[len("@STATE"):].strip()

                if not json_text:
                    continue

                try:
                    payload = json.loads(json_text)

                except json.JSONDecodeError as e:
                    print(f"[JSON ERROR] {e}")
                    continue

                if payload.get("type") != "snapshot":
                    continue

                parsed_state = self._parse_snapshot(
                    payload
                )

                self._q.put(
                    {
                        "type": "state",
                        "state": parsed_state,
                    }
                )

            except serial.SerialException as e:
                self._emit_status(
                    False,
                    self._port or "",
                    f"Serial desconectado: {e}",
                )

                self.close_serial()

                time.sleep(
                    self._reconnect_delay_s
                )

            except Exception as e:
                print(f"[SERIAL RECEIVER ERROR] {e}")
                time.sleep(0.05)

        self.close_serial()