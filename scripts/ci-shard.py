#!/usr/bin/env python3
"""Select a disjoint slice of the actual Make test graph."""
import argparse
import re
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('index', type=int)
parser.add_argument('count', type=int)
args = parser.parse_args()
if not 0 <= args.index < args.count:
    parser.error('index must be in [0, count)')
# Query mode returns 1 when targets are out of date. It executes no tests.
graph = subprocess.run(['make', '-qp', 'test-all'], text=True, stdout=subprocess.PIPE)
if graph.returncode not in (0, 1):
    raise SystemExit(graph.returncode)

def prerequisites(target):
    line, = [line for line in graph.stdout.splitlines() if line.startswith(target + ':')]
    names = list(dict.fromkeys(line.split()[1:]))
    if not names or not all(re.fullmatch(r'[a-zA-Z0-9_-]+', t) for t in names):
        raise SystemExit(f'Unexpected make {target} prerequisites')
    return names


targets = prerequisites('test-all')
# Every wavetable bank runs a full spectral sweep. Balance these separately
# so a change to the rest of the test list cannot put them on one runner.
wave = 'test-run-wavetable-alias'
banks = prerequisites('ci-wavetable-banks')
if wave not in targets or len(targets) < args.count or set(targets).intersection(banks):
    raise SystemExit('Invalid test partition')
assigned = [name for name in targets[args.index::args.count] if name != wave]
print(*banks[args.index::args.count], *assigned)
