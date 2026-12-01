"""Check that normal builds publish Chinese OTA only; optional outputs are gated."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
ps = (root / "Compile-P4-Variants.ps1").read_text()
block = re.search(r"\$configurations = @\((.*?)\n\)", ps, re.S)
assert block, "default target list must be explicit"
assert block.group(1).count("@{ Variant = 'postv3'; Chinese = $true }") == 1
assert "prev3" not in block.group(1), "REV1.X must be opt-in, not a default target"
assert "$false" not in block.group(1), "English is opt-in"
assert "[switch]$IncludeRev1" in ps and "if ($IncludeRev1)" in ps, "REV1.X must remain explicitly selectable"
assert "default='postv3'" in (root / "tools/build_p4.py").read_text()
assert "if ($IncludeEnglish)" in ps and "if ($IncludeFullflash)" in ps
workflow = (root / ".github/workflows/build-ota.yml").read_text()
assert "- variant: postv3" in workflow and "revision: REV3.X" in workflow
assert "- variant: prev3" not in workflow, "CI defaults must build REV3.X only"
assert "$publishFiles = @(\n                @{ Source = \"$sketchName.bin\"; Target = \"$releaseName.OTA.$revision.bin\" }\n            )" in ps
assert "Get-FileHash -LiteralPath $finalPath -Algorithm SHA256" in ps

builder = (root / "tools/build_p4.py").read_text()
assert "default='postv3'" in builder
assert "choices=('postv3', 'prev3')" in builder, "REV1.X remains an explicit variant option"
assert "chinese = not args.english" in builder
assert "digest_path.write_text" in builder
print("PASS: default build is zh-CN OTA only; English/FULLFLASH require explicit opt-in")
