from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
ACTIVE_SUFFIXES={'.h','.ino','.cpp','.c','.md','.html','.js','.py','.ps1','.cmd','.yml'}
HISTORICAL_OLD_ADDRESS={
    Path('CHANGELOG.md'),
    Path('VALIDATION.md'),
    Path('tests/fixtures/settings_v3291_reference.html'),
    Path('docs/network/AP_ADDRESS_MIGRATION.md'),
}
OLD_TOKENS=('192.168.4.1','192.168.4.0/24','192,168,4','192, 168, 4',
            '0xC0A80401','0x0104A8C0','3232236545','17006016')
residual=[]
for p in ROOT.rglob('*'):
    if not p.is_file() or p.suffix.lower() not in ACTIVE_SUFFIXES:
        continue
    if any(part in {'p4live','.git','__pycache__'} for part in p.parts):
        continue
    text=p.read_text(encoding='utf-8',errors='ignore')
    hits=[token for token in OLD_TOKENS if token in text]
    if hits and p.relative_to(ROOT) not in HISTORICAL_OLD_ADDRESS and p.relative_to(ROOT)!=Path('tests/test_ap_address_migration.py'):
        residual.append((str(p.relative_to(ROOT)),hits))
assert not residual,residual

config=(ROOT/'ap_network_config_pure.h').read_text()
for value in ('{100, 64, 66, 1}','{255, 255, 255, 0}','{100, 64, 66, 2}','{100, 64, 66, 12}'):
    assert value in config,value
network=(ROOT/'p4_network.h').read_text()
assert 'P4_AP_IPV4' in network and 'P4_AP_GATEWAY_IPV4' in network and 'P4_AP_NETMASK_IPV4' in network
assert 'P4_AP_DHCP_LEASE_START_IPV4' in network
assert 'udp.begin(apAddress,53)' in (ROOT/'dns_allowlist.h').read_text()
assert 'AP_STA_SUBNET_OVERLAP_NAPT_DISABLED' in (ROOT/'web_api.h').read_text()
print('PASS: AP defaults/DHCP pool use 100.64.66.0/24; active source has no old literal/integer address; DNS binds runtime AP IP; STA overlap is surfaced')
