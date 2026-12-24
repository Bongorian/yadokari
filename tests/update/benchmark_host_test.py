import sys
from pathlib import Path
from unittest.mock import patch
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools/update'))
import benchmark
class FakeLink:
    def __init__(self,host): self.log_reads=0;self.commands=[];self.status_reads=0;self.fast=False;self.drums=False
    def command(self,command,timeout):
        self.commands.append(command)
        if command=='STATUS':
            self.status_reads+=1
            if self.status_reads==1: raise TimeoutError('transient status delay')
            return 'GBX1 STATUS remote=1 active=0 ready=1 armed=0 phase=0 version=1 highest=1 partition=2 trial=0 error=0 ip=10.42.0.46'
        if command=='PLSTRESS': return 'GBX1 RESULT command=13 ok=1'
        if command=='PLFAST': self.fast=True;return 'GBX1 RESULT command=14 ok=1'
        if command=='DRUMDEMO': self.drums=True;return 'GBX1 RESULT command=15 ok=1'
        if command=='LOG':
            self.log_reads+=1
            if self.log_reads==1: raise TimeoutError('transient log delay')
            if self.log_reads==2: return 'GBX1 LOG -'
            return 'GBX1 LOG '+(b'Stress DATA cleanup files 1 dirs 2 ok 1\n'+(b'Daisy drum demo playing six published voices\nDaisy drum demo loaded and playback requested\n' if self.drums else (b'Plaits stress tempo 300\n' if self.fast else b'')+b'Plaits stress loaded and playback requested\n')).hex()
        raise AssertionError(command)
link=FakeLink('host')
with patch.object(benchmark,'NetworkLink',return_value=link),patch.object(benchmark.time,'sleep'),patch.object(sys,'argv',['benchmark.py','--network','10.42.0.46','--plaits-stress']): benchmark.main()
assert link.commands==['STATUS','STATUS','LOG','LOG','PLSTRESS','LOG']

serial=FakeLink('serial')
with patch.object(benchmark,'ReconnectingSerial',return_value=serial),patch.object(benchmark.time,'sleep'),patch.object(sys,'argv',['benchmark.py','--serial','/dev/ttyACM0','--plaits-stress']): benchmark.main()
assert serial.commands==['STATUS','STATUS','LOG','LOG','PLSTRESS','LOG']

fast=FakeLink('fast')
with patch.object(benchmark,'NetworkLink',return_value=fast),patch.object(benchmark.time,'sleep'),patch.object(sys,'argv',['benchmark.py','--network','10.42.0.46','--plaits-stress','--tempo','300']): benchmark.main()
assert fast.commands==['STATUS','STATUS','LOG','LOG','PLFAST','LOG']

drums=FakeLink('drums')
with patch.object(benchmark,'NetworkLink',return_value=drums),patch.object(benchmark.time,'sleep'),patch.object(sys,'argv',['benchmark.py','--network','10.42.0.46','--daisy-drums']): benchmark.main()
assert drums.commands==['STATUS','STATUS','LOG','LOG','DRUMDEMO','LOG']

from deadline_trace import decode

workers = [dict(case=0, blocks=20, maximum_us=500, over_500us=0),
           dict(case=1, blocks=21, maximum_us=650, over_500us=2)]
summary = "Deadline case 0 saved 0 lost 0\nDeadline case 1 saved 2 lost 0\n"
one = "Deadline v1 1 0 4294967295 501 10 130 340 19 168 3 0\n"
two = "Deadline v1 1 20 10000 650 7 8 620 14 161 4 1\n"
raw = summary + one + two
parsed = decode(raw, workers)
assert parsed["complete"] and parsed["events"][1]["tracks_us"] == 620
for bad in (summary + one, summary + two + two, summary + two + one,
            raw.replace("lost 0", "lost 1"), raw.replace("501", "500"),
            raw.replace("650", "640"), raw.replace(" 20 ", " 21 "), raw + one):
    assert not decode(bad, workers)["complete"]

from deadline_trace import decode_chimera, decode_peak, decode_talk

peak = "".join(f"DSP result case {i} window-ms 6000 blocks 21 avg-us 350 "
               f"max-us {650 if i == 1 else 500} over500 {2 if i == 1 else 0} "
               "window-missing 0 condition-missing 0\n" for i in range(6))
peak += raw + "".join(f"Deadline case {i} saved 0 lost 0\n" for i in range(2, 6))
finish = "DSP suite revision 7 completed aborted 0 elapsed-ms 62000 total-missing 0 restored 1\n"
chimera = peak + "".join(
    f"DSP result case {i} window-ms 3000 blocks 21 avg-us 350 max-us 500 over500 0 "
    f"window-missing 0 condition-missing 0\nDeadline case {i} saved 0 lost 0\n"
    for i in range(6, 14))
talk = chimera + "".join(
    f"DSP TALK case {i} model {i % 7} inserts {16 if i < 7 else 31}\n" for i in range(14)) + finish
assert decode_talk(talk)["complete"]
for bad in (talk.replace("inserts 31", "inserts 16"), talk.replace("model 3", "model 1"), chimera):
    assert not decode_talk(bad)["complete"]
chimera += "".join(
    f"DSP CHIMERA case {i} model {i % 7} edits {300 if i >= 7 else 0}\n"
    f"DSP case {i} active-tracts-peak 1\n" for i in range(14)) + finish
assert decode_chimera(chimera)["complete"]
blend = chimera + "".join(f"DSP BLEND case {i} inserts 2\n" for i in range(14))
assert decode_chimera(blend, blend=True)["complete"]
dense = blend.replace("inserts 2", "inserts 4")
assert decode_chimera(dense, blend=True)["complete"]
assert decode_chimera(dense, blend=True)["talk_slots"] == 4
assert not decode_chimera(dense.replace("inserts 4", "inserts 2", 1), blend=True)["complete"]
assert not decode_chimera(blend.replace("inserts 2", "inserts 1"), blend=True)["complete"]
for bad in (chimera.replace("edits 300", "edits 0"), chimera.replace("peak 1", "peak 0"),
            chimera.replace("model 3", "model 1"), chimera.replace(one, ""), peak + finish):
    assert not decode_chimera(bad)["complete"]

assert decode_peak(peak + finish)["complete"]
assert not decode_peak(peak)["complete"]
assert not decode_peak(peak.replace(one, "") + finish)["complete"]
assert not decode_peak(peak.replace("blocks 21", "blocks 0") + finish)["complete"]

from deadline_trace import decode_fx

fx = ("FX warmup blocks 3 avg-us 300 max-us 430 over500 0 missing-frames 0\n"
      "FX worker blocks 21 avg-us 400 max-us 650 over500 2 missing-frames 0\n"
      "FX stages sampled 21 avg-us control 3 events 4 tracks 340 output 52\n"
      "FX stress 30 seconds completed\nWorkload draft restored stopped cleaned 1\n")
assert decode_fx(raw + fx)['complete']
for broken in (raw.replace(one, ''), raw.replace('lost 0', 'lost 1'), raw + one):
    assert not decode_fx(broken + fx)['complete']
for broken in (fx.replace('21 avg-us control', '20 avg-us control'), fx.replace('650', '640'),
               fx.replace('cleaned 1', 'cleaned 0'), fx.replace('warmup', 'worker'),
               fx.replace('30 seconds completed', 'aborted')):
    assert not decode_fx(raw + broken)['complete']

# A split marker and a trace exceeding the generic benchmark log limit
# must survive a full device round trip.
import json
import tempfile

class FxLink(FakeLink):
    def __init__(self):
        super().__init__('host')
        self.blocks = 2400
        rows = ''.join(f'Deadline v1 1 {i} {500*i} 501 5 100 360 30 150 1 0\n'
                       for i in range(self.blocks))
        payload = (f'Deadline case 0 saved 0 lost 0\nDeadline case 1 saved {self.blocks} lost 0\n'
                   + rows + fx.replace('21 avg-us', '2400 avg-us').replace('650 over500 2', '501 over500 2400'))
        prefix = payload[:-2]
        self.chunks = iter([prefix[i:i+128] for i in range(0, len(prefix), 128)] + [payload[-2:]])

    def command(self,command,timeout):
        if command == 'FXSTRESS':
            self.requested = True
            return 'GBX1 RESULT ok=1'
        if command == 'LOG' and hasattr(self, 'requested'):
            return 'GBX1 LOG ' + next(self.chunks).encode().hex()
        return super().command(command,timeout)

