import csv
import importlib.util
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('battery_analyzer', ROOT / 'tools' / 'analyze_battery_capture.py')
analyzer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analyzer)

FIELDS = ['segment_id', 'label_slot', 'label', 'phase', 'relative_ms', 'trigger_uptime_ms',
          'snapshot_uptime_ms', 'frame_age_ms', 'physical_bus', 'bus_role', 'source',
          'tx_ok', 'id', 'dlc', 'raw']
rows = []

def add(t, can_id, data):
    rows.append({'segment_id': '1', 'label_slot': 'NONE', 'label': 'TEST', 'phase': 'CONTINUOUS',
                 'relative_ms': str(t), 'trigger_uptime_ms': str(t), 'snapshot_uptime_ms': str(t),
                 'frame_age_ms': '0', 'physical_bus': 'CAN 1', 'bus_role': 'BODY', 'source': 'RX',
                 'tx_ok': '-1', 'id': f'0x{can_id:03X}', 'dlc': str(len(data)),
                 'raw': ' '.join(f'{x:02X}' for x in data)})

def pack_frame(current_ma):
    voltage_raw = 35814
    current_raw = -current_ma // 100
    return voltage_raw.to_bytes(2, 'little') + int(current_raw).to_bytes(2, 'little', signed=True) + b'\0\0'

def counter_frame(mux, value):
    return bytes([mux]) + value.to_bytes(4, 'little') + b'\0\0\0'

for t in range(0, 8001, 10):
    add(t, 0x132, pack_frame(0 if t < 3000 else 50000))
add(0, 0x292, (797 << 10).to_bytes(8, 'little'))
add(8000, 0x292, (796 << 10).to_bytes(8, 'little'))
for t in (0, 4000, 8000):
    add(t, 0x332, bytes([0, 0, 135, 134, 135, 0, 0, 0]))
add(0, 0x3F2, counter_frame(2, 2000)); add(8000, 0x3F2, counter_frame(2, 2000))
add(0, 0x3F2, counter_frame(3, 10000)); add(8000, 0x3F2, counter_frame(3, 10025))
for mux in range(36):
    indices = (34, 33, 35) if mux == 11 else (mux * 3, mux * 3 + 1, mux * 3 + 2)
    for t, raw in ((2000 + mux * 10, 33200), (4500 + mux * 10, 33100)):
        frame = bytes([mux, 0]) + b''.join(raw.to_bytes(2, 'little') for _ in indices)
        add(t, 0x401, frame)
for mux in (0, 1, 2):
    add(100, 0x352, bytes([mux, 0, 0, 0, 0, 0, 0, 0]))

with tempfile.TemporaryDirectory() as temp:
    path = Path(temp) / 'synthetic.csv'
    rows.sort(key=lambda r: (int(r['snapshot_uptime_ms']), r['id']))
    with path.open('w', newline='', encoding='utf-8') as f:
        writer = csv.DictWriter(f, fieldnames=FIELDS); writer.writeheader(); writer.writerows(rows)
    report = analyzer.analyze_capture(path)

assert report['frameCounts']['0x132'] == 801
assert report['brickObservations']['distinctBricks'] == 108
assert report['energySignCrosscheck']['positiveCurrentMeansDischargeForThisCapture'] is True
assert report['energySignCrosscheck']['relativeNetError'] < 0.05
assert report['dcr']['status'] == 'eligible_candidate'
event = report['dcr']['candidateEvents'][0]
assert event['eligible'] and event['sampleCount'] == 108 and event['brickCoverage'] == 1.0
assert round(event['medianMicroOhm']) == 200
assert report['capacityAndSoh']['status'] == 'unavailable'
assert report['unverified352Muxes'] == {'0': 1, '1': 1, '2': 1}
# Exercise the firmware's dedicated battery-capture CSV schema separately.
BATTERY_FIELDS = ['uptime_ms','elapsed_ms','event','phase','physical_bus','bus_role','id','dlc','data_hex',
                  'pack_voltage_v','smooth_current_a','raw_current_a','pack_power_w','soc_ui_pct','soc_avg_pct',
                  'bol_energy_kwh','brick_min_v','brick_min_index','brick_max_v','brick_max_index',
                  'brick0_index','brick0_v','brick1_index','brick1_v','brick2_index','brick2_v',
                  'energy_counter_type','energy_counter_kwh','speed_kph','accel_pct','brake_state','capacity_status_mux']
battery_rows=[]
def battery_add(t, can_id, data, phase='idle', event='CAN'):
    battery_rows.append({'uptime_ms':str(90000+t),'elapsed_ms':str(t),'event':event,'phase':phase,
                         'physical_bus':'1' if event=='CAN' else '', 'bus_role':'BODY' if event=='CAN' else '',
                         'id':f'0x{can_id:03X}' if event=='CAN' else '', 'dlc':str(len(data)) if event=='CAN' else '',
                         'data_hex':' '.join(f'{x:02X}' for x in data) if event=='CAN' else ''})
for t in range(0,1001,10): battery_add(t,0x132,pack_frame(-50000), 'charging')
def soc_frame(ui, avg, bol):
    bits=(1000<<10)|(avg<<30)|(bol<<40)
    return bits.to_bytes(8,'little')
