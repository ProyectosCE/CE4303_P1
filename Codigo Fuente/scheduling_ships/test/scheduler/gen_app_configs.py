#!/usr/bin/env python3
from pathlib import Path
import argparse
import itertools

POLICIES = [
    ("fcfs", "FIFO"),
    ("rr", "RR"),
    ("priority", "PRIORITY"),
    ("sjf", "SJF"),
    ("srtn", "SRTN"),
    ("edf", "EDF"),
]

FLOWS = [
    ("tico", "tico"),
    ("equidad", "equidad"),
    ("letrero", "letrero"),
]

NORMAL_SHIPS = [
    {
        "id": 1,
        "direction": "LEFT",
        "priority": 2,
        "speed": 14,
        "arrival_time_ticks": 0,
        "deadline_ticks": 50,
        "wcet_ticks": 10,
        "period_ticks": 50,
    },
    {
        "id": 2,
        "direction": "RIGHT",
        "priority": 1,
        "speed": 8,
        "arrival_time_ticks": 0,
        "deadline_ticks": 40,
        "wcet_ticks": 10,
        "period_ticks": 40,
    },
    {
        "id": 3,
        "direction": "LEFT",
        "priority": 2,
        "speed": 14,
        "arrival_time_ticks": 2,
        "deadline_ticks": 30,
        "wcet_ticks": 10,
        "period_ticks": 30,
    },
    {
        "id": 4,
        "direction": "RIGHT",
        "priority": 2,
        "speed": 14,
        "arrival_time_ticks": 3,
        "deadline_ticks": 60,
        "wcet_ticks": 10,
        "period_ticks": 60,
    },
]

HYBRID_PATROL_SHIPS = [
    {
        "id": 1,
        "direction": "LEFT",
        "priority": 2,
        "speed": 14,
        "arrival_time_ticks": 0,
        "deadline_ticks": 50,
        "wcet_ticks": 10,
        "period_ticks": 50,
    },
    {
        "id": 2,
        "direction": "RIGHT",
        "priority": 1,
        "speed": 8,
        "arrival_time_ticks": 0,
        "deadline_ticks": 40,
        "wcet_ticks": 10,
        "period_ticks": 40,
    },
    {
        "id": 3,
        "direction": "LEFT",
        "priority": 3,
        "speed": 20,
        "arrival_time_ticks": 2,
        "deadline_ticks": 20,
        "wcet_ticks": 10,
        "period_ticks": 20,
    },
    {
        "id": 4,
        "direction": "RIGHT",
        "priority": 2,
        "speed": 14,
        "arrival_time_ticks": 3,
        "deadline_ticks": 60,
        "wcet_ticks": 10,
        "period_ticks": 60,
    },
    {
        "id": 5,
        "direction": "LEFT",
        "priority": 1,
        "speed": 8,
        "arrival_time_ticks": 4,
        "deadline_ticks": 70,
        "wcet_ticks": 10,
        "period_ticks": 70,
    },
    {
        "id": 6,
        "direction": "RIGHT",
        "priority": 3,
        "speed": 20,
        "arrival_time_ticks": 5,
        "deadline_ticks": 25,
        "wcet_ticks": 10,
        "period_ticks": 25,
    },
]


def render_config(
    policy: str,
    flow: str,
    ships: list[dict],
    test_name: str,
) -> str:
    lines = []

    lines.append("; Auto-generated Linux scheduler/flow test")
    lines.append(f"; test_name={test_name}")
    lines.append("")
    lines.append("[global]")
    lines.append("canal_length=100")
    lines.append("tick_delay_ms=1")
    lines.append(f"policy={policy}")
    lines.append(f"ship_count={len(ships)}")
    lines.append("")
    lines.append("[scheduler]")
    lines.append("rr_quantum_ticks=3")
    lines.append("")
    lines.append("[flow]")
    lines.append(f"mode={flow}")
    lines.append("fairness_w=2")
    lines.append("sign_interval_ticks=5")
    lines.append("")

    for idx, ship in enumerate(ships, start=1):
        lines.append(f"[ship{idx}]")
        lines.append(f"id={ship['id']}")
        lines.append(f"direction={ship['direction']}")
        lines.append(f"priority={ship['priority']}")
        lines.append(f"speed={ship['speed']}")
        lines.append(f"arrival_time_ticks={ship['arrival_time_ticks']}")
        lines.append(f"deadline_ticks={ship['deadline_ticks']}")
        lines.append(f"wcet_ticks={ship['wcet_ticks']}")
        lines.append(f"period_ticks={ship['period_ticks']}")
        lines.append("")

    return "\n".join(lines)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out-dir", required=True)
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    scenarios = [
        ("normal", NORMAL_SHIPS),
        ("hybrid_patrol", HYBRID_PATROL_SHIPS),
    ]

    for (policy_name, policy), (flow_name, flow), (scenario_name, ships) in itertools.product(
        POLICIES,
        FLOWS,
        scenarios,
    ):
        test_name = f"{policy_name}_{flow_name}_{scenario_name}"
        text = render_config(
            policy=policy,
            flow=flow,
            ships=ships,
            test_name=test_name,
        )
        (out_dir / f"{test_name}.ini").write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()