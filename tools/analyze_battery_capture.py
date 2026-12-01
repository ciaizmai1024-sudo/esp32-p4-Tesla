#!/usr/bin/env python3
"""Offline, read-only analyzer for ResearchCapture CSVs containing Tesla battery CAN.

No CAN interaction. Raw capture rows are never copied to the output. Battery
capacity/SOH is deliberately not inferred from a short drive trace.
"""
from __future__ import annotations
import argparse
import bisect
import csv
import json
import math
import statistics
from collections import Counter, defaultdict
from pathlib import Path

EXPECTED_BRICKS = 108
LOW_CURRENT_MA = 10_000
MIN_REST_MS = 2_000
MIN_STEP_MA = 30_000
STABLE_MS = 500
STABLE_RANGE_MA = 10_000
STABLE_CENTER_MA = 5_000
MAX_PAIR_MS = 5_000


def _time(row):
    try:
        return int(row['snapshot_uptime_ms']) - int(row.get('frame_age_ms') or 0)
    except (ValueError, TypeError, KeyError):
        try:
            return int(row['relative_ms'])
        except (ValueError, TypeError, KeyError):
            return None


def decode_pack(data: bytes):
    if len(data) < 6:
        return None
    raw_current = int.from_bytes(data[2:4], 'little', signed=True)
    return {'voltage_mV': int.from_bytes(data[0:2], 'little') * 10,
            'current_mA': -raw_current * 100}


def decode_bricks(data: bytes):
    if len(data) != 8 or data[0] > 35:
        return []
    mux = data[0]
    indices = (34, 33, 35) if mux == 11 else (mux * 3, mux * 3 + 1, mux * 3 + 2)
    out = []
    for n, brick in enumerate(indices):
        raw = int.from_bytes(data[2 + 2 * n:4 + 2 * n], 'little')
        if 0 < raw <= 45000:
            out.append((brick, raw))
    return out


ENERGY_COUNTER_MAIN_NAMES = {0: 'ac-charge', 1: 'dc-charge', 2: 'regen', 3: 'drive-discharge'}

def decode_energy_counter_3f2(data: bytes):
    if len(data) != 8:
        return None
    mux=data[0]&0x0F; bits=int.from_bytes(data,'little')
    if mux<=3:
        value=(bits>>8)&0xFFFFFFFF
        return {'mux':mux,'values':{} if value==0xFFFFFFFF else {ENERGY_COUNTER_MAIN_NAMES[mux]:value}}
    if 4<=mux<=11:
        low_raw=(bits>>8)&0x0FFFFFFF
        high=(bits>>36)&0x0FFFFFFF
        if low_raw==0x0FFFFFFF or high==0x0FFFFFFF:return {'mux':mux,'values':{}}
        low=low_raw
        if low&(1<<27): low-=1<<28
        module=(mux-4)//2+1
        if (mux-4)%2==0:
            names=(f'module{module}-discharge',f'module{module}-charge')
        else:
            names=(f'module{module}-ac-charge',f'module{module}-dc-charge')
        return {'mux':mux,'values':{names[0]:low,names[1]:high}}
    return {'mux':mux,'values':{}}


def _counter_summary(samples):
    if not samples:return None
    samples=sorted(samples)
    return {'samples':len(samples),'startKwh':samples[0][1]/1000.0,'endKwh':samples[-1][1]/1000.0,
            'deltaKwh':(samples[-1][1]-samples[0][1])/1000.0}


def _module_counter_crosscheck(counters,modules):
    streams=[counters.get(0,[])]+[modules.get(f'module{i}-ac-charge',[]) for i in range(1,5)]
    if any(not x for x in streams):return None
    start=max(x[0][0] for x in streams);end=min(x[-1][0] for x in streams)
    if end<=start:return None
    aligned=[]
    for samples in streams:
        a,b=_counter_at(samples,start),_counter_at(samples,end)
        if a is None or b is None:return None
        aligned.append((b-a)/1000.0) # raw counter milli-kWh -> kWh
    main_delta=aligned[0];module_ac=sum(aligned[1:])
    if abs(main_delta)<0.001 and abs(module_ac)<0.001:return None
    mismatch=abs(main_delta-module_ac)/max(abs(main_delta),0.001)
    return {'commonStartMs':start,'commonEndMs':end,'systemAcDeltaKwh':main_delta,
            'sumModuleAcDeltaKwh':module_ac,'relativeMismatch':mismatch,
            'moduleAcCountersAgree':mismatch<=0.05}


def decode_vehicle_speed(data: bytes):
    if len(data)<8:return None
    raw=(int.from_bytes(data,'little')>>12)&0xFFF
    if not 500<=raw<4095:return None
    centi=raw*8-4000
    return centi/100.0 if 0<=centi<=28500 else None


def decode_drive_context(data: bytes):
    if len(data)<8:return None
    bits=int.from_bytes(data,'little')
    return {'acceleratorPercent':((bits>>32)&0xFF)*0.4,'brakeState':(bits>>19)&3}