battery_add(0,0x292,soc_frame(1000,991,1),'charging')
battery_add(1000,0x292,soc_frame(1000,992,257),'charging')
for mux,val in ((0,10000),(0,10005),(2,2000),(2,2000),(3,5000),(3,5000),(4,1)):
    t=0 if val in (10000,2000,5000,1) else 1000
    battery_add(t,0x3F2,bytes([mux])+val.to_bytes(4,'little')+b'\0\0\0','charging')
for t in (0,1000): battery_add(t,0x332,bytes([0,0,135,134,135,0,0,0]),'charging')
battery_add(500,0, b'', 'charging','PHASE')
for mux in range(36):
    v=33200
    battery_add(600+mux,0x401,bytes([mux,0])+v.to_bytes(2,'little')*3,'charging')
for mux in (0,1,2): battery_add(700,0x352,bytes([mux])+b'\0'*7,'charging')
with tempfile.TemporaryDirectory() as temp:
    path=Path(temp)/'battery.csv'
    battery_rows.sort(key=lambda r:(int(r['uptime_ms']),r['event']))
    with path.open('w',newline='',encoding='utf-8') as f:
        writer=csv.DictWriter(f,fieldnames=BATTERY_FIELDS);writer.writeheader();writer.writerows(battery_rows)
    report=analyzer.analyze_capture(path)
assert report['captureFormat']=='firmware-battery-capture'
assert report['energySignCrosscheck']['negativeCurrentMeansChargingForThisCapture'] is True
assert report['dcr']['status']=='unavailable'
assert report['bolFieldConsistency']['status']=='inconsistent'
assert report['unmappedEnergyCounterMuxes']=={}
assert 'module1-discharge' in report['moduleEnergyCounters']
assert analyzer.decode_energy_counter_3f2(bytes([11,0,0,0,0,0,0,0]))['values'].keys()=={'module4-ac-charge','module4-dc-charge'}
main={0:[(0,10000),(1000,10076)]}
mods={f'module{i}-ac-charge':[(0,1000),(1000,v)] for i,v in enumerate((1018,1020,1020,1018),1)}
assert analyzer._module_counter_crosscheck(main,mods)['moduleAcCountersAgree']
segments=analyzer._infer_motion_segments([(0,0,358000),(1000,20000,358000),(2000,50000,358000),(3000,-20000,358000)],
                                         [(0,0.0),(1000,5.0),(2000,10.0),(3000,5.0)],
                                         [(0,0,0),(1000,10,0),(2000,20,0),(3000,0,0)],0)
assert [x['label'] for x in segments]==['stationary_low_current','acceleration_candidate','negative_current_deceleration_candidate']
assert report['phaseEvents'][0]['phase']=='charging'
# Exercise drive/regen cross-check and inferred motion phases in the battery CSV path.
rows_drive=[]
def add_drive(t, can_id, data):
    rows_drive.append({'segment_id':'1','label_slot':'NONE','label':'MOTION','phase':'idle',
                       'relative_ms':str(t),'trigger_uptime_ms':str(t),'snapshot_uptime_ms':str(t),
                       'frame_age_ms':'0','physical_bus':'CAN 1','bus_role':'BODY','source':'RX',
                       'tx_ok':'-1','id':f'0x{can_id:03X}','dlc':str(len(data)),
                       'raw':' '.join(f'{x:02X}' for x in data)})
for t in range(0,8001,10):
    cur=0 if t<3000 else (50000 if t<6000 else -30000)
    add_drive(t,0x132,pack_frame(cur))
for t,kmh in ((0,0),(2000,0),(3000,0),(4000,10),(5000,30),(6000,60),(7000,30),(8000,0)):
    raw=(int(round((kmh*100+4000)/8)))
    add_drive(t,0x257,((raw<<12)).to_bytes(8,'little'))
for t,percent in ((0,0),(2000,0),(3000,20),(4000,35),(5000,0),(6000,0),(7000,0),(8000,0)):
    bits=(int(percent/0.4)<<32)|(2<<19)
    add_drive(t,0x118,bits.to_bytes(8,'little'))
for t,avg in ((0,993),(8000,992)):
    add_drive(t,0x292,((1000<<10)|(avg<<30)|(513<<40)).to_bytes(8,'little'))
for mux,a,b in ((3,10000,10015),(2,2000,2006)):
    add_drive(0,0x3F2,bytes([mux])+a.to_bytes(4,'little')+b'\0\0\0')
    add_drive(8000,0x3F2,bytes([mux])+b.to_bytes(4,'little')+b'\0\0\0')
with tempfile.TemporaryDirectory() as temp:
    path=Path(temp)/'motion.csv'
    rows_drive.sort(key=lambda r:(int(r['snapshot_uptime_ms']),r['id']))
    with path.open('w',newline='',encoding='utf-8') as f:
        writer=csv.DictWriter(f,fieldnames=FIELDS);writer.writeheader();writer.writerows(rows_drive)
    motion_report=analyzer.analyze_capture(path)
assert motion_report['energySignCrosscheck']['counterType']=='drive-regen'
assert motion_report['energySignCrosscheck']['positiveCurrentMeansDischargeForThisCapture']
assert motion_report['energySignCrosscheck']['negativeCurrentMeansRegenForThisCapture']
labels={x['label'] for x in motion_report['motionContext']['inferredSegments']}
assert 'acceleration_candidate' in labels and 'negative_current_deceleration_candidate' in labels
print('PASS: both CSV schemas replay; module-counter cross-check, drive/regen energy signs, inferred motion, and BOL validity gates')
