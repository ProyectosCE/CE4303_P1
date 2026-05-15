#!/usr/bin/env python3
import argparse
import configparser
import math
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Optional


PATROL_PRIORITY = 3

FLOW_NONE = "NONE"
DIR_LEFT_TO_RIGHT = "LEFT"
DIR_RIGHT_TO_LEFT = "RIGHT"

DIR_INT_TO_NAME = {
    0: DIR_LEFT_TO_RIGHT,
    1: DIR_RIGHT_TO_LEFT,
}

TICK_RE = re.compile(r"TICK:\s+(\d+)")
ARRIVAL_RE = re.compile(r"APP:\s+arribo del barco\s+(\d+)")
DONE_RE = re.compile(r"APP:\s+barco\s+(\d+)\s+finalizado")
REJECT_RE = re.compile(r"APP:\s+tarea rechazada\s+\(barco=(\d+)\)")

ENTER_NEW_RE = re.compile(
    r"CANAL_ENTER_NEW:\s+tick=(-?\d+)\s+barco=(\d+)\s+pos=(-?\d+)\s+dir=(-?\d+)"
)

RESTORE_RE = re.compile(
    r"CTX_RESTORE:\s+tick=(-?\d+)\s+barco=(\d+)\s+pos=(-?\d+)\s+dir=(-?\d+)"
)

CTX_SAVE_RE = re.compile(
    r"CTX_SAVE:\s+tick=(-?\d+)\s+barco=(\d+)\s+pos=(-?\d+)\s+reason=([A-Z0-9_]+)"
)

PREEMPT_RE = re.compile(
    r"PREEMPT:\s+tick=(-?\d+)\s+barco=(\d+)\s+reason=([A-Z0-9_]+)"
)

MOVE_RE = re.compile(
    r"MOVE:\s+barco=(\d+)\s+from=(-?\d+)\s+to=(-?\d+)"
)

OLD_ENTER_RE = re.compile(
    r"CANAL:\s+barco\s+(\d+)\s+entra"
)


@dataclass
class Ship:
    index: int
    id: int
    direction: str
    priority: int
    speed: int
    arrival: int
    deadline: int
    wcet: int
    period: int

    @property
    def is_patrol(self) -> bool:
        return self.priority == PATROL_PRIORITY

    @property
    def abs_deadline(self) -> int:
        return self.arrival + self.deadline


@dataclass
class Event:
    kind: str
    sid: int
    tick: int
    line_no: int
    line: str
    pos: Optional[int] = None
    direction: Optional[str] = None
    reason: Optional[str] = None


def read_config(path: Path):
    cp = configparser.ConfigParser()
    cp.read(path)

    policy = cp["global"]["policy"].upper()
    flow_mode = cp["flow"]["mode"].lower()
    canal_length = cp["global"].getint("canal_length", fallback=30)

    ship_count = cp["global"].getint("ship_count")

    ships: dict[int, Ship] = {}

    for i in range(1, ship_count + 1):
        sec = f"ship{i}"

        s = Ship(
            index=i,
            id=cp[sec].getint("id"),
            direction=cp[sec]["direction"].upper(),
            priority=cp[sec].getint("priority"),
            speed=cp[sec].getint("speed"),
            arrival=cp[sec].getint("arrival_time_ticks"),
            deadline=cp[sec].getint("deadline_ticks"),
            wcet=cp[sec].getint("wcet_ticks"),
            period=cp[sec].getint("period_ticks"),
        )

        ships[s.id] = s

    return policy, flow_mode, canal_length, ships


