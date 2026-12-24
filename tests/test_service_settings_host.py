"""Exercise the only Lite service-mode command with a fake transport."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
web = (root / 'web_api.h').read_text()
assert 'server.on("/api/service-mode/enter",HTTP_POST,httpServiceSettingsEnter);' in web
assert '/api/service-mode/restore' not in web and '/api/service-mode/anti-restart' not in web
with tempfile.TemporaryDirectory() as td:
    out = Path(td) / 'service'
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++17', '-I', root,
                    root / 'tests/test_service_settings.cpp', '-o', out], check=True)
    subprocess.run([out], check=True)
print('PASS Lite service admission and single dispatch')
