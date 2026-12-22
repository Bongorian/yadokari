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

from deadline_trace import decode_peak

peak = "".join(f"DSP result case {i} window-ms 6000 blocks 21 avg-us 350 "
               f"max-us {650 if i == 1 else 500} over500 {2 if i == 1 else 0} "
               "window-missing 0 condition-missing 0\n" for i in range(6))
peak += raw + "".join(f"Deadline case {i} saved 0 lost 0\n" for i in range(2, 6))
finish = "DSP suite revision 7 completed aborted 0 elapsed-ms 62000 total-missing 0 restored 1\n"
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
         patch.object(sys,'argv',['benchmark.py','--network','10.42.0.46','--fx-stress','--trace',str(trace_file)]):
        benchmark.main()
    report = json.loads(trace_file.read_text())
    assert report['complete'] and len(report['events']) == 2400
