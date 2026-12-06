"""Bruce .ir files must satisfy the checks the Infrared app applies when it loads a remote.

The limits mirror lib/infrared/signal/infrared_signal.c and
components/furi_hal/furi_hal_infrared.h.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parent / 'fixtures' / 'bruce'
INFRARED_MIN_FREQUENCY = 10000
INFRARED_MAX_FREQUENCY = 1000000
MAX_TIMINGS_AMOUNT = 1024


def parse_ir(text):
    lines = [l.strip() for l in text.splitlines()]
    assert lines[0] == 'Filetype: IR signals file', lines[0]
    assert lines[1] == 'Version: 1', lines[1]
    signals, current = [], None
    for line in lines[2:]:
        if line.startswith('#') or not line:
            continue
        key, _, value = line.partition(':')
        value = value.strip()
        if key == 'name':
            current = {'name': value}
            signals.append(current)
        elif current is not None:
            current[key] = value
    return signals


class BruceIrFiles(unittest.TestCase):
    def test_every_ir_fixture_loads(self):
        files = sorted((ROOT / 'BruceIR').rglob('*.ir'))
        self.assertTrue(files)
        for path in files:
            signals = parse_ir(path.read_text())
            self.assertTrue(signals, path)
            for s in signals:
                self.assertEqual(s['type'], 'raw', path)
                freq = int(s['frequency'])
                duty = float(s['duty_cycle'])
                timings = [int(t) for t in s['data'].split()]
                self.assertTrue(INFRARED_MIN_FREQUENCY <= freq <= INFRARED_MAX_FREQUENCY, path)
                self.assertTrue(0 < duty <= 1.0, path)
                self.assertTrue(0 < len(timings) <= MAX_TIMINGS_AMOUNT, path)
                self.assertTrue(all(t > 0 for t in timings), path)

    def test_mitsubishi_frame_shape(self):
        # 144-bit protocol at 38 kHz: header pair plus mark/space pairs.
        s = parse_ir((ROOT / 'BruceIR/MSZ-AP/Heat_25.ir').read_text())[0]
        self.assertEqual(int(s['frequency']), 38000)
        timings = [int(t) for t in s['data'].split()]
        self.assertGreater(len(timings), 280)
        self.assertEqual(timings[:2], [3500, 1700])

    def test_bruce_sub_fixture_is_a_bruce_file(self):
        text = (ROOT / 'BruceRF/raw_0.sub').read_text().splitlines()
        self.assertEqual(text[0], 'Filetype: Bruce SubGhz File')
        self.assertEqual(text[1], 'Version 1')


if __name__ == '__main__':
    unittest.main()
