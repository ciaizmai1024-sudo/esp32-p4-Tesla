"""Build a publishable OTA firmware in the persistent p4live tree.

Default target is Chinese REV3.X OTA. Example:
  python3 tools/build_p4.py ota
Explicit REV1.X target:
  python3 tools/build_p4.py ota --variant prev3

Layout:
  p4live/src/<sketch-name>/<sketch-name>.ino
  p4live/build/                 persistent Arduino build/cache directory
  p4live/out/                   compiler artifacts and named OTA firmware
"""
from pathlib import Path
import argparse
import hashlib
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OPTIONS = (
    'FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,'
    'USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio'
)


def stage_sketch(live_root: Path, chinese: bool) -> Path:
    sketches = list(ROOT.glob('*.ino'))
    if len(sketches) != 1:
        raise SystemExit('Expected exactly one root .ino file')
    sketch_file = sketches[0]
    destination = live_root / 'src' / sketch_file.stem
    if destination.exists():
        shutil.rmtree(destination)

    excluded_roots = {
        '.git', 'p4live', 'build', 'build_variants', 'Final-Build',
        '__pycache__', '.pio', 'can_capture'  # local raw vehicle captures are user data, never build inputs
    }

    def ignore(_directory, names):
        return [name for name in names if name in excluded_roots or name.endswith('.pyc')
                or (name.startswith('P4-CAN_NETWORK_DIAGNOSTICS') and name.endswith('.csv'))]

    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(ROOT, destination, ignore=ignore, copy_function=shutil.copy2)
    staged_ino = destination / sketch_file.name
    if not staged_ino.is_file() or destination.name != staged_ino.stem:
        raise SystemExit('Staged sketch directory must have the same name as its .ino file')

    if chinese:
        chinese_source = destination / 'zh-CN' / 'dashboard_source.zh-CN.html'
        if not chinese_source.is_file():
            raise SystemExit(f'Missing Chinese dashboard: {chinese_source}')
        shutil.copy2(chinese_source, destination / 'dashboard_source.html')
        subprocess.run([sys.executable, str(destination / 'tools' / 'build_dashboard.py')],
                       cwd=destination, check=True)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('artifact', choices=('ota',), help='firmware artifact to publish')
    parser.add_argument('--arduino-cli', default='arduino-cli')
    parser.add_argument('--variant', choices=('postv3', 'prev3'), default='postv3')
    parser.add_argument('--live-root', type=Path, default=ROOT / 'p4live')
    parser.add_argument('--clean', action='store_true',
                        help='remove p4live/build before compiling (normally retained)')
    parser.add_argument('--english', action='store_true',
                        help='build the English dashboard instead of the default Chinese dashboard')
    parser.add_argument('--dry-run', action='store_true')
    args = parser.parse_args()

    live_root = args.live_root.resolve()
    build_path = live_root / 'build'
    output_path = live_root / 'out'
    if args.clean and build_path.exists():
        shutil.rmtree(build_path)

    # Keep the tracked English embedded dashboard synchronized before staging.
    subprocess.run([sys.executable, str(ROOT / 'tools' / 'build_dashboard.py')],
                   cwd=ROOT, check=True)
    subprocess.run([sys.executable, str(ROOT / 'tools' / 'build_cockpit.py')],
                   cwd=ROOT, check=True)
    chinese = not args.english
    sketch = stage_sketch(live_root, chinese)
    build_path.mkdir(parents=True, exist_ok=True)
    output_path.mkdir(parents=True, exist_ok=True)

    cli = shutil.which(args.arduino_cli)
    if cli is None:
        candidate = Path(args.arduino_cli).expanduser()
        if candidate.is_file():
            cli = str(candidate.resolve())
        else:
            raise SystemExit(f'arduino-cli not found: {args.arduino_cli}')

    fqbn = f'esp32:esp32:esp32p4:ChipVariant={args.variant},{DEFAULT_OPTIONS}'
    command = [
        cli, 'compile', '--fqbn', fqbn,
        '--build-path', str(build_path),
        '--output-dir', str(output_path),
        str(sketch),
    ]
    sketch_ino = next(sketch.glob('*.ino'))
    revision = 'REV3.X' if args.variant == 'postv3' else 'REV1.X'
    language_suffix = '.zh-CN' if chinese else ''
    ota_name = f'{sketch_ino.stem}{language_suffix}.OTA.{revision}.bin'
    ota_path = output_path / ota_name

    print(f'Sketch: {sketch}')
    print(f'Language: {"zh-CN" if chinese else "English"}')
    print(f'Persistent build: {build_path}')
    print(f'Output: {output_path}')
    print(f'OTA: {ota_path}')
    print('Command:', ' '.join(command))
    if not args.dry_run:
        subprocess.run(command, cwd=ROOT, check=True)
        compiler_ota = output_path / f'{sketch_ino.name}.bin'
        if not compiler_ota.is_file() or compiler_ota.stat().st_size == 0:
            raise SystemExit(f'Missing compiler OTA output: {compiler_ota}')
        shutil.copy2(compiler_ota, ota_path)
        digest = hashlib.sha256(ota_path.read_bytes()).hexdigest()
        digest_path = ota_path.with_name(ota_path.name + '.sha256')
        digest_path.write_text(f'{digest}  {ota_path.name}\n', encoding='ascii')
        print(f'Published OTA: {ota_path} ({ota_path.stat().st_size} bytes)')
        print(f'Published SHA-256: {digest_path} ({digest})')


if __name__ == '__main__':
    main()
