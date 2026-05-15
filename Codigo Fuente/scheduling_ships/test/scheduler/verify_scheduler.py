#!/usr/bin/env python3
import argparse
import configparser
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Optional


PATROL_PRIORITY = 3

FLOW_NONE = "NONE"
DIR_LEFT_TO_RIGHT = "LEFT"
DIR_RIGHT_TO_LEFT = "RIGHT"

ENTER_RE = re.compile(r"CANAL:\s+barco\s+(\d+)\s+entra")
ARRIVAL_RE = re.compile(r"APP:\s+arribo del barco\s+(\d+)")
DONE_RE = re.compile(r"APP:\s+barco\s+(\d+)\s+finalizado")
TICK_RE = re.compile(r"TICK:\s+(\d+)")
REJECT_RE = re.compile(r"APP:\s+tarea rechazada\s+\(barco=(\d+)\)")


@dataclass
class Ship:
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
class FlowState:
    mode: str
    fairness_w: int
    sign_interval: int

    active_direction: str = FLOW_NONE
    last_direction: str = FLOW_NONE
    ships_inside: int = 0

    passed_left: int = 0
    passed_right: int = 0

    last_sign_switch_tick: int = 0


def read_config(path: Path):
    cp = configparser.ConfigParser()
    cp.read(path)

    policy = cp["global"]["policy"].upper()
    flow_mode = cp["flow"]["mode"].lower()

    fairness_w = cp["flow"].getint("fairness_w", fallback=2)
    sign_interval = cp["flow"].getint("sign_interval_ticks", fallback=5)
    ship_count = cp["global"].getint("ship_count")

    flow = FlowState(
        mode=flow_mode,
        fairness_w=fairness_w,
        sign_interval=sign_interval,
    )

    # En C, flow_control_configurar_modo_letrero() deja el letrero
    # inicialmente en DIR_LEFT_TO_RIGHT y last_sign_switch_tick = 0.
    if flow.mode == "letrero":
        flow.last_direction = DIR_LEFT_TO_RIGHT
        flow.last_sign_switch_tick = 0

    ships = {}

    for i in range(1, ship_count + 1):
        sec = f"ship{i}"

        ship = Ship(
            id=cp[sec].getint("id"),
            direction=cp[sec]["direction"].upper(),
            priority=cp[sec].getint("priority"),
            speed=cp[sec].getint("speed"),
            arrival=cp[sec].getint("arrival_time_ticks"),
            deadline=cp[sec].getint("deadline_ticks"),
            wcet=cp[sec].getint("wcet_ticks"),
            period=cp[sec].getint("period_ticks"),
        )

        ships[ship.id] = ship

    return policy, flow, ships


def parse_events(path: Path):
    events = []
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()

    current_tick = 0

    for line_no, line in enumerate(lines, start=1):
        m = TICK_RE.search(line)
        if m:
            current_tick = int(m.group(1))
            continue

        m = ARRIVAL_RE.search(line)
        if m:
            events.append(("ARRIVAL", int(m.group(1)), current_tick, line_no, line))
            continue

        m = ENTER_RE.search(line)
        if m:
            events.append(("ENTER", int(m.group(1)), current_tick, line_no, line))
            continue

        m = DONE_RE.search(line)
        if m:
            events.append(("DONE", int(m.group(1)), current_tick, line_no, line))
            continue

        m = REJECT_RE.search(line)
        if m:
            events.append(("REJECT", int(m.group(1)), current_tick, line_no, line))
            continue

    return events


def opposite_dir(direction: str) -> str:
    if direction == DIR_LEFT_TO_RIGHT:
        return DIR_RIGHT_TO_LEFT

    if direction == DIR_RIGHT_TO_LEFT:
        return DIR_LEFT_TO_RIGHT

    return FLOW_NONE


def waiting_by_dir(
    waiting: list[int],
    ships: dict[int, Ship],
    direction: str,
) -> list[int]:
    return [
        sid
        for sid in waiting
        if ships[sid].direction == direction
    ]