with tempfile.TemporaryDirectory() as folder:
    trace_file = Path(folder) / 'fx.json'
    with patch.object(benchmark,'NetworkLink',return_value=FxLink()), patch.object(benchmark.time,'sleep'), \
         patch.object(sys,'argv',['benchmark.py','--network','10.42.0.46','--fx-stress','--fx-log',str(trace_file.with_suffix('.log')),'--trace',str(trace_file)]):
        benchmark.main()
    report = json.loads(trace_file.read_text())
    assert report['complete'] and len(report['events']) == 2400
    assert decode_fx(trace_file.with_suffix('.log').read_text())['complete']

# Offline gates distinguish audible failures, low reserve and incomplete logs.
from performance_check import check, window

def measured(mean, late, lead=72, elapsed=600):
    row = dict(case=1, blocks=1000, average_us=mean, maximum_us=elapsed, over_500us=late)
    events = [dict(lead_frames=lead, elapsed_us=elapsed)] * late
    return row, events

assert not window(*measured(350, 2), "normal")["review"]
assert window(*measured(351, 3), "normal")["review"] == ["mean load", "late rate"]
assert not window(*measured(400, 10, 144, 1000), "fx")["review"]
assert window(*measured(400, 11, 144, 1001), "fx")["review"] == ["late rate", "late-block reserve"]
assert window(*measured(401, 20, 60, 751), "instrumented")["review"] == ["late-block reserve"]

capture = ("Deadline case 0 saved 0 lost 0\nDeadline case 1 saved 1 lost 0\n"
           "Deadline v1 1 4 100 801 2 200 560 35 163 0 0\n"
           "FX warmup blocks 4000 avg-us 370 max-us 465 over500 0 missing-frames 0\n"
           "FX worker blocks 56000 avg-us 385 max-us 801 over500 1 missing-frames 0\n"
           "FX worker cumulative-overrun-max-us 301\n"
           "FX stages sampled 56000 avg-us control 3 events 4 tracks 340 output 52\n"
           "FX stress timing callbacks 239970 bad 0 usb-underrun 0 usb-overrun 0\n"
           "FX stress 30 seconds completed\nWorkload draft restored stopped cleaned 1\n")
result = check("fx", capture)
assert not result["failures"] and not result["review"]
assert check("fx", capture.replace("max-us 301", "max-us 501"))["review"]
assert check("fx", capture.replace("usb-overrun 0", "usb-overrun 1"))["failures"]
assert check("fx", capture.replace("missing-frames 0", "missing-frames 1"))["failures"]
for damaged in (capture.replace("lost 0", "lost 1"), capture.replace("max-us 301", "max-us 0"),
                capture.replace("callbacks 239970", "callbacks 3")):
    try:
        check("fx", damaged)
    except ValueError:
        continue
    raise AssertionError("incomplete diagnostic accepted")

ui_capture = "".join(
    f"UI probe stage {i} window {kind} us {us} frames 6/6 gap-us 35000/35000 "
    "over100ms 0/0 discarded 0/0\n"
    for i in range(1, 23) for kind, us in (("transition", 200000), ("steady", 600000))
) + ("UI fixed audio blocks 35400 avg-us 60 max-us 250 over500 0 missing 0\n"
     "UI probe completed / fixed revision 2 restored")
assert not check("ui", ui_capture)["failures"]
assert check("ui", ui_capture.replace("35000", "100001", 1))["failures"]

dsp = "".join(
    f"DSP queue case {i} frames min 66 avg 69 max 72\n"
    f"DSP result case {i} window-ms 6000 blocks 12000 avg-us 220 max-us 450 over500 0 "
    f"window-missing 0 condition-missing 0 native-active {16383 if i == 3 else 0} "
    f"refused {49152 if i == 3 else 0} callbacks 48000 callback-max 6 bad 0\n"
    f"Deadline case {i} saved 0 lost 0\n" for i in range(6)
) + finish
assert not check("peak", dsp)["review"]
assert check("peak", dsp.replace("16383", "8191"))["review"] == ["TEXTURE admission"]
assert check("peak", dsp.replace("total-missing 0", "total-missing 1"))["failures"]
assert check("peak", dsp.replace("min 66", "min 42", 1))["review"]

onsets = "".join(f"DSP pad onset index {i} target {96 if i < 12 else 84} usb-us {1800-i}\n"
                 for i in range(24))
groups = check("peak", onsets + dsp)["pad_to_usb"]
assert groups[0]["median_us"] == 1794.5 and groups[1]["median_us"] == 1782.5
assert check("peak", onsets.replace("usb-us 1800", "usb-us 0") + dsp)["failures"]
assert check("peak", onsets.replace("target 84", "target 96") + dsp)["review"]
try:
    check("peak", onsets.split("\n", 1)[1] + dsp)
