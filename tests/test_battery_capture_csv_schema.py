import csv
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
raw = (root / 'web_api.h').read_bytes()
assert raw.count(b'\n') == raw.count(b'\r\n'), 'web_api.h must remain CRLF'
text = raw.decode('utf-8')
match = re.search(r'server\.send\(200,"text/csv; charset=utf-8","(uptime_ms,.*?capacity_status_mux\\r\\n)"\);', text)
assert match, 'battery CSV header missing'
header = match.group(1).replace('\\r\\n', '')
columns = next(csv.reader([header]))
assert len(columns) == 38, len(columns)
for name in ('bol_energy_valid','energy_module_index','module_low_type','module_low_kwh','module_high_type','module_high_kwh'):
    assert name in columns, name
phase = re.search(r'BATTERY_CAPTURE_PHASE\)\{for\(uint8_t c=0;c<(\d+);c\+\+\)row\+=\x27,\x27;', text)
assert phase and int(phase.group(1)) == len(columns) - 5, phase.group(1) if phase else None
print('PASS: battery CSV schema includes BOL validity/module counters; phase marker row width matches header; CRLF preserved')