def parse_events(path: Path) -> list[Event]:
    events: list[Event] = []
    current_tick = 0

    lines = path.read_text(
        encoding="utf-8",
        errors="replace",
    ).splitlines()

    for line_no, line in enumerate(lines, start=1):
        m = TICK_RE.search(line)
        if m:
            current_tick = int(m.group(1))
            continue

        m = ARRIVAL_RE.search(line)
        if m:
            events.append(
                Event("ARRIVAL", int(m.group(1)), current_tick, line_no, line)
            )
            continue

        m = ENTER_NEW_RE.search(line)
        if m:
            tick = int(m.group(1))
            sid = int(m.group(2))
            pos = int(m.group(3))
            direction = DIR_INT_TO_NAME.get(int(m.group(4)), FLOW_NONE)
            events.append(
                Event("ENTER_NEW", sid, tick, line_no, line, pos, direction)
            )
            continue

        m = RESTORE_RE.search(line)
        if m:
            tick = int(m.group(1))
            sid = int(m.group(2))
            pos = int(m.group(3))
            direction = DIR_INT_TO_NAME.get(int(m.group(4)), FLOW_NONE)
            events.append(
                Event("RESTORE", sid, tick, line_no, line, pos, direction)
            )
            continue

        m = CTX_SAVE_RE.search(line)
        if m:
            tick = int(m.group(1))
            sid = int(m.group(2))
            pos = int(m.group(3))
            reason = m.group(4)
            events.append(
                Event("CTX_SAVE", sid, tick, line_no, line, pos, reason=reason)
            )
            continue

        m = PREEMPT_RE.search(line)
        if m:
            tick = int(m.group(1))
            sid = int(m.group(2))
            reason = m.group(3)
            events.append(
                Event("PREEMPT", sid, tick, line_no, line, reason=reason)
            )
            continue

        m = MOVE_RE.search(line)
        if m:
            sid = int(m.group(1))
            src = int(m.group(2))
            dst = int(m.group(3))
            events.append(
                Event("MOVE", sid, current_tick, line_no, line, pos=dst, reason=str(src))
            )
            continue

        m = DONE_RE.search(line)
        if m:
            events.append(
                Event("DONE", int(m.group(1)), current_tick, line_no, line)
            )
            continue

        m = REJECT_RE.search(line)
        if m:
            events.append(
                Event("REJECT", int(m.group(1)), current_tick, line_no, line)
            )
            continue

        m = OLD_ENTER_RE.search(line)
        if m:
            events.append(
                Event("ENTER_NEW", int(m.group(1)), current_tick, line_no, line)
            )
            continue

    return events


def ceil_div(a: int, b: int) -> int:
    if b <= 0:
        b = 1
    if a <= 0:
        return 0
    return (a + b - 1) // b


def estimated_total_ticks(ship: Ship, canal_length: int) -> int:
    speed = ship.speed if ship.speed > 0 else 1
    return ceil_div(canal_length, speed)


def edf_c(ship: Ship, canal_length: int) -> int:
    if ship.wcet > 0:
        return ship.wcet
    return estimated_total_ticks(ship, canal_length)


def expected_fcfs_order(ships: dict[int, Ship]) -> list[int]:
    return [
        s.id
        for s in sorted(
            ships.values(),
            key=lambda s: (s.arrival, s.index, s.id),
        )
    ]


def expected_sjf_order(
    ships: dict[int, Ship],
    canal_length: int,
) -> list[int]:
    return [
        s.id
        for s in sorted(
            ships.values(),
            key=lambda s: (
                estimated_total_ticks(s, canal_length),
                s.arrival,
                s.index,
                s.id,
            ),
        )
    ]


def expected_edf_first_order(ships: dict[int, Ship]) -> list[int]:
    return [
        s.id
        for s in sorted(
            ships.values(),
            key=lambda s: (
                s.abs_deadline,
                s.arrival,
                s.index,
                s.id,
            ),
        )
    ]


def verify_basic_state(
    policy: str,
    ships: dict[int, Ship],
    events: list[Event],
):
    errors: list[str] = []

    waiting: set[int] = set()
    active: set[int] = set()
    saved: set[int] = set()
    finished: set[int] = set()
    rejected: set[int] = set()

    positions: dict[int, int] = {}
    entered_new: list[int] = []
    dispatched: list[int] = []
    restored: list[int] = []
    preempt_reasons: list[str] = []
    preempt_events: list[Event] = []
    dispatch_count_by_tick: dict[int, int] = {}

    for ev in events:
        if ev.sid not in ships:
            errors.append(
                f"L{ev.line_no}: barco {ev.sid} no existe en config"
            )
            continue

        if ev.kind == "ARRIVAL":
            if (
                ev.sid not in active
                and ev.sid not in finished
                and ev.sid not in rejected
            ):
                waiting.add(ev.sid)

        elif ev.kind in ("ENTER_NEW", "RESTORE"):
            if ev.kind == "RESTORE" and ev.sid not in saved:
                errors.append(
                    f"L{ev.line_no}: CTX_RESTORE de barco {ev.sid}, "
                    "pero no estaba suspendido"
                )

            if ev.sid in active:
                errors.append(
                    f"L{ev.line_no}: barco {ev.sid} entró/restauró "
                    "pero ya estaba activo"
                )

            if ev.direction is not None and ev.direction != FLOW_NONE:
                expected_dir = ships[ev.sid].direction
                if ev.direction != expected_dir:
                    errors.append(
                        f"L{ev.line_no}: barco {ev.sid} entró con dir={ev.direction}, "
                        f"pero config dice {expected_dir}"
                    )

            if ev.pos is not None:
                for other, pos in positions.items():
                    if other != ev.sid and pos == ev.pos:
                        errors.append(
                            f"L{ev.line_no}: colisión en pos={ev.pos}; "
                            f"barco {ev.sid} y barco {other}"
                        )

                positions[ev.sid] = ev.pos

            waiting.discard(ev.sid)
            saved.discard(ev.sid)
            active.add(ev.sid)

            dispatched.append(ev.sid)
            dispatch_count_by_tick[ev.tick] = (
                dispatch_count_by_tick.get(ev.tick, 0) + 1
            )

            if ev.kind == "ENTER_NEW":
                entered_new.append(ev.sid)
            else:
                restored.append(ev.sid)

        elif ev.kind == "MOVE":
            if ev.sid not in active:
                errors.append(
                    f"L{ev.line_no}: MOVE de barco {ev.sid}, "
                    "pero no estaba activo"
                )
                continue

            src = int(ev.reason) if ev.reason is not None else None
            dst = ev.pos

            if src is not None and ev.sid in positions:
                if positions[ev.sid] != src:
                    errors.append(
                        f"L{ev.line_no}: MOVE barco {ev.sid} from={src}, "
                        f"pero el verificador lo tenía en {positions[ev.sid]}"
                    )

            if dst is not None:
                for other, pos in positions.items():
                    if other != ev.sid and pos == dst:
                        errors.append(
                            f"L{ev.line_no}: MOVE causaría colisión en pos={dst}; "
                            f"barco {ev.sid} y barco {other}"
                        )

                positions[ev.sid] = dst

        elif ev.kind == "PREEMPT":
            preempt_reasons.append(ev.reason or "")
            preempt_events.append(ev)

        elif ev.kind == "CTX_SAVE":
            if ev.sid not in active:
                errors.append(
                    f"L{ev.line_no}: CTX_SAVE de barco {ev.sid}, "
                    "pero no estaba activo"
                )

            active.discard(ev.sid)
            positions.pop(ev.sid, None)
            saved.add(ev.sid)
            waiting.add(ev.sid)

        elif ev.kind == "DONE":
            active.discard(ev.sid)
            saved.discard(ev.sid)
            waiting.discard(ev.sid)
            positions.pop(ev.sid, None)
            finished.add(ev.sid)

        elif ev.kind == "REJECT":
            if ev.sid in active:
                errors.append(
                    f"L{ev.line_no}: barco {ev.sid} fue rechazado "
                    "pero estaba activo"
                )

            waiting.discard(ev.sid)
            saved.discard(ev.sid)
            rejected.add(ev.sid)

    configured = set(ships.keys())
    terminal = finished | rejected

    missing_terminal = configured - terminal
    if missing_terminal:
        errors.append(
            f"Barcos que nunca finalizaron ni fueron rechazados: "
            f"{sorted(missing_terminal)}"
        )

    missing_entry = configured - set(entered_new) - rejected
    if missing_entry:
        errors.append(
            f"Barcos que nunca tuvieron CANAL_ENTER_NEW: {sorted(missing_entry)}"
        )

    if policy == "RR":
        repeated = {
            tick: count
            for tick, count in dispatch_count_by_tick.items()
            if count > 1
        }

        if repeated:
            errors.append(
                "RR hizo más de un dispatch/restauración en el mismo tick: "
                f"{repeated}"
            )

    return {
        "errors": errors,
        "entered_new": entered_new,
        "dispatched": dispatched,
        "restored": restored,
        "finished": list(finished),
        "rejected": rejected,
        "preempt_reasons": preempt_reasons,
        "preempt_events": preempt_events,
    }


