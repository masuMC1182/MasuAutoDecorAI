"""Static sanity checks. This does not compile the Geode native mod."""
import json
from pathlib import Path
root=Path(__file__).resolve().parents[1]
m=json.loads((root/'mod.json').read_text(encoding='utf-8'))
assert m['id']=='masumc.auto-decor'
assert set(m['gd'])=={'win','mac','android','ios'}
assert (root/'src/main.cpp').is_file()
assert (root/'.github/workflows/build.yml').is_file()
print('Manifest and project structure: OK (native build not verified)')