def active_patrol_direction(
    active: set[int],
    ships: dict[int, Ship],
) -> str:
    for sid in active:
        if ships[sid].is_patrol:
            return ships[sid].direction

    return FLOW_NONE


def best_patrol(
    ids: list[int],
    ships: dict[int, Ship],
) -> Optional[int]:
    patrols = [
        sid
        for sid in ids
        if ships[sid].is_patrol
    ]

    if not patrols:
        return None

    return sorted(
        patrols,
        key=lambda sid: (
            ships[sid].abs_deadline,
            ships[sid].arrival,
            sid,
        ),
    )[0]


def best_normal_by_scheduler(
    policy: str,
    ids: list[int],
    ships: dict[int, Ship],
) -> Optional[int]:
    if not ids:
        return None

    policy = policy.upper()

    if policy in ("FIFO", "FCFS", "RR"):
        return ids[0]

    if policy == "PRIORITY":
        return sorted(
            ids,
            key=lambda sid: (
                -ships[sid].priority,
                ships[sid].arrival,
                sid,
            ),
        )[0]

    if policy in ("SJF", "SRTN"):
        # En pc_sim actual, remaining_time inicial viene de canal_length.
        # Si todos tienen el mismo canal_length, SJF/SRTN empatan y se
        # comportan como orden estable de llegada.
        return ids[0]

    if policy == "EDF":
        return sorted(
            ids,
            key=lambda sid: (
                ships[sid].abs_deadline,
                ships[sid].arrival,
                sid,
            ),
        )[0]

    return ids[0]


def flow_count_for_dir(
    waiting: list[int],
    ships: dict[int, Ship],
    direction: str,
) -> int:
    return len([
        sid
        for sid in waiting
        if ships[sid].direction == direction
    ])


def current_block_count(
    flow: FlowState,
    direction: str,
) -> int:
    if direction == DIR_LEFT_TO_RIGHT:
        return flow.passed_left

    if direction == DIR_RIGHT_TO_LEFT:
        return flow.passed_right

    return 0


def reset_flow_block(flow: FlowState) -> None:
    flow.passed_left = 0
    flow.passed_right = 0


def update_sign_flow(
    flow: FlowState,
    now_tick: int,
) -> None:
    # En C, el letrero arranca LEFT en tick 0 cuando se configura.
    if flow.last_direction == FLOW_NONE:
        flow.last_direction = DIR_LEFT_TO_RIGHT
        flow.last_sign_switch_tick = 0

    interval = max(flow.sign_interval, 1)
    elapsed = now_tick - flow.last_sign_switch_tick

    if elapsed >= interval:
        flow.last_direction = opposite_dir(flow.last_direction)
        flow.last_sign_switch_tick = now_tick

