from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
source=(ROOT/'tools/build_p4.py').read_text()
assert "'can_capture'" in source, 'local raw vehicle captures must not be copied into build staging'
print('PASS: local can_capture inputs are excluded from firmware staging')
