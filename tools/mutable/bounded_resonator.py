#!/usr/bin/env python3
"""Generate bounded modal lookups and reuse coefficients between control changes."""
import argparse,hashlib,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('root',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
name='rings/dsp/resonator.cc';raw=(a.root/name).read_bytes()
manifest=json.loads((a.root/'resonator-texture-sources.json').read_text())
assert hashlib.sha256(raw).hexdigest()==manifest['files'][name]
s=raw.decode();old='''Interpolate(
      lut_4_decades,
      damping_,
      256.0f)''';assert s.count(old)==1
s='#include "resonator_boundary.h"\n'+s.replace(old,'groove::resonator_table_lookup(lut_4_decades, damping_)')
for old,new in [
    ('Interpolate(lut_stiffness, structure_, 256.0f)', 'groove::resonator_table_lookup(lut_stiffness, structure_)'),
    ('void Resonator::Init() {', 'void Resonator::Init() {\n  cached_resolution_ = -1;'),
    ('int32_t num_modes = ComputeFilters();', 'int32_t num_modes = ActiveModes();'),
]:
    assert s.count(old) == 1
    s=s.replace(old,new)
s='#include "resonator_bank.h"\n'+s.replace('int32_t num_modes = ActiveModes();', """int32_t num_modes = ActiveModes();
  if (size && size <= 24 && position_ == previous_position_) {
    groove::render_fixed_modes(f_, num_modes, position_, in, out, aux, size);
    return;
  }""")
a.output.parent.mkdir(parents=True,exist_ok=True)
if not a.output.exists() or a.output.read_text()!=s:a.output.write_text(s)