def _infer_motion_segments(currents,speeds,drivers,capture_start_uptime):
    bins=defaultdict(lambda:{'currents':[],'speeds':[],'pedals':[]})
    for t,i,_v in currents:bins[t//1000]['currents'].append(i/1000.0)
    for t,v in speeds:
        if v is not None:bins[t//1000]['speeds'].append(v)
    for t,accel,_brake in drivers:bins[t//1000]['pedals'].append(accel)
    seconds=sorted(bins);classified=[];previous_speed=None;previous_sec=None
    for sec in seconds:
        b=bins[sec]
        if not b['currents']:continue
        current=statistics.mean(b['currents']);speed=statistics.mean(b['speeds']) if b['speeds'] else None
        pedal=statistics.mean(b['pedals']) if b['pedals'] else 0.0
        delta=(speed-previous_speed) if speed is not None and previous_speed is not None and previous_sec==sec-1 else 0.0
        label='other'
        if speed is not None and speed<=1.0 and abs(current)<10.0:label='stationary_low_current'
        elif speed is not None and delta>=2.0 and pedal>=3.0 and current>=10.0:label='acceleration_candidate'
        elif speed is not None and delta<=-2.0 and current<=-10.0:label='negative_current_deceleration_candidate'
        classified.append({'second':sec,'label':label,'currentA':current,'speedKph':speed,'acceleratorPercent':pedal})
        if speed is not None:previous_speed=speed;previous_sec=sec
        else:previous_sec=None
    segments=[]
    for item in classified:
        if item['label']=='other':continue
        start_uptime=item['second']*1000
        if segments and segments[-1]['label']==item['label'] and segments[-1]['endUptimeMs']==start_uptime:
            seg=segments[-1];seg['endUptimeMs']+=1000;seg['seconds']+=1
            seg['_currents'].append(item['currentA']);seg['_speeds'].append(item['speedKph']);seg['_pedals'].append(item['acceleratorPercent'])
        else:
            segments.append({'label':item['label'],'startUptimeMs':start_uptime,'endUptimeMs':start_uptime+1000,'seconds':1,
                             '_currents':[item['currentA']],'_speeds':[item['speedKph']],'_pedals':[item['acceleratorPercent']]})
    for seg in segments:
        seg['startElapsedMs']=seg['startUptimeMs']-capture_start_uptime
        seg['endElapsedMs']=seg['endUptimeMs']-capture_start_uptime
        seg['meanCurrentA']=statistics.mean(seg.pop('_currents'))
        ss=[x for x in seg.pop('_speeds') if x is not None]
        seg['speedStartKph']=ss[0] if ss else None;seg['speedEndKph']=ss[-1] if ss else None
        seg['meanAcceleratorPercent']=statistics.mean(seg.pop('_pedals'))
        seg.pop('startUptimeMs');seg.pop('endUptimeMs')
    return segments


def _percentile(values, pct):
    if not values:
        return None
    ordered = sorted(values)
    # Nearest-rank percentile, 1-based.
    idx = max(0, math.ceil(pct * len(ordered)) - 1)
    return ordered[min(idx, len(ordered) - 1)]


def _median_mad(values):
    if not values:
        return None, None
    med = statistics.median(values)
    return med, statistics.median(abs(v - med) for v in values)


def _low_current_windows(currents):
    windows = []
    start = prev = None
    for t, current, _voltage in currents:
        if abs(current) < LOW_CURRENT_MA and (prev is None or t - prev <= 30):
            if start is None:
                start = t
        else:
            if start is not None and prev is not None and prev - start >= 100:
                windows.append((start, prev, prev - start))
            start = t if abs(current) < LOW_CURRENT_MA else None
        prev = t
    if start is not None and prev is not None and prev - start >= 100:
        windows.append((start, prev, prev - start))
    return windows


def _stable_loaded_windows(currents):
    times = [x[0] for x in currents]
    raw = []
    for i, (t, _current, _voltage) in enumerate(currents):
        end = bisect.bisect_left(times, t + STABLE_MS)
        window = currents[i:end]
        if len(window) < 40 or window[-1][0] - window[0][0] < STABLE_MS - 50:
            continue
        values = [x[1] for x in window]
        if max(values) - min(values) > STABLE_RANGE_MA:
            continue
        center = int(statistics.median(values))
        if abs(center) < MIN_STEP_MA:
            continue
        raw.append((t, window[-1][0], center))
    # Collapse the overlapping 500 ms windows into event plateaus.
    merged = []
    for item in raw:
        if (merged and item[0] <= merged[-1][1] + 30 and
                abs(item[2] - merged[-1][2]) <= STABLE_CENTER_MA):
            a, b, center = merged[-1]
            merged[-1] = (a, max(b, item[1]), int((center + item[2]) / 2))
        else:
            merged.append(item)
    return merged


def _counter_at(samples, t):
    times = [x[0] for x in samples]
    i = bisect.bisect_left(times, t)
    if i < len(samples) and samples[i][0] == t:
        return float(samples[i][1])
    if i == 0 or i >= len(samples):
        return None
    t0, v0 = samples[i - 1]; t1, v1 = samples[i]
    if t1 <= t0 or v1 < v0:
        return None
    return v0 + (v1 - v0) * (t - t0) / (t1 - t0)


def _integrate_energy_wh(currents, start_ms, end_ms):
    if end_ms <= start_ms:
        return {'positiveWh': 0.0, 'negativeWh': 0.0, 'netWh': 0.0, 'validIntervals': 0, 'gaps': 0}
    times = [x[0] for x in currents]
    first = max(0, bisect.bisect_right(times, start_ms) - 1)
    positive = negative = 0.0
    valid = gaps = 0
    for a, b in zip(currents[first:], currents[first + 1:]):
        ta, ia, va = a
        tb, ib, vb = b
        if ta >= end_ms:
            break
        if tb <= start_ms or tb <= ta:
            continue
        if tb - ta > 1000:
            gaps += 1
            continue
        x, y = max(ta, start_ms), min(tb, end_ms)
        if y <= x:
            continue
        # Linear interpolation at interval clipping boundaries.
        def interp(t, index):
            return a[index] + (b[index] - a[index]) * (t - ta) / (tb - ta)
        ix, iy = interp(x, 1), interp(y, 1)
        vx, vy = interp(x, 2), interp(y, 2)
        p0_w, p1_w = vx * ix / 1_000_000.0, vy * iy / 1_000_000.0
        e_wh = ((p0_w + p1_w) / 2.0) * (y - x) / 3_600_000.0
        if e_wh >= 0:
            positive += e_wh
        else:
            negative += e_wh
        valid += 1
    return {'positiveWh': positive, 'negativeWh': negative,
            'netWh': positive + negative, 'validIntervals': valid, 'gaps': gaps}


def _dcr_candidates(currents, temperatures, brick_observations):
    low_windows = _low_current_windows(currents)
    plateaus = _stable_loaded_windows(currents)
    current_times = [x[0] for x in currents]
    temp_times = [x[0] for x in temperatures]
    by_brick = defaultdict(list)
    for o in brick_observations:
        by_brick[o['brick']].append(o)

    events = []
    for low_start, low_end, rest_ms in low_windows:
        baseline = {}
        for brick, seq in by_brick.items():
            candidates = [x for x in seq if low_start <= x['timeMs'] <= low_end and
                          x['currentMilliA'] is not None and abs(x['currentMilliA']) < LOW_CURRENT_MA and
                          x['temperatureHalfC'] is not None]
            if candidates:
                baseline[brick] = candidates[-1]
        for load_start, load_end, load_current in plateaus:
            if load_start < low_end or load_start - low_end > MAX_PAIR_MS:
                continue
            if not baseline:
                continue
            baseline_center = int(statistics.median(x['currentMilliA'] for x in baseline.values()))
            if abs(load_current - baseline_center) < MIN_STEP_MA:
                continue
            pairs = []
            for brick, before in baseline.items():
                seq = by_brick[brick]
                for after in seq:
                    if after['timeMs'] < load_start:
                        continue
                    if after['timeMs'] > min(load_end, low_end + MAX_PAIR_MS):
                        break
                    if after['currentMilliA'] is None or abs(after['currentMilliA'] - load_current) > STABLE_CENTER_MA:
                        continue
                    dt = after['currentSampleMs'] - before['currentSampleMs']
                    di = after['currentMilliA'] - before['currentMilliA']
                    if not 100 <= dt <= MAX_PAIR_MS or abs(di) < MIN_STEP_MA:
                        continue
                    if abs(after['temperatureHalfC'] - before['temperatureHalfC']) > 10:
                        continue
                    dv_raw = after['voltageRaw'] - before['voltageRaw']
                    if abs(dv_raw) < 2:
                        continue
                    resistance_uohm = abs(dv_raw) * 100_000.0 / abs(di)
                    if 10 <= resistance_uohm <= 50_000:
                        pairs.append({'brick': brick, 'resistanceMicroOhm': resistance_uohm,
                                      'deltaCurrentMilliA': di, 'deltaVoltageRaw': dv_raw,
                                      'sampleDeltaMs': dt})
                        break
            if not pairs:
                continue
            values = [x['resistanceMicroOhm'] for x in pairs]
            median, mad = _median_mad(values)
            expected_coverage = len(set(x['brick'] for x in pairs)) / EXPECTED_BRICKS
            events.append({'baselineStartMs': low_start, 'baselineEndMs': low_end,
                           'baselineStableMs': rest_ms, 'loadStartMs': load_start,
                           'loadEndMs': load_end, 'loadCurrentMedianMilliA': load_current,
                           'sampleCount': len(pairs), 'brickCoverage': expected_coverage,
                           'medianMicroOhm': median, 'madMicroOhm': mad,
                           'p5MicroOhm': _percentile(values, .05),
                           'p95MicroOhm': _percentile(values, .95),
                           'exploratoryHighDeviationBricksNotDiagnostic': sorted(
                               [x['brick'] for x in pairs if mad and x['resistanceMicroOhm'] > median + 3 * mad]),
                           'pairs': pairs})
    for event in events:
        event['eligible'] = (event['baselineStableMs'] >= MIN_REST_MS and
                             event['brickCoverage'] >= .95 and
                             event['loadEndMs'] - event['loadStartMs'] >= STABLE_MS)
    return low_windows, events


def analyze_firmware_battery_capture(path):
    current_raw, soc, temperatures, counters, module_counters = [], [], [], defaultdict(list), defaultdict(list)
    speeds, driver_samples = [], []
    brick_raw, counts, phase_counts = [], Counter(), Counter()
    phase_events, unknown_352, unknown_counter_mux = [], Counter(), Counter()
    bol_samples, minmax_samples = [], []
    rows_total = can_rows = 0
    elapsed_values = [];capture_start_uptimes=[]
    with open(path, newline='', encoding='utf-8-sig') as src:
        reader = csv.DictReader(src)
        required = {'uptime_ms', 'elapsed_ms', 'event', 'phase', 'id', 'data_hex'}
        if not reader.fieldnames or not required.issubset(reader.fieldnames):
            raise ValueError('CSV is not a supported firmware Battery Capture export')
        for row in reader:
            rows_total += 1
            try:
                t = int(row['uptime_ms']); elapsed = int(row['elapsed_ms'])
            except (ValueError, TypeError):
                continue
            elapsed_values.append(elapsed);capture_start_uptimes.append(t-elapsed)
            if row.get('event') == 'PHASE':
                phase_events.append({'uptimeMs': t, 'elapsedMs': elapsed, 'phase': row.get('phase') or 'UNKNOWN'})
                continue
            if row.get('event') != 'CAN' or row.get('bus_role') not in ('BODY', 'VEHICLE'):
                continue
            try:
                can_id = int(row['id'], 16); data = bytes.fromhex(row['data_hex'])
            except (ValueError, TypeError, KeyError):
                continue
            can_rows += 1
            if can_id in (0x118,0x132,0x257,0x292,0x332,0x352,0x3F2,0x401):
                counts[can_id] += 1; phase_counts[row.get('phase') or 'UNKNOWN'] += 1
            if can_id == 0x132:
                decoded = decode_pack(data)
                if decoded: current_raw.append((t, decoded['current_mA'], decoded['voltage_mV']))
            elif can_id == 0x292 and len(data) >= 8:
                bits = int.from_bytes(data[:8], 'little')
                soc.append((t, (bits >> 10) & 0x3FF, (bits >> 30) & 0x3FF))
                bol_samples.append((t, (bits >> 40) & 0x3FF))
            elif can_id == 0x257:
                speed=decode_vehicle_speed(data)
                if speed is not None:speeds.append((t,speed))
            elif can_id == 0x118:
                context=decode_drive_context(data)
                if context:driver_samples.append((t,context['acceleratorPercent'],context['brakeState']))
            elif can_id == 0x332 and len(data) >= 6:
                mux = data[0] & 3
                if mux == 0:
                    temperatures.append((t, int(data[4]) - 80))
                elif mux == 1:
                    max_raw = (int.from_bytes(data, 'little') >> 2) & 0xFFF
                    min_raw = (int.from_bytes(data, 'little') >> 16) & 0xFFF
                    minmax_samples.append((t, min_raw * 2, ((int.from_bytes(data, 'little') >> 40) & 0x7F) + 1,
                                           max_raw * 2, ((int.from_bytes(data, 'little') >> 32) & 0x7F) + 1))
            elif can_id == 0x3F2:
                decoded_counter=decode_energy_counter_3f2(data)
                if decoded_counter:
                    for name,value in decoded_counter['values'].items():
                        if decoded_counter['mux']<=3: counters[decoded_counter['mux']].append((t,value))
                        else: module_counters[name].append((t,value))
                    if not decoded_counter['values']: unknown_counter_mux[decoded_counter['mux']]+=1
            elif can_id == 0x352 and data:
                unknown_352[data[0]] += 1
            elif can_id == 0x401:
                for brick, raw in decode_bricks(data): brick_raw.append((t, brick, raw))
    current_raw.sort(); soc.sort(); temperatures.sort(); brick_raw.sort(); bol_samples.sort()
    for samples in counters.values(): samples.sort()
    for samples in module_counters.values(): samples.sort()
    if not current_raw: raise ValueError('No valid BODY/VEHICLE 0x132 samples found')
    current_times = [x[0] for x in current_raw]; temp_times = [x[0] for x in temperatures]
    observations = []; per_brick = defaultdict(list)
    for t, brick, raw in brick_raw:
        i = bisect.bisect_right(current_times, t) - 1
        if i < 0 or t - current_raw[i][0] > 250: continue
        ti = bisect.bisect_right(temp_times, t) - 1
        temp = temperatures[ti][1] if ti >= 0 and t - temp_times[ti] <= 2500 else None
        o = {'timeMs': t, 'brick': brick, 'voltageRaw': raw,
             'currentMilliA': current_raw[i][1], 'currentSampleMs': current_raw[i][0],
             'temperatureHalfC': temp}
        observations.append(o); per_brick[brick].append(raw)
    low_windows, dcr_events = _dcr_candidates(current_raw, temperatures, observations)
    current_values = [x[1] for x in current_raw]; voltage_values = [x[2] for x in current_raw]
    energy_check = None
    ac_delta = counters[0][-1][1]-counters[0][0][1] if len(counters[0])>1 else 0
    if counters[0] and ac_delta>0:
        start, end = counters[0][0][0], counters[0][-1][0]
        counter_start, counter_end = _counter_at(counters[0], start), _counter_at(counters[0], end)
        if end > start and counter_start is not None and counter_end is not None:
            energy = _integrate_energy_wh(current_raw, start, end)
            charge_wh = counter_end - counter_start # raw milli-kWh equals Wh
            mismatch = abs(abs(energy['netWh']) - charge_wh) / max(1.0, abs(charge_wh))
            energy_check = {'counterType': 'ac-charge', 'startMs': start, 'endMs': end,
                            'durationMs': end-start, 'currentIntegralWh': energy,
                            'chargeCounterDeltaWh': charge_wh, 'relativeChargeMismatch': mismatch,
                            'negativeCurrentMeansChargingForThisCapture': energy['netWh'] < 0 and charge_wh > 0 and mismatch <= .20}
    elif len(counters[2])>1 and len(counters[3])>1:
        start=max(counters[2][0][0],counters[3][0][0]);end=min(counters[2][-1][0],counters[3][-1][0])
        drive0,drive1=_counter_at(counters[3],start),_counter_at(counters[3],end)
        regen0,regen1=_counter_at(counters[2],start),_counter_at(counters[2],end)
        if end>start and None not in (drive0,drive1,regen0,regen1):
            energy=_integrate_energy_wh(current_raw,start,end)
            drive_wh=drive1-drive0;regen_wh=regen1-regen0;counter_net=drive_wh-regen_wh
            mismatch=abs(energy['netWh']-counter_net)/max(1.0,abs(counter_net))
            soc_start=next((x for x in reversed(soc) if x[0]<=start),None)
            soc_end=next((x for x in reversed(soc) if x[0]<=end),None)
            soc_decreased=bool(soc_start and soc_end and (soc_end[2]<soc_start[2] or soc_end[1]<soc_start[1]))
            speed_decreased=any(b[1]<a[1] for a,b in zip(speeds,speeds[1:]) if a[1] is not None and b[1] is not None and start<=a[0]<end)
            energy_check={'counterType':'drive-regen','startMs':start,'endMs':end,'durationMs':end-start,
                          'currentIntegralWh':energy,'driveCounterDeltaWh':drive_wh,'regenCounterDeltaWh':regen_wh,
                          'counterNetWh':counter_net,'relativeNetError':mismatch,
                          'positiveCurrentMeansDischargeForThisCapture':energy['netWh']>0 and counter_net>0 and soc_decreased and mismatch<=.20,
                          'negativeCurrentMeansRegenForThisCapture':energy['negativeWh']<0 and regen_wh>0 and speed_decreased and mismatch<=.20}
    bol_change = None
    if bol_samples:
        first_t, first_raw = bol_samples[0]; last_t, last_raw = bol_samples[-1]
        changes = [(t, raw) for t, raw in bol_samples if raw != first_raw]
        bol_unstable=any(abs(raw-first_raw)>5 for _,raw in changes)
        bol_in_range=100<=first_raw<1023 and 100<=last_raw<1023
        bol_status='inconsistent' if bol_unstable else ('out_of_range' if not bol_in_range else 'stable_in_capture')
        bol_change = {'status':bol_status,
                      'firstKwh': first_raw/10.0, 'lastKwh': last_raw/10.0,
                      'observedValuesKwh': sorted({raw/10.0 for _,raw in bol_samples}),
                      'firstChangeMs': changes[0][0] if changes else None,
                      'durationMs': last_t-first_t,
                      'reason': 'BOL-like field changes materially during one capture; not used for capacity/SOH.'}
    per_brick_ranges = {str(b): {'samples': len(v), 'minV': min(v)/10000.0,
                                'maxV': max(v)/10000.0, 'medianV': statistics.median(v)/10000.0}
                        for b, v in per_brick.items()}
    valid_dcr = [e for e in dcr_events if e['eligible']]
    compact_events = [{k:v for k,v in e.items() if k != 'pairs'} for e in dcr_events]
    total_voltage_raw = [v for _, _, v in brick_raw]
    minmax_summary = None
    if minmax_samples:
        spreads=[x[3]-x[1] for x in minmax_samples]
        minmax_summary = {'samples': len(minmax_samples),
                          'latestMinV': minmax_samples[-1][1]/1000.0,
                          'latestMinIndex': minmax_samples[-1][2],
                          'latestMaxV': minmax_samples[-1][3]/1000.0,
                          'latestMaxIndex': minmax_samples[-1][4],
                          'spreadMinMilliV':min(spreads),'spreadMedianMilliV':statistics.median(spreads),
                          'spreadMaxMilliV':max(spreads)}
    elapsed_start = min(elapsed_values) if elapsed_values else None
    elapsed_end = max(elapsed_values) if elapsed_values else None
    capture_start_uptime=int(statistics.median(capture_start_uptimes)) if capture_start_uptimes else 0
    motion_segments=_infer_motion_segments(current_raw,speeds,driver_samples,capture_start_uptime)
    return {
        'input': Path(path).name, 'captureFormat': 'firmware-battery-capture',
        'captureRecords': rows_total, 'canFrames': can_rows,
        'durationMs': elapsed_end-elapsed_start if elapsed_start is not None else 0,
        'evidenceScope': 'BODY/VEHICLE RX only; no raw frames included in report',
        'captureElapsedStartMs': min(elapsed_values) if elapsed_values else None,
        'captureElapsedEndMs': max(elapsed_values) if elapsed_values else None,
        'ringAtCapacity': rows_total >= 16384,
        'phaseCounts': dict(phase_counts), 'phaseEvents': phase_events,
        'motionContext': {'speedSamples':len(speeds),'speedMinKph':min((x[1] for x in speeds),default=None),
                          'speedMaxKph':max((x[1] for x in speeds),default=None),
                          'maxAcceleratorPercent':max((x[1] for x in driver_samples),default=None),
                          'inferredSegments':motion_segments},

        'frameCounts': {f'0x{k:03X}': counts[k] for k in (0x118,0x132,0x257,0x292,0x332,0x352,0x3F2,0x401)},
        'unverified352Muxes': {str(k):v for k,v in unknown_352.items()},
        'unmappedEnergyCounterMuxes': {str(k):v for k,v in unknown_counter_mux.items()},
        'moduleEnergyCounters': {k:_counter_summary(v) for k,v in module_counters.items()},
        'moduleCounterCrosscheck': _module_counter_crosscheck(counters,module_counters),
        'packCurrent': {'minA': min(current_values)/1000.0, 'maxA': max(current_values)/1000.0,
                        'meanA': statistics.mean(current_values)/1000.0, 'medianA': statistics.median(current_values)/1000.0,
                        'voltageMinV': min(voltage_values)/1000.0, 'voltageMaxV': max(voltage_values)/1000.0},
        'soc': {'startPercent': soc[0][1]/10 if soc else None, 'endPercent': soc[-1][1]/10 if soc else None,
                'deltaPercent': (soc[-1][1]-soc[0][1])/10 if soc else None,
                'averageStartPercent': soc[0][2]/10 if soc else None,
                'averageEndPercent': soc[-1][2]/10 if soc else None},
        'bolFieldConsistency': bol_change,
        'temperature': {'samples': len(temperatures),
                        'minC': min((x[1] for x in temperatures), default=0)/2.0 if temperatures else None,
                        'maxC': max((x[1] for x in temperatures), default=0)/2.0 if temperatures else None},
        'brickObservations': {'count':len(brick_raw), 'usableWithFreshCurrent':len(observations),
                              'distinctBricks':len(per_brick), 'minSamplesPerBrick':min(map(len,per_brick.values())) if per_brick else 0,
                              'maxSamplesPerBrick':max(map(len,per_brick.values())) if per_brick else 0,
                              'minV':min(total_voltage_raw)/10000.0 if total_voltage_raw else None,
                              'maxV':max(total_voltage_raw)/10000.0 if total_voltage_raw else None,
                              'spreadMilliV':(max(total_voltage_raw)-min(total_voltage_raw))/10.0 if total_voltage_raw else None,
                              'perBrickVoltageRange':per_brick_ranges, 'bmsMinMax':minmax_summary},
        'energySignCrosscheck': energy_check,
        'lowCurrentWindows': [{'startMs':a,'endMs':b,'durationMs':d} for a,b,d in low_windows],
        'dcr': {'status':'candidate_only' if dcr_events and not valid_dcr else ('eligible_candidate' if valid_dcr else 'unavailable'),
                'minimumRestMs':MIN_REST_MS,'minimumBrickCoverage':.95,
                'reason':'No qualifying <10 A baseline followed by a stable >=30 A load transition.' if not dcr_events else
                         'Candidate did not meet baseline-duration/coverage thresholds.' if not valid_dcr else None,
                'candidateEvents':compact_events,'eligibleEvents':len(valid_dcr)},
        'capacityAndSoh': {'status':'unavailable','reason':f"SOC UI delta {((soc[-1][1]-soc[0][1])/10.0 if soc else 0.0):+.1f} pp, average SOC delta {((soc[-1][2]-soc[0][2])/10.0 if soc and len(soc[-1])>2 else 0.0):+.1f} pp over {((elapsed_end-elapsed_start)/1000.0 if elapsed_start is not None else 0.0):.1f} s; not a capacity test."}
    }


def analyze_capture(path):
    with open(path, newline='', encoding='utf-8-sig') as probe:
        headers = set(next(csv.reader(probe), []))
    if {'uptime_ms','elapsed_ms','data_hex','event'}.issubset(headers):
        return analyze_firmware_battery_capture(path)
    current_raw, soc, temperatures, counters, module_counters = [], [], [], defaultdict(list), defaultdict(list)
    speeds, driver_samples = [], []
    brick_raw, counts, phase_counts = [], Counter(), Counter()
    with open(path, newline='', encoding='utf-8-sig') as src:
        reader = csv.DictReader(src)
        required = {'bus_role', 'source', 'id', 'raw'}
        if not reader.fieldnames or not required.issubset(reader.fieldnames):
            raise ValueError('CSV is not a supported ResearchCapture export (missing standard columns)')
        for row in reader:
            if row.get('source') != 'RX' or row.get('bus_role') not in ('BODY', 'VEHICLE'):
                continue
            try:
                can_id = int(row['id'], 16)
                data = bytes.fromhex(row['raw'])
            except (ValueError, TypeError, KeyError):
                continue
            t = _time(row)
            if t is None:
                continue
            if can_id in (0x118,0x132,0x257,0x292,0x332,0x352,0x3F2,0x401):
                counts[can_id] += 1
                phase_counts[row.get('phase') or 'UNKNOWN'] += 1
            if can_id == 0x132:
                decoded = decode_pack(data)
                if decoded:
                    current_raw.append((t, decoded['current_mA'], decoded['voltage_mV']))
            elif can_id == 0x292 and len(data) >= 8:
                bits = int.from_bytes(data[:8], 'little')
                soc.append((t, (bits >> 10) & 0x3FF, (bits >> 30) & 0x3FF))
            elif can_id == 0x332 and len(data) >= 6 and (data[0] & 3) == 0:
                temperatures.append((t, int(data[4]) - 80))
            elif can_id == 0x257:
                speed=decode_vehicle_speed(data)
                if speed is not None:speeds.append((t,speed))
            elif can_id == 0x118:
                context=decode_drive_context(data)
                if context:driver_samples.append((t,context['acceleratorPercent'],context['brakeState']))
            elif can_id == 0x3F2:
                decoded_counter=decode_energy_counter_3f2(data)
                if decoded_counter:
                    for name,value in decoded_counter['values'].items():
                        if decoded_counter['mux']<=3: counters[decoded_counter['mux']].append((t,value))
                        else: module_counters[name].append((t,value))
            elif can_id == 0x352 and data:
                counts[('0x352_mux', data[0])] += 1
            elif can_id == 0x401:
                for brick, raw in decode_bricks(data):
                    brick_raw.append((t, brick, raw))
    current_raw.sort();soc.sort();temperatures.sort();brick_raw.sort();speeds.sort();driver_samples.sort()
    for samples in counters.values():
        samples.sort()
    for samples in module_counters.values():
        samples.sort()
    if not current_raw:
        raise ValueError('No valid BODY/VEHICLE 0x132 pack-current samples found')
    current_times = [x[0] for x in current_raw]
    temp_times = [x[0] for x in temperatures]
    observations = []
    per_brick = defaultdict(list)
    for t, brick, raw in brick_raw:
        i = bisect.bisect_right(current_times, t) - 1
        if i < 0 or t - current_raw[i][0] > 250:
            continue
        ti = bisect.bisect_right(temp_times, t) - 1
        temp = temperatures[ti][1] if ti >= 0 and t - temperatures[ti][0] <= 2500 else None
        obs = {'timeMs': t, 'brick': brick, 'voltageRaw': raw,
               'currentMilliA': current_raw[i][1], 'currentSampleMs': current_raw[i][0],
               'temperatureHalfC': temp}
        observations.append(obs);per_brick[brick].append(raw)
    observations.sort(key=lambda x: x['timeMs'])

    low_windows, dcr_events = _dcr_candidates(current_raw, temperatures, observations)
    current_values = [x[1] for x in current_raw]
    voltage_values = [x[2] for x in current_raw]
    current_min, current_max = min(current_values), max(current_values)
    duration = current_raw[-1][0] - current_raw[0][0]

    # Align the power/current integral to the overlapping observed drive and regen counter interval.
    energy_check = None
    if counters[2] and counters[3]:
        start = max(counters[2][0][0], counters[3][0][0])
        end = min(counters[2][-1][0], counters[3][-1][0])
        drive_start, drive_end = _counter_at(counters[3], start), _counter_at(counters[3], end)
        regen_start, regen_end = _counter_at(counters[2], start), _counter_at(counters[2], end)
        if end > start and None not in (drive_start, drive_end, regen_start, regen_end):
            energy = _integrate_energy_wh(current_raw, start, end)
            # Counter raw unit is milli-kWh, numerically equal to Wh.
            drive_wh = float(drive_end - drive_start)
            regen_wh = float(regen_end - regen_start)
            counter_net_wh = drive_wh - regen_wh
            denom = max(1.0, abs(counter_net_wh))
            relative_error = abs(energy['netWh'] - counter_net_wh) / denom
            start_soc = next((v for t, *v in reversed(soc) if t <= start), None)
            end_soc = next((v for t, *v in reversed(soc) if t <= end), None)
            soc_decreased=bool(start_soc and end_soc and (end_soc[0]<start_soc[0] or (len(start_soc)>1 and end_soc[1]<start_soc[1])))
            relative_error = abs(energy['netWh']-counter_net_wh)/max(1.0,abs(counter_net_wh))
            speed_decreased=any(b[1]<a[1] for a,b in zip(speeds,speeds[1:]) if a[1] is not None and b[1] is not None and start<=a[0]<end)
            direction_confirmed=(energy['netWh']>0 and counter_net_wh>0 and soc_decreased and relative_error<=.20)
            regen_confirmed=(energy['negativeWh']<0 and regen_wh>0 and speed_decreased and relative_error<=.20)
            energy_check = {'counterType':'drive-regen','startMs':start,'endMs':end,'durationMs':end-start,
                            'currentIntegralWh':energy,'driveCounterDeltaWh':drive_wh,
                            'regenCounterDeltaWh':regen_wh,'counterNetWh':counter_net_wh,
                            'relativeNetError':relative_error,
                            'socStartPercent':start_soc[0]/10 if start_soc else None,
                            'socEndPercent':end_soc[0]/10 if end_soc else None,
                            'socAvgStartPercent':start_soc[1]/10 if start_soc and len(start_soc)>1 else None,
                            'socAvgEndPercent':end_soc[1]/10 if end_soc and len(end_soc)>1 else None,
                            'positiveCurrentMeansDischargeForThisCapture':direction_confirmed,
                            'negativeCurrentMeansRegenForThisCapture':regen_confirmed}

    observations_count = Counter(x[1] for x in brick_raw)
    brick_ranges = {}
    for brick, vals in per_brick.items():
        brick_ranges[str(brick)] = {'samples': len(vals), 'minV': min(vals) / 10000,
                                    'maxV': max(vals) / 10000,
                                    'medianV': statistics.median(vals) / 10000}
    valid_dcr = [x for x in dcr_events if x['eligible']]
    # Omit per-pair raw data from public output; retain only compact aggregate results.
    compact_events = [{k: v for k, v in event.items() if k != 'pairs'} for event in dcr_events]
    return {
        'input': Path(path).name,
        'evidenceScope': 'BODY/VEHICLE RX only; no raw frames included in report',
        'durationMs': duration,
        'frameCounts': {f'0x{k:03X}': counts[k] for k in (0x132, 0x292, 0x332, 0x352, 0x3F2, 0x401)},
        'phaseCounts': dict(phase_counts),
        'motionContext': {'speedSamples':len(speeds),'speedMinKph':min((x[1] for x in speeds),default=None),
                          'speedMaxKph':max((x[1] for x in speeds),default=None),
                          'maxAcceleratorPercent':max((x[1] for x in driver_samples),default=None),
                          'inferredSegments':_infer_motion_segments(current_raw,speeds,driver_samples,current_raw[0][0])},
        'packCurrent': {'minA': current_min / 1000, 'maxA': current_max / 1000,
                        'meanA': statistics.mean(current_values) / 1000,
                        'medianA': statistics.median(current_values) / 1000,
                        'voltageMinV': min(voltage_values) / 1000,
                        'voltageMaxV': max(voltage_values) / 1000},
        'soc': {'startPercent': soc[0][1]/10 if soc else None,
                'endPercent': soc[-1][1]/10 if soc else None,
                'deltaPercent': (soc[-1][1]-soc[0][1])/10 if soc else None,
                'averageStartPercent': soc[0][2]/10 if soc and len(soc[0])>2 else None,
                'averageEndPercent': soc[-1][2]/10 if soc and len(soc[-1])>2 else None},
        'temperature': {'samples': len(temperatures),
                        'minC': min((x[1] for x in temperatures), default=None) / 2 if temperatures else None,
                        'maxC': max((x[1] for x in temperatures), default=None) / 2 if temperatures else None},
        'brickObservations': {'count': len(brick_raw), 'usableWithFreshCurrent': len(observations),
                              'distinctBricks': len(per_brick), 'sampleCountsByBrick': dict(observations_count),
                              'perBrickVoltageRange': brick_ranges},
        'energySignCrosscheck': energy_check,
        'lowCurrentWindows': [{'startMs': a, 'endMs': b, 'durationMs': d} for a, b, d in low_windows],
        'dcr': {'status': 'candidate_only' if dcr_events and not valid_dcr else ('eligible_candidate' if valid_dcr else 'unavailable'),
                'minimumRestMs': MIN_REST_MS, 'minimumBrickCoverage': .95,
                'reason': ('No event met both the >=2 s <10 A baseline and >=95% brick coverage gates.'
                           if dcr_events and not valid_dcr else
                           'No qualifying low-load to stable-loaded event was found.' if not dcr_events else None),
                'candidateEvents': compact_events,
                'eligibleEvents': len(valid_dcr)},
        'capacityAndSoh': {'status': 'unavailable',
                           'reason': 'A 60 s drive with 0.2 percentage-point SOC change is not a capacity test; no SOH inferred.'},
        'unverified352Muxes': {str(k[1]): v for k, v in counts.items() if isinstance(k, tuple) and k[0] == '0x352_mux'},
        'moduleEnergyCounters': {k:_counter_summary(v) for k,v in module_counters.items()},
        'moduleCounterCrosscheck': _module_counter_crosscheck(counters,module_counters)
    }


def _print_text(report):
    p = report['packCurrent']; soc = report['soc']; energy = report['energySignCrosscheck']; dcr = report['dcr']
    print(f"Capture: {report['input']} · {report['durationMs']/1000:.1f} s · {report.get('captureFormat','ResearchCapture')}")
    if report.get('captureFormat') == 'firmware-battery-capture':
        print(f"Records: {report['captureRecords']} / ring capacity 16384 · elapsed {report['captureElapsedStartMs']}..{report['captureElapsedEndMs']} ms · ring full={report['ringAtCapacity']}")
    print('Frames:', ', '.join(f"{k}={v}" for k, v in report['frameCounts'].items()))
    print('Capture phase labels:', ', '.join(f"{k}={v}" for k, v in report['phaseCounts'].items()) or 'none')
    selectors = report['unverified352Muxes']
    if selectors:
        print('0x352 observed selector counts (mapping unverified):', ', '.join(f"{k}:{v}" for k, v in sorted(selectors.items())))
    print(f"Pack: current {p['minA']:.1f}..{p['maxA']:.1f} A (mean {p['meanA']:.1f}, median {p['medianA']:.1f}); voltage {p['voltageMinV']:.2f}..{p['voltageMaxV']:.2f} V")
    print(f"SOC: {soc['startPercent']:.1f}% -> {soc['endPercent']:.1f}% ({soc['deltaPercent']:+.1f} pp)")
    print(f"Bricks: {report['brickObservations']['distinctBricks']} observed; {report['brickObservations']['usableWithFreshCurrent']} voltage samples with a fresh current sample")
    if energy and energy.get('counterType') == 'ac-charge':
        e=energy['currentIntegralWh']
        print(f"Charge cross-check: current integral {e['netWh']:.2f} Wh; AC-charge counter +{energy['chargeCounterDeltaWh']:.1f} Wh; mismatch {energy['relativeChargeMismatch']*100:.2f}%")
        print('Negative current = charging for this capture:', 'supported' if energy['negativeCurrentMeansChargingForThisCapture'] else 'not confirmed')
    elif energy and energy.get('counterType')=='drive-regen':
        e=energy['currentIntegralWh']
        print(f"Drive/regen cross-check: integral +{e['positiveWh']:.1f} / {e['negativeWh']:.1f} / net {e['netWh']:.1f} Wh; counters drive {energy['driveCounterDeltaWh']:.1f} / regen {energy['regenCounterDeltaWh']:.1f} / net {energy['counterNetWh']:.1f} Wh; mismatch {energy['relativeNetError']*100:.2f}%")
        print('Positive current = discharge:', 'supported' if energy['positiveCurrentMeansDischargeForThisCapture'] else 'not confirmed',
              '· negative current = regen:', 'supported' if energy['negativeCurrentMeansRegenForThisCapture'] else 'not confirmed')
    elif energy:
        e = energy['currentIntegralWh']
        print(f"Energy cross-check: current integral {e['positiveWh']:.1f} Wh positive / {e['negativeWh']:.1f} Wh negative / {e['netWh']:.1f} Wh net; drive counter {energy['driveCounterDeltaWh']:.1f} Wh; regen {energy['regenCounterDeltaWh']:.1f} Wh; net mismatch {energy['relativeNetError']*100:.2f}%")
        print('Positive current = discharge for this capture:', 'confirmed' if energy['positiveCurrentMeansDischargeForThisCapture'] else 'not confirmed')
    if report.get('bolFieldConsistency'):
        b=report['bolFieldConsistency'];values=b.get('observedValuesKwh',[])
        trace='['+', '.join(f'{v:.1f}' for v in values)+']' if len(values)>2 else f"{b['firstKwh']:.1f} -> {b['lastKwh']:.1f}"
        print(f"0x292 BOL-like field: {b['status']} · {trace} kWh; not used for SOH")
    if report.get('moduleCounterCrosscheck'):
        m=report['moduleCounterCrosscheck']
        print(f"0x3F2 module AC-counter sum {m['sumModuleAcDeltaKwh']:.3f} kWh vs main AC counter {m['systemAcDeltaKwh']:.3f} kWh; mismatch {m['relativeMismatch']*100:.2f}%")
    if report.get('unmappedEnergyCounterMuxes'):
        print('Unmapped 0x3F2 mux counts:', ', '.join(f"{k}:{v}" for k,v in sorted(report['unmappedEnergyCounterMuxes'].items(),key=lambda x:int(x[0]))))
    if report.get('phaseEvents'):
        print('Manual phase marker(s):', ', '.join(f"{x['phase']}@{x['elapsedMs']}ms" for x in report['phaseEvents']))
    motion=report.get('motionContext',{})
    if motion:
        speed_min,speed_max=motion['speedMinKph'],motion['speedMaxKph'];max_accel=motion['maxAcceleratorPercent']
        speed_text=f"{speed_min:.1f}..{speed_max:.1f} km/h" if speed_min is not None and speed_max is not None else 'unavailable'
        accel_text=f"{max_accel:.1f}%" if max_accel is not None else 'unavailable'
        print(f"Motion signals: speed {speed_text}; max accelerator {accel_text}")
        for seg in motion['inferredSegments']:
            print(f"  inferred {seg['label']}: {seg['startElapsedMs']}..{seg['endElapsedMs']} ms, speed {seg['speedStartKph']}→{seg['speedEndKph']} km/h, mean current {seg['meanCurrentA']:.1f} A")
    mm=report.get('brickObservations',{}).get('bmsMinMax')
    if mm:print(f"BMS simultaneous brick spread: {mm['spreadMinMilliV']}..{mm['spreadMaxMilliV']} mV (median {mm['spreadMedianMilliV']} mV); latest min#{mm['latestMinIndex']} {mm['latestMinV']:.3f} V / max#{mm['latestMaxIndex']} {mm['latestMaxV']:.3f} V")
    print('Longest <10 A interval:', f"{max((x['durationMs'] for x in report['lowCurrentWindows']),default=0)} ms")
    print('DCR:', dcr['status'], '—', dcr['reason'] or '')
    if dcr['candidateEvents']:
        event = max(dcr['candidateEvents'], key=lambda x: (x['brickCoverage'], x['sampleCount'], x['baselineStableMs']))
        print(f"  Best exploratory pair set: rest {event['baselineStableMs']} ms, coverage {event['sampleCount']}/{EXPECTED_BRICKS} bricks, median {event['medianMicroOhm']:.0f} µΩ, MAD {event['madMicroOhm']:.0f} µΩ; NOT a validated DCIR/health result")
        if event['exploratoryHighDeviationBricksNotDiagnostic']:
            print('  Exploratory high-deviation brick indices (not diagnoses):', ', '.join(map(str, event['exploratoryHighDeviationBricksNotDiagnostic'])))
    print('Capacity/SOH: N/A —', report['capacityAndSoh']['reason'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv', type=Path)
    parser.add_argument('--json', type=Path, help='write aggregate JSON (no raw CAN frames)')
    args = parser.parse_args()
    report = analyze_capture(args.csv)
    if args.json:
        args.json.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    _print_text(report)

if __name__ == '__main__':
    main()
