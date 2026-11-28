"""Check that normal builds publish Chinese OTA only; optional outputs are gated."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
ps = (root / "Compile-P4-Variants.ps1").read_text()
block = re.search(r"\$configurations = @\((.*?)\n\)", ps, re.S)
assert block, "default target list must be explicit"
assert "@{ Variant = 'postv3'; Chinese = $true }" in block.group(1)
assert "@{ Variant = 'prev3'; Chinese = $true }" in block.group(1)
assert "$false" not in block.group(1), "English is opt-in"
assert "if ($IncludeEnglish)" in ps and "if ($IncludeFullflash)" in ps
assert "$publishFiles = @(\n                @{ Source = \"$sketchName.bin\"; Target = \"$releaseName.OTA.$revision.bin\" }\n            )" in ps
assert "Get-FileHash -LiteralPath $finalPath -Algorithm SHA256" in ps

builder = (root / "tools/build_p4.py").read_text()
assert "default='postv3'" in builder
assert "chinese = not args.english" in builder
assert "digest_path.write_text" in builder
print("PASS: default build is zh-CN OTA only; English/FULLFLASH require explicit opt-in")