except ValueError:
    pass
else:
    raise AssertionError("missing pad strike accepted")

native = dict(completed=True, worker_block_frames=24, worker_budget_us=500,
              stage_sampling_interval=1, mixed_audio=True,
              raw_log="Audio case 0 start: workload\n" + "".join(
                  f"Native case {i} measured-ms 10000 timing-revision 4\n"
                  f"Deadline case {i} saved 0 lost 0\n" for i in range(19)
              ) + "Workload draft restored stopped cleaned 1",
              workers=[dict(case=i, blocks=20000, average_us=200, maximum_us=400,
                            over_500us=0, missing_frames=0) for i in range(19)],
              stages=[dict(case=i, calls=20000) for i in range(19)],
              streams=[dict(case=i, stream_misses=0, recording_failed=0) for i in range(19)],
              recordings=[dict(saved=1, verified=1, assigned=1, frames=480000, input_drops=0)
                          for _ in range(19)],
              timing=[dict(case=i, callbacks=80000, bad=0, usb_underrun=0, usb_overrun=0)
                      for i in range(19)])
assert not check("native", json.dumps(native))["failures"]
native["raw_log"] += "".join(f"\nStream warmup case {i} misses 0" for i in range(19))
assert not check("native", json.dumps(native))["failures"]
clean_log = native["raw_log"]
native["raw_log"] = clean_log.replace("case 4 misses 0", "case 4 misses 9")
assert check("native", json.dumps(native))["failures"] == ["stream warmup errors"]
native["raw_log"] = clean_log.rsplit("\n", 1)[0]
try:
    check("native", json.dumps(native))
    raise AssertionError("accepted incomplete stream warmup")
except ValueError as exc:
    assert "incomplete stream warmup" in str(exc)
native["raw_log"] = clean_log
native["recordings"][7]["verified"] = 0
native["streams"][18]["stream_misses"] = 1
assert check("native", json.dumps(native))["failures"] == ["stream errors", "recording errors"]

# A serial LOG response can end between the cleanup label and its status.
# Consume the flag on both success and failure without rerunning NATIVETEST.
import contextlib
import io
import runpy
import usb_remote


class SplitCleanupLink:
    def __init__(self, flag):
        self.started = False
        self.chunks = [
            b"Worker maxima case 2 events-us 89 visual-us 37\n",
            b"Native case 1 stages calls 10 avg-tracks 302 peak-total 403 control 2 events 4 tracks 388 output 9\n",
            b"Native case 2 stages calls 10 avg-tracks 310 peak-total 420 control 2 events 5 tracks 401 output 12\n",
            b"Workload draft restored stopped cleaned", b" ", flag + b"\n"]

    def command(self, command, timeout):
        if command == "STATUS":
            return ("GBX1 STATUS remote=1 active=0 ready=1 armed=0 phase=0 version=1 "
                    "highest=1 partition=2 trial=0 error=0 ip=none")
        if command == "NATIVETEST":
            assert not self.started
            self.started = True
            return "GBX1 RESULT command=25 ok=1"
        assert command == "LOG"
        if not self.started:
            return "GBX1 LOG -"
        return "GBX1 LOG " + self.chunks.pop(0).hex()

    def close(self):
        pass


for flag in (b"0", b"1"):
    split = SplitCleanupLink(flag)
    with tempfile.TemporaryDirectory() as folder:
        output = Path(folder) / "result.json"
        args = ["native_benchmark.py", "--serial", "mock", "--output", str(output)]
        with patch.object(usb_remote, "UsbLink", return_value=split), patch.object(sys, "argv", args), \
             contextlib.redirect_stdout(io.StringIO()):
            try:
                runpy.run_path(str(root / "tools/update/native_benchmark.py"), run_name="__main__")
            except SystemExit as exc:
                assert exc.code == 1  # No worker windows in this short fixture.
        assert split.started and not split.chunks
        assert json.loads(output.read_text())["raw_log"].endswith("cleaned " + flag.decode() + "\n")

        older, current = json.loads(output.read_text())["stages"]
        assert "max_visual_us" not in older
        assert current["peak_events_us"] == 5 and current["max_events_us"] == 89
        assert current["max_visual_us"] == 37