def select_flow_direction(
    flow: FlowState,
    waiting: list[int],
    ships: dict[int, Ship],
    now_tick: int,
) -> str:
    left_waiting = flow_count_for_dir(
        waiting,
        ships,
        DIR_LEFT_TO_RIGHT,
    )

    right_waiting = flow_count_for_dir(
        waiting,
        ships,
        DIR_RIGHT_TO_LEFT,
    )

    if left_waiting == 0 and right_waiting == 0:
        return FLOW_NONE

    if flow.mode == "tico":
        if flow.ships_inside > 0 and flow.active_direction != FLOW_NONE:
            return flow.active_direction

        if left_waiting > 0:
            flow.active_direction = DIR_LEFT_TO_RIGHT
            return DIR_LEFT_TO_RIGHT

        if right_waiting > 0:
            flow.active_direction = DIR_RIGHT_TO_LEFT
            return DIR_RIGHT_TO_LEFT

        return FLOW_NONE

    if flow.mode == "letrero":
        update_sign_flow(flow, now_tick)

        if flow.ships_inside > 0 and flow.active_direction != FLOW_NONE:
            if flow.active_direction == flow.last_direction:
                return flow.active_direction

            return FLOW_NONE

        if flow.last_direction == DIR_LEFT_TO_RIGHT and left_waiting > 0:
            flow.active_direction = DIR_LEFT_TO_RIGHT
            return DIR_LEFT_TO_RIGHT

        if flow.last_direction == DIR_RIGHT_TO_LEFT and right_waiting > 0:
            flow.active_direction = DIR_RIGHT_TO_LEFT
            return DIR_RIGHT_TO_LEFT

        return FLOW_NONE

    if flow.mode == "equidad":
        w = max(flow.fairness_w, 1)

        if flow.ships_inside > 0 and flow.active_direction != FLOW_NONE:
            direction = flow.active_direction
            other = opposite_dir(direction)

            same_waiting = (
                left_waiting
                if direction == DIR_LEFT_TO_RIGHT
                else right_waiting
            )

            other_waiting = (
                right_waiting
                if other == DIR_RIGHT_TO_LEFT
                else left_waiting
            )

            if same_waiting == 0:
                return FLOW_NONE

            if current_block_count(flow, direction) >= w:
                if other_waiting > 0:
                    return FLOW_NONE

                reset_flow_block(flow)

            return direction

        if left_waiting > 0 and right_waiting == 0:
            return DIR_LEFT_TO_RIGHT

        if right_waiting > 0 and left_waiting == 0:
            return DIR_RIGHT_TO_LEFT

        if flow.last_direction == FLOW_NONE:
            return DIR_LEFT_TO_RIGHT

        if flow.last_direction == DIR_LEFT_TO_RIGHT:
            if flow.passed_left < w:
                return DIR_LEFT_TO_RIGHT

            return DIR_RIGHT_TO_LEFT

        if flow.last_direction == DIR_RIGHT_TO_LEFT:
            if flow.passed_right < w:
                return DIR_RIGHT_TO_LEFT

            return DIR_LEFT_TO_RIGHT

        return DIR_LEFT_TO_RIGHT

    return FLOW_NONE


def expected_next_entry(
    policy: str,
    flow: FlowState,
    waiting: list[int],
    active: set[int],
    ships: dict[int, Ship],
    now_tick: int,
) -> Optional[int]:
    active_patrol_dir = active_patrol_direction(active, ships)

    # 1. Patrulla activa: domina RTO.
    if active_patrol_dir != FLOW_NONE:
        candidates = waiting_by_dir(
            waiting,
            ships,
            active_patrol_dir,
        )

        opposite = opposite_dir(active_patrol_dir)

        opposite_has_patrol = (
            best_patrol(
                waiting_by_dir(waiting, ships, opposite),
                ships,
            )
            is not None
        )

        if opposite_has_patrol:
            return best_patrol(candidates, ships)

        patrol = best_patrol(candidates, ships)

        if patrol is not None:
            return patrol

        return best_normal_by_scheduler(policy, candidates, ships)

    # 2. Patrulla esperando sin patrulla activa.
    all_patrol = best_patrol(waiting, ships)

    if all_patrol is not None:
        if active:
            return None

        return all_patrol

    # 3. Flujo normal.
    direction = select_flow_direction(
        flow,
        waiting,
        ships,
        now_tick,
    )

    if direction == FLOW_NONE:
        return None

    candidates = waiting_by_dir(waiting, ships, direction)

    if not candidates:
        return None

    return best_normal_by_scheduler(policy, candidates, ships)


def on_enter(
    flow: FlowState,
    ship: Ship,
) -> None:
    direction = ship.direction

    if flow.active_direction == FLOW_NONE:
        flow.active_direction = direction

    if flow.last_direction != direction:
        flow.last_direction = direction
        reset_flow_block(flow)

    if direction == DIR_LEFT_TO_RIGHT:
        flow.passed_left += 1
    elif direction == DIR_RIGHT_TO_LEFT:
        flow.passed_right += 1

    flow.ships_inside += 1


def on_exit(flow: FlowState) -> None:
    if flow.ships_inside > 0:
        flow.ships_inside -= 1

    if flow.ships_inside == 0:
        flow.active_direction = FLOW_NONE


