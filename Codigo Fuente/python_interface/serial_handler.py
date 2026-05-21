import json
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

        self._stop_event = stop_event

        self._port = port

        self._baud = baud

        self._reconnect_delay_s = reconnect_delay_s

    # STATUS MESSAGES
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

    # OPEN SERIAL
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
                timeout=0.25,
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

    # PARSE SNAPSHOT
    def _parse_snapshot(
        self,
        payload: dict,
    ) -> dict:

        queues = payload.get("queues", {})

        canal = payload.get("canal", {})

        state = {

            # GENERAL
            "seq": payload.get("seq", 0),

            "intr": payload.get("intrusion", 0),

            # QUEUES
            "ledL": queues.get(
                "leftPriorities",
                [0, 0, 0, 0],
            ),

            "ledR": queues.get(
                "rightPriorities",
                [0, 0, 0, 0],
            ),

            # CANAL
            "canLen": canal.get(
                "positionCount",
                128,
            ),

            "canDir": canal.get(
                "activeDirection",
                0,
            ),

            # SHIPS
            "ships": canal.get(
                "ships",
                [],
            ),
        }

        return state

    # MAIN THREAD LOOP
    def run(self) -> None:

        ser: Optional[serial.Serial] = None

        while not self._stop_event.is_set():

            # OPEN SERIAL IF NEEDED
            if ser is None or not ser.is_open:

                ser = self._open_serial()

                if not ser:

                    time.sleep(
                        self._reconnect_delay_s
                    )

                    continue

            # READ SERIAL
            try:

                line = ser.readline()

                if not line:
                    continue

                try:

                    decoded = line.decode(
                        "utf-8",
                        errors="ignore",
                    ).strip()

                except UnicodeDecodeError:
                    continue

                # DEBUG SERIAL OUTPUT
                print(decoded)

                # ONLY PROCESS @STATE
                if not decoded.startswith("@STATE"):
                    continue

                # REMOVE PREFIX
                json_text = decoded[len("@STATE"):].strip()

                if not json_text:
                    continue

                # PARSE JSON
                try:

                    payload = json.loads(json_text)

                except json.JSONDecodeError as e:

                    print(
                        f"[JSON ERROR] {e}"
                    )

                    continue

                # VALIDATE SNAPSHOT TYPE
                if payload.get("type") != "snapshot":
                    continue

                # CONVERT TO GUI STATE
                parsed_state = self._parse_snapshot(
                    payload
                )

                # SEND TO GUI
                self._q.put(
                    {
                        "type": "state",
                        "state": parsed_state,
                    }
                )

            # SERIAL ERROR
            except serial.SerialException as e:

                self._emit_status(
                    False,
                    "",
                    f"Serial desconectado: {e}",
                )

                try:

                    ser.close()

                except Exception:
                    pass

                ser = None

                time.sleep(
                    self._reconnect_delay_s
                )

            # OTHER ERROR
            except Exception as e:

                print(
                    f"[SERIAL RECEIVER ERROR] {e}"
                )

                time.sleep(0.05)

        # CLEANUP
        if ser:

            try:
                ser.close()
            except Exception:
                pass