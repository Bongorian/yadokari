#!/usr/bin/env python3
"""Evaluate one Pi 4B performance capture offline. No USB or device writes."""
import argparse
import json
from pathlib import Path
import re
import sys

from deadline_trace import decode, decode_fx, decode_peak


def require(valid, message):
    if not valid:
        raise ValueError(message)


def numbers(pattern, raw):
    return [tuple(map(int, m.groups())) for m in re.finditer(pattern, raw)]


def single(pattern, raw):
    matches = numbers(pattern, raw)
    require(len(matches) == 1, f"expected one {pattern.split('(')[0]}record")
    return matches[0]


def window(row, events, profile):
    """Keep per-case limits. Never pool a difficult case with quieter ones."""
    count = row["blocks"]
    late = row["over_500us"]
    mean = row["average_us"]
    require(0 < mean <= row["maximum_us"] and 0 <= late <= count and count > 0,
            "invalid worker counters")
    require(len(events) == late and all(0 <= e["lead_frames"] <= 512 for e in events),
            "invalid event count or lead")
    # Time equivalent of queued frames at render entry minus measured work.
    # It excludes interrupt phase and publication time. Actual losses win.
    reserve = min((e["lead_frames"] * 1000 // 48 - e["elapsed_us"]
                   for e in events), default=None)
    review = []
    if profile != "instrumented":
        mean_limit, per_thousand = (400, 10) if profile in ("fx", "warmup") else (350, 2)
        if mean > mean_limit:
            review.append("mean load")
        if late * 1000 > per_thousand * count:
            review.append("late rate")
    if reserve is not None and reserve < (2000 if profile == "fx" else 500):
        review.append("late-block reserve")
    return dict(case=row["case"], profile=profile, blocks=count, mean_us=mean,
                max_us=row["maximum_us"], late=late, late_pct=round(100 * late / count, 5),
                min_late_reserve_us=reserve, review=review)


def check(kind, raw):
    failures, review, results = [], [], []
    if kind == "ui":
        require("UI probe completed / fixed revision 2 restored" in raw, "UI restoration")
        pattern = (r"UI probe stage (\d+) window (transition|steady) us (\d+) frames (\d+)/(\d+) "
                   r"gap-us (\d+)/(\d+) over100ms (\d+)/(\d+) discarded (\d+)/(\d+)")
        samples = re.findall(pattern, raw)
        require([(int(s[0]), s[1]) for s in samples] ==
                [(i, mode) for i in range(1, 23) for mode in ("transition", "steady")],
                "incomplete UI windows")
        for stage, mode, *values in samples:
            duration, left, right, gap_l, gap_r, *errors = map(int, values)
            expected = 200000 if mode == "transition" else 600000
            require(abs(duration - expected) <= 50000, "unexpected UI window length")
            if not min(left, right, gap_l, gap_r) or max(gap_l, gap_r) > 100000 or any(errors):
                failures.append(f"UI stage {stage} {mode}")
        blocks, late, missing = single(
            r"UI fixed audio blocks (\d+) avg-us \d+ max-us \d+ over500 (\d+) missing (\d+)", raw)
        require(34000 <= blocks <= 37000, "incomplete UI audio capture")
        if missing:
            failures.append("UI audio loss")
        if late:
            review.append("UI audio deadline")
        return dict(kind=kind, windows=len(samples), blocks=blocks, late=late,
                    max_gap_us=max(max(int(s[5]), int(s[6])) for s in samples),
                    failures=failures, review=review)

    if kind == "fx":
        trace = decode_fx(raw)
        calls, bad, under, over = single(
            r"FX stress timing callbacks (\d+) .*?bad (\d+) usb-underrun (\d+) usb-overrun (\d+)", raw)
        require(235200 <= calls <= 244800, "incomplete FX USB timing")
        if bad or under or over:
            failures.append("FX USB errors")
        debt, = single(r"FX worker cumulative-overrun-max-us (\d+)", raw)
        require(debt >= trace["workers"][1]["maximum_us"] - 500, "inconsistent FX debt")
        if debt > 500:
            review.append("FX cumulative overrun")
    elif kind == "peak":
        trace = decode_peak(raw)
        missing, = single(r"DSP suite revision 7 completed aborted 0 elapsed-ms \d+ total-missing (\d+) restored 1", raw)
        if missing:
            failures.append("DSP suite loss")
        stats = numbers(r"DSP result case (\d+) window-ms (\d+) blocks \d+ avg-us (\d+) "
                        r".*?native-active (\d+) refused (\d+) callbacks (\d+) callback-max \d+ bad (\d+)", raw)
        queues = numbers(r"DSP queue case (\d+) frames min (\d+) avg (\d+) max (\d+)", raw)
        for series in (stats, queues):
            require([s[0] for s in series] == list(range(6)), "incomplete DSP counters")
        for i, duration, mean, active, refused, calls, bad in stats:
            require(5900 <= duration <= 6100 and 47040 <= calls <= 48960, "invalid DSP timing window")
            trace["workers"][i]["average_us"] = mean
            if bad:
                failures.append(f"DSP case {i} callback errors")
            require(active <= 65535 and refused <= 65535, "invalid DSP track mask")
            if i == 3 and (active.bit_count() < 14 or refused.bit_count() > 2 or active & refused):
                review.append("TEXTURE admission")
            _, low, avg, high = queues[i]
            require(low <= avg <= high <= 512, "invalid DSP queue")
            if low < 48 or (i == 0 and avg > 72):
                review.append(f"DSP case {i} queue")
    elif kind == "native":
        data = json.loads(raw)
        require(data["completed"] is True and data["worker_block_frames"] == 24 and
                data["worker_budget_us"] == 500 and data["stage_sampling_interval"] == 1 and
                "Workload draft restored stopped cleaned 1" in data["raw_log"], "incomplete native capture")
        timing = numbers(r"Native case (\d+) measured-ms (\d+) timing-revision (\d+)", data["raw_log"])
        require([x[0] for x in timing] == list(range(19)) and
                all(9800 <= ms <= 10200 and rev == 4 for _, ms, rev in timing),
                "invalid native timing windows")
        workers = data["workers"]
        trace = decode(data["raw_log"], workers)
        trace["workers"] = workers
        series = [workers, data["timing"], data["stages"]]
        require(isinstance(data["mixed_audio"], bool), "unknown native workload")
        require(data["mixed_audio"] == ("Audio case 0 start:" in data["raw_log"]),
                "workload and recording mode differ")
        if data["mixed_audio"]:
            series.append(data["streams"])
            # Earlier captures contain only the ten-second measurement.
            # When startup is reported, require every case and check it too.
            warmup = numbers(r"Stream warmup case (\d+) misses (\d+)", data["raw_log"])
            if warmup or "Stream warmup " in data["raw_log"]:
                require([i for i, _ in warmup] == list(range(19)), "incomplete stream warmup")
                if any(misses for _, misses in warmup):
                    failures.append("stream warmup errors")
            require(len(data["recordings"]) == 19, "missing recordings")
            if any(x["stream_misses"] or x["recording_failed"] for x in data["streams"]):
                failures.append("stream errors")
            if any(not (x["saved"] == x["verified"] == x["assigned"] == 1 and
                        x["frames"] > 0 and not x["input_drops"]) for x in data["recordings"]):
                failures.append("recording errors")
        for group in series:
            require([x["case"] for x in group] == list(range(19)), "incomplete native cases")
        require(all(a["calls"] == b["blocks"] for a, b in zip(data["stages"], workers)),
                "incomplete native stage sampling")
        if any(not 78400 <= x["callbacks"] <= 81600 or x["bad"] or x["usb_underrun"] or x["usb_overrun"]
               for x in data["timing"]):
            failures.append("native USB errors")
    else:
        raise ValueError("unknown capture type")

    require(trace["complete"], "; ".join(trace["errors"]))
    expected_counts = {"fx": (4000, 56000), "peak": (12000,) * 6, "native": (20000,) * 19}
    for row in trace["workers"]:
        i = row["case"]
        expected = expected_counts[kind][i]
        require(abs(row["blocks"] - expected) <= expected // 50, "unexpected block count")
        if row["missing_frames"] or row.get("condition_missing"):
            failures.append(f"case {i} missing frames")
        profile = "normal"
        if kind == "fx":
            profile = "fx" if i else "warmup"
        if kind == "peak" and i == 5:
            profile = "instrumented"
        results.append(window(row, [e for e in trace["events"] if e["case"] == i], profile))
        if kind == "peak":
            _, low, avg, high = queues[i]
            results[-1].update(min_frames=low, mean_frames=avg, max_frames=high,
                               native_active=stats[i][3].bit_count(), native_refused=stats[i][4].bit_count())
        review.extend(f"case {i} {issue}" for issue in results[-1]["review"])
    report = dict(kind=kind, windows=results, failures=failures, review=review)
    if kind == "peak" and "DSP pad onset" in raw:
        rows = numbers(r"DSP pad onset index (\d+) target (\d+) usb-us (\d+)", raw)
        require([r[0] for r in rows] == list(range(24)), "incomplete pad onset capture")
        groups = []
        for offset, target in ((0, 96), (12, 84)):
            batch = rows[offset:offset + 12]
            if any(not us for _, _, us in batch):
                failures.append(f"pad onset missing at target {target}")
            if any(actual != target for _, actual, _ in batch):
                review.append(f"pad onset target {target} unavailable")
            times = sorted(us for _, actual, us in batch if actual == target and us)
            group = dict(target=target, samples=len(times))
            if times:
                mid = len(times) // 2
                group.update(median_us=(times[(len(times) - 1) // 2] + times[mid]) / 2,
                             min_us=times[0], max_us=times[-1])
            groups.append(group)
        report["pad_to_usb"] = groups
    if kind == "fx":
        report["debt_us"] = debt
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=("peak", "fx", "ui", "native"))
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    try:
        report = check(args.kind, args.capture.read_text())
    except (OSError, ValueError, KeyError, TypeError, IndexError) as exc:
        print(f"Invalid capture: {exc}", file=sys.stderr)
        return 2
    code = 1 if report["failures"] else 3 if report["review"] else 0
    report["verdict"] = {0: "pass", 1: "fail", 3: "review"}[code]
    print(json.dumps(report, indent=2))
    return code


if __name__ == "__main__":
    sys.exit(main())