def verify(
    policy: str,
    flow: FlowState,
    ships: dict[int, Ship],
    events: list[tuple],
):
    waiting: list[int] = []
    active: set[int] = set()

    entered: list[int] = []
    finished: list[int] = []
    rejected: set[int] = set()

    errors = []

    for event_type, sid, now_tick, line_no, line in events:
        if sid not in ships:
            errors.append(
                f"L{line_no}: barco {sid} no existe en config"
            )
            continue

        if event_type == "ARRIVAL":
            if (
                sid not in waiting
                and sid not in active
                and sid not in finished
                and sid not in rejected
            ):
                waiting.append(sid)

        elif event_type == "ENTER":
            expected = expected_next_entry(
                policy,
                flow,
                waiting,
                active,
                ships,
                now_tick,
            )

            if expected is None:
                errors.append(
                    f"L{line_no}: entró barco {sid}, "
                    "pero el modelo esperaba que no entrara nadie"
                )
            elif expected != sid:
                errors.append(
                    f"L{line_no}: entró barco {sid}, "
                    f"esperado {expected}. Línea: {line}"
                )

            if sid in waiting:
                waiting.remove(sid)

            active.add(sid)
            entered.append(sid)

            on_enter(flow, ships[sid])

        elif event_type == "DONE":
            if sid in active:
                active.remove(sid)

            if sid not in finished:
                finished.append(sid)

            on_exit(flow)

        elif event_type == "REJECT":
            if sid in waiting:
                waiting.remove(sid)

            if sid in active:
                errors.append(
                    f"L{line_no}: barco {sid} fue rechazado "
                    "pero estaba activo"
                )

            rejected.add(sid)

    configured = set(ships.keys())
    entered_set = set(entered)
    finished_set = set(finished)

    terminal_set = finished_set | rejected

    missing_entries = configured - entered_set - rejected
    missing_finish = configured - terminal_set

    if missing_entries:
        errors.append(
            f"Barcos que nunca entraron: {sorted(missing_entries)}"
        )

    if missing_finish:
        errors.append(
            f"Barcos que nunca finalizaron ni fueron rechazados: "
            f"{sorted(missing_finish)}"
        )

    return errors, entered, finished, rejected


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True)
    parser.add_argument("--log", required=True)
    parser.add_argument("--report", required=True)
    args = parser.parse_args()

    config_path = Path(args.config)
    log_path = Path(args.log)
    report_path = Path(args.report)

    policy, flow, ships = read_config(config_path)
    events = parse_events(log_path)

    errors, entered, finished, rejected = verify(
        policy,
        flow,
        ships,
        events,
    )

    status = "CORRECTO" if not errors else "INCORRECTO"

    lines = []
    lines.append(f"TEST: {config_path.stem}")
    lines.append(f"POLICY: {policy}")
    lines.append(f"FLOW: {flow.mode}")
    lines.append(f"STATUS: {status}")
    lines.append("")
    lines.append(f"ENTERED:  {entered}")
    lines.append(f"FINISHED: {finished}")
    lines.append(f"REJECTED: {sorted(rejected)}")
    lines.append("")

    if errors:
        lines.append("ERRORES:")
        for err in errors:
            lines.append(f"- {err}")
        lines.append("")

    lines.append("NOTAS:")
    lines.append(
        "- Las patrullas priority=3 tienen prioridad sobre "
        "flow_control y scheduler normal."
    )
    lines.append(
        "- RR se valida por orden de admisión, no por preempción "
        "interna del canal."
    )
    lines.append(
        "- SJF/SRTN en pc_sim se validan según la implementación actual: "
        "remaining_time inicial viene de canal_length."
    )
    lines.append(
        "- Letrero se valida usando TICK real del log y "
        "sign_interval_ticks del INI."
    )
    lines.append(
        "- Las tareas rechazadas por EDF se consideran terminales "
        "si aparece el log APP: tarea rechazada."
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