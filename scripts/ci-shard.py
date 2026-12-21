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
line, = [line for line in graph.stdout.splitlines() if line.startswith('test-all:')]
targets = list(dict.fromkeys(line.split()[1:]))
if len(targets) < args.count or not all(re.fullmatch(r'[a-zA-Z0-9_-]+', t) for t in targets):
    raise SystemExit('Unexpected make test-all prerequisites')
print(*targets[args.index::args.count])
