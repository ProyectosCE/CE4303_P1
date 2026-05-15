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


def ship(
    sid: int,
    direction: str,
    priority: int,
    speed: int,
    arrival: int,
    deadline: int,
    wcet: int = 0,
    period: int = 0,
) -> dict:
    return {
        "id": sid,
        "direction": direction,
        "priority": priority,
        "speed": speed,
        "arrival_time_ticks": arrival,
        "deadline_ticks": deadline,
        "wcet_ticks": wcet,
        "period_ticks": period,
    }


COMMON_NORMAL = [
    ship(1, "LEFT", 2, 14, 0, 50, 2, 50),
    ship(2, "RIGHT", 1, 8, 0, 40, 2, 40),
    ship(3, "LEFT", 2, 14, 2, 30, 2, 30),
    ship(4, "RIGHT", 2, 14, 3, 60, 2, 60),
]

HYBRID_PATROL = [
    ship(1, "LEFT", 2, 14, 0, 50, 2, 50),
    ship(2, "RIGHT", 1, 8, 0, 40, 2, 40),
    ship(3, "LEFT", 3, 20, 2, 20, 1, 20),
    ship(4, "RIGHT", 2, 14, 3, 60, 2, 60),
    ship(5, "LEFT", 1, 8, 4, 70, 2, 70),
    ship(6, "RIGHT", 3, 20, 5, 25, 1, 25),
]

FCFS_ORDER = [
    ship(1, "LEFT", 1, 4, 0, 100),
    ship(2, "LEFT", 2, 20, 0, 100),
    ship(3, "LEFT", 1, 8, 1, 100),
    ship(4, "LEFT", 2, 14, 2, 100),
    ship(5, "LEFT", 1, 6, 3, 100),
    ship(6, "LEFT", 2, 10, 4, 100),
    ship(7, "LEFT", 1, 20, 5, 100),
    ship(8, "LEFT", 2, 14, 6, 100),
]

RR_QUANTUM = [
    ship(1, "LEFT", 2, 14, 0, 80),
    ship(2, "LEFT", 2, 14, 0, 80),
    ship(3, "LEFT", 2, 14, 2, 80),
    ship(4, "LEFT", 2, 14, 3, 80),
]

PRIORITY_PREEMPT = [
    ship(1, "LEFT", 1, 8, 0, 80),
    ship(2, "LEFT", 1, 8, 0, 80),
    ship(3, "LEFT", 1, 8, 1, 80),
    ship(4, "LEFT", 1, 8, 1, 80),
    ship(5, "LEFT", 2, 14, 2, 60),
    ship(6, "LEFT", 1, 8, 2, 80),
    ship(7, "LEFT", 1, 8, 3, 80),
    ship(8, "LEFT", 1, 8, 3, 80),
    ship(9, "LEFT", 2, 14, 4, 60),
    ship(10, "LEFT", 1, 8, 4, 80),
    ship(11, "LEFT", 1, 8, 5, 80),
    ship(12, "LEFT", 1, 8, 5, 80),
    ship(13, "LEFT", 1, 8, 6, 80),
    ship(14, "LEFT", 1, 8, 6, 80),
    ship(15, "LEFT", 2, 14, 8, 60),
    ship(16, "LEFT", 2, 14, 9, 60),
    ship(17, "LEFT", 2, 14, 10, 60),
    ship(18, "LEFT", 2, 14, 11, 60),
]

SJF_ORDER = [
    ship(1, "LEFT", 1, 4, 0, 80),
    ship(2, "LEFT", 1, 8, 0, 80),
    ship(3, "LEFT", 1, 14, 0, 80),
    ship(4, "LEFT", 1, 20, 0, 80),
    ship(5, "LEFT", 1, 6, 0, 80),
    ship(6, "LEFT", 1, 10, 0, 80),
]

SRTN_PREEMPT = [
    ship(1, "LEFT", 1, 4, 0, 80),
    ship(2, "LEFT", 1, 4, 0, 80),
    ship(3, "LEFT", 1, 5, 1, 80),
    ship(4, "LEFT", 1, 5, 1, 80),
    ship(5, "LEFT", 1, 20, 2, 40),
    ship(6, "LEFT", 1, 14, 3, 40),
    ship(7, "LEFT", 1, 10, 4, 50),
    ship(8, "LEFT", 1, 8, 5, 60),
]

EDF_PREEMPT = [
    ship(1, "LEFT", 1, 4, 0, 100, 2, 100),
    ship(2, "LEFT", 1, 5, 0, 90, 2, 90),
    ship(3, "LEFT", 1, 6, 1, 80, 2, 80),
    ship(4, "LEFT", 1, 6, 1, 70, 2, 70),
    ship(5, "LEFT", 1, 20, 2, 30, 1, 30),
    ship(6, "LEFT", 1, 14, 3, 35, 1, 35),
    ship(7, "LEFT", 1, 10, 4, 40, 2, 40),
    ship(8, "LEFT", 1, 8, 5, 45, 2, 45),
]


def scenarios_for_policy(policy_name: str):
    scenarios = [
        ("normal", COMMON_NORMAL, "all_flows"),
        ("hybrid_patrol", HYBRID_PATROL, "all_flows"),
    ]

    if policy_name == "fcfs":
        scenarios.append(("fcfs_order", FCFS_ORDER, "tico_only"))
    elif policy_name == "rr":
        scenarios.append(("rr_quantum", RR_QUANTUM, "tico_only"))
    elif policy_name == "priority":
        scenarios.append(("priority_preempt", PRIORITY_PREEMPT, "tico_only"))
    elif policy_name == "sjf":
        scenarios.append(("sjf_order", SJF_ORDER, "tico_only"))
    elif policy_name == "srtn":
        scenarios.append(("srtn_preempt", SRTN_PREEMPT, "tico_only"))
    elif policy_name == "edf":
        scenarios.append(("edf_preempt", EDF_PREEMPT, "tico_only"))

    return scenarios


def render_config(
    policy: str,
    flow: str,
    ships: list[dict],
    test_name: str,
    canal_length: int = 30,
    tick_delay_ms: int = 1,
) -> str:
    lines = []

    lines.append("; Auto-generated Linux scheduler/flow test")
    lines.append(f"; test_name={test_name}")
    lines.append("")
    lines.append("[global]")
    lines.append(f"canal_length={canal_length}")
    lines.append(f"tick_delay_ms={tick_delay_ms}")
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

    for idx, s in enumerate(ships, start=1):
        lines.append(f"[ship{idx}]")
        lines.append(f"id={s['id']}")
        lines.append(f"direction={s['direction']}")
        lines.append(f"priority={s['priority']}")
        lines.append(f"speed={s['speed']}")
        lines.append(f"arrival_time_ticks={s['arrival_time_ticks']}")
        lines.append(f"deadline_ticks={s['deadline_ticks']}")
        lines.append(f"wcet_ticks={s['wcet_ticks']}")
        lines.append(f"period_ticks={s['period_ticks']}")
        lines.append("")

    return "\n".join(lines)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out-dir", required=True)
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    for policy_name, policy in POLICIES:
        for scenario_name, ships, flow_scope in scenarios_for_policy(policy_name):
            flows = FLOWS if flow_scope == "all_flows" else [("tico", "tico")]

            for flow_name, flow in flows:
                test_name = f"{policy_name}_{flow_name}_{scenario_name}"
                text = render_config(
                    policy=policy,
                    flow=flow,
                    ships=ships,
                    test_name=test_name,
                )
                (out_dir / f"{test_name}.ini").write_text(
                    text,
                    encoding="utf-8",
                )


if __name__ == "__main__":
    main()