"""Decode native workload timing revision 4. Never accept a partial trace."""

import re

FIELDS = ("case", "block", "start_us", "elapsed_us", "control_us", "events_us",
          "tracks_us", "output_us", "lead_frames", "visual_us", "fir_late")


def decode(raw, workers):
    events = []
    errors = []
    seen = {}
    saved = {}
    for match in re.finditer(r"Deadline case (\d+) saved (\d+) lost (\d+)", raw):
        case, count, lost = map(int, match.groups())
        if case in saved or lost:
            errors.append(f"case {case} duplicate summary or {lost} lost")
        saved[case] = count
    for line in raw.splitlines():
        if not line.startswith("Deadline v1 "):
            continue
        fields = line.split()[2:]
        if len(fields) != len(FIELDS) or not all(s.isdecimal() for s in fields):
            errors.append("malformed deadline record")
            continue
        event = dict(zip(FIELDS, map(int, fields)))
        events.append(event)
        seen.setdefault(event["case"], []).append(event)

    expected = {row["case"] for row in workers}
    if set(saved) != expected or not set(seen) <= expected or len(expected) != len(workers):
        errors.append("worker and trace cases differ")
    for row in workers:
        case = row["case"]
        records = seen.get(case, [])
        if len(records) != row["over_500us"] or len(records) != saved.get(case):
            errors.append(f"case {case} incomplete trace")
        previous = -1
        for event in records:
            if not previous < event["block"] < row["blocks"] or event["elapsed_us"] <= 500:
                errors.append(f"case {case} invalid block {event['block']}")
            previous = event["block"]
        maximum = row["maximum_us"]
        if max((e["elapsed_us"] for e in records), default=500) != max(maximum, 500):
            errors.append(f"case {case} peak mismatch")
    return {"events": events, "errors": errors, "complete": bool(workers) and not errors}


def decode_peak(raw):
    """Validate the six DSPPEAK windows against their worker summaries."""
    pattern = (r"DSP result case (\d+) window-ms \d+ blocks (\d+) avg-us \d+ "
               r"max-us (\d+) over500 (\d+) window-missing (\d+) condition-missing (\d+)")
    keys = ("case", "blocks", "maximum_us", "over_500us", "missing_frames", "condition_missing")
    workers = [dict(zip(keys, map(int, m.groups()))) for m in re.finditer(pattern, raw)]
    trace = decode(raw, workers)
    if [row["case"] for row in workers] != list(range(6)) or not all(row["blocks"] for row in workers):
        trace["errors"].append("expected six nonempty DSPPEAK windows")
    if not re.search(r"DSP suite revision \d+ completed aborted 0 elapsed-ms \d+ total-missing \d+ restored 1", raw):
        trace["errors"].append("DSPPEAK did not finish and restore")
    trace["workers"] = workers
    trace["complete"] = not trace["errors"]
    return trace


if __name__ == "__main__":
    import argparse
    import json
    from pathlib import Path

    parser = argparse.ArgumentParser(description="Validate and export a decoded DSPPEAK device log")
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    report = decode_peak(args.log.read_text(errors="replace"))
    print(json.dumps(report, indent=2))
    raise SystemExit(0 if report["complete"] else 1)