def verify_policy_specific(
    test_name: str,
    policy: str,
    canal_length: int,
    ships: dict[int, Ship],
    state: dict,
) -> list[str]:
    errors: list[str] = []

    entered_new: list[int] = state["entered_new"]
    preempt_reasons: list[str] = state["preempt_reasons"]
    rejected: set[int] = state["rejected"]

    if "fcfs_order" in test_name:
        expected = expected_fcfs_order(ships)
        if entered_new != expected:
            errors.append(
                f"FCFS_ORDER incorrecto. Esperado {expected}, obtenido {entered_new}"
            )

        unexpected_preempt = [
            r for r in preempt_reasons
            if r not in ("",)
        ]
        if unexpected_preempt:
            errors.append(
                f"FCFS no debe preemptar, pero hubo: {unexpected_preempt}"
            )

    if "sjf_order" in test_name:
        expected = expected_sjf_order(ships, canal_length)
        if entered_new != expected:
            errors.append(
                f"SJF_ORDER incorrecto. Esperado {expected}, obtenido {entered_new}"
            )

        sjf_preempt = [
            r for r in preempt_reasons
            if r.startswith("SJF")
        ]
        if sjf_preempt:
            errors.append(
                f"SJF no apropiativo no debe preemptar: {sjf_preempt}"
            )

    if "rr_quantum" in test_name:
        rr_preempt = [
            r for r in preempt_reasons
            if r == "RR_QUANTUM"
        ]
        if not rr_preempt:
            errors.append(
                "RR_QUANTUM no apareció; no se validó apropiación RR"
            )

    if "priority_preempt" in test_name:
        priority_preempt = [
            r for r in preempt_reasons
            if r.startswith("PRIORITY")
        ]
        if not priority_preempt:
            errors.append(
                "No apareció PREEMPT PRIORITY_POS/PRIORITY_CAPACITY"
            )

    if "srtn_preempt" in test_name:
        srtn_preempt = [
            r for r in preempt_reasons
            if r.startswith("SRTN")
        ]
        if not srtn_preempt:
            errors.append(
                "No apareció PREEMPT SRTN_POS/SRTN_CAPACITY"
            )

    if "edf_preempt" in test_name:
        edf_preempt = [
            r for r in preempt_reasons
            if r.startswith("EDF")
        ]
        if not edf_preempt:
            errors.append(
                "No apareció PREEMPT EDF_POS/EDF_CAPACITY"
            )

        accepted_or_rejected = set(ships.keys())
        if rejected - accepted_or_rejected:
            errors.append(
                f"EDF rechazó barcos desconocidos: {sorted(rejected - accepted_or_rejected)}"
            )

    if "hybrid_patrol" in test_name:
        patrol_ids = sorted(
            sid for sid, s in ships.items()
            if s.is_patrol
        )

        missing_patrol = [
            sid for sid in patrol_ids
            if sid not in entered_new and sid not in rejected
        ]

        if missing_patrol:
            errors.append(
                f"Patrullas que nunca entraron ni fueron rechazadas: {missing_patrol}"
            )

    return errors


def verify_edf_utilization(
    policy: str,
    canal_length: int,
    ships: dict[int, Ship],
) -> list[str]:
    errors: list[str] = []

    if policy != "EDF":
        return errors

    util_ppm = 0

    for s in ships.values():
        c = edf_c(s, canal_length)
        t = s.period if s.period > 0 else s.deadline

        if t <= 0:
            errors.append(
                f"EDF: barco {s.id} tiene periodo/deadline inválido"
            )
            continue

        util_ppm += math.ceil((c * 1_000_000) / t)

    # No es error que sea > 1 si el programa rechaza tareas.
    # Solo se reporta como nota en el informe.
    return errors


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True)
    parser.add_argument("--log", required=True)
    parser.add_argument("--report", required=True)
    args = parser.parse_args()

    config_path = Path(args.config)
    log_path = Path(args.log)
    report_path = Path(args.report)

    policy, flow_mode, canal_length, ships = read_config(config_path)
    events = parse_events(log_path)

    state = verify_basic_state(
        policy,
        ships,
        events,
    )

    errors = list(state["errors"])

    errors.extend(
        verify_policy_specific(
            config_path.stem,
            policy,
            canal_length,
            ships,
            state,
        )
    )

    errors.extend(
        verify_edf_utilization(
            policy,
            canal_length,
            ships,
        )
    )

    status = "CORRECTO" if not errors else "INCORRECTO"

    lines: list[str] = []
    lines.append(f"TEST: {config_path.stem}")
    lines.append(f"POLICY: {policy}")
    lines.append(f"FLOW: {flow_mode}")
    lines.append(f"STATUS: {status}")
    lines.append("")
    lines.append(f"ENTER_NEW:  {state['entered_new']}")
    lines.append(f"DISPATCHED: {state['dispatched']}")
    lines.append(f"RESTORED:   {state['restored']}")
    lines.append(f"FINISHED:   {sorted(state['finished'])}")
    lines.append(f"REJECTED:   {sorted(state['rejected'])}")
    lines.append(f"PREEMPT:    {state['preempt_reasons']}")
    lines.append("")

    if errors:
        lines.append("ERRORES:")
        for err in errors:
            lines.append(f"- {err}")
        lines.append("")

    lines.append("NOTAS:")
    lines.append(
        "- El verificador entiende CANAL_ENTER_NEW, CTX_RESTORE, "
        "CTX_SAVE, PREEMPT y MOVE."
    )
    lines.append(
        "- FCFS y SJF se validan como no apropiativos."
    )
    lines.append(
        "- RR se valida con máximo un dispatch/restauración por tick "
        "y presencia de RR_QUANTUM."
    )
    lines.append(
        "- PRIORITY, SRTN y EDF se validan como apropiativos por razón "
        "de PREEMPT."
    )
    lines.append(
        "- Las patrullas priority=3 se tratan como ruta RTO/HARD especial."
    )
    lines.append(
        "- Las tareas rechazadas por EDF se consideran terminales."
    )

    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(
        "\n".join(lines),
        encoding="utf-8",
    )

    print(f"{config_path.stem}: {status}")

    if errors:
        raise SystemExit(1)


if __name__ == "__main__":
    main()