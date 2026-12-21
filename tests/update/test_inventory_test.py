"""Every defined test-run target must be reachable from test-all."""
import re, subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[2]
result=subprocess.run(['make','--no-print-directory','-qp','test-all'],cwd=root,text=True,capture_output=True)
assert result.returncode in (0,1),result.stderr
definitions=set(re.findall(r'^(test-run-[^\s:]+):',result.stdout,re.M))
registered=set()
for line in re.findall(r'^test-all:(.*)$',result.stdout,re.M):registered.update(re.findall(r'test-run-[\w-]+',line))
missing=definitions-registered
assert definitions and registered and not missing,('unregistered test-run targets',sorted(missing))
# The detector itself must reject a newly added unregistered target.
assert ({'test-run-intentionally-missing'}|definitions)-registered=={'test-run-intentionally-missing'}
print(f'Test inventory: all{len(definitions)} defined test-run targets registered in test-all; omission detector passed')

# CI replaces the combined spectral sweep with one bank per runner. Keep
# all other test-all prerequisites, including targets outside test-run-*.
all_targets=set(next(line for line in result.stdout.splitlines() if line.startswith('test-all:')).split()[1:])
banks={'ci-wavetable-base', 'ci-wavetable-table-1', 'ci-wavetable-table-2', 'ci-wavetable-table-3'}
expected=(all_targets-{'test-run-wavetable-alias'})|banks
seen=set()
for index in range(4):
    shard=subprocess.check_output(['python3','scripts/ci-shard.py',str(index),'4'],cwd=root,text=True).split()
    assert len(set(shard)&banks)==1,('unbalanced wavetable banks',index)
    assert len(set(shard))==len(shard) and not seen.intersection(shard),('duplicate CI targets',index)
    seen.update(shard)
assert seen==expected,('CI inventory mismatch',sorted(expected-seen),sorted(seen-expected))
print(f'CI inventory: {len(seen)} targets, four disjoint runners, one spectral sweep per runner')
