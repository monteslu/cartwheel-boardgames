"""Check committed frames against map data and each other. Pass a Cartwheel source checkout."""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(sys.argv[1]).resolve() / 'tools'))
from visual_audit import inspect, pixels

root = Path(__file__).resolve().parents[1]
gallery = root / 'docs/gallery'
maps = json.loads((root / 'games/lampline/data/maps.json').read_text())
report = {}
for index, board in enumerate(maps):
    labels = json.loads((root / f'tests/gallery/{index}.json').read_text())
    expected = [c['name'] for c in board['cities']]
    frame = pixels(gallery / f'maps/{index}.webp')
    assert frame.shape == (1080, 1920, 3)
    report[board['key']] = inspect(frame, labels, expected=expected)
    # Deliberately omit a city, move its marker and overlap two plates.
    bad = [dict(labels[0], marker=[0, 0]), dict(labels[1], box=labels[0]['box']), *labels[2:-1]]
    detected = {entry['issue'] for entry in inspect(frame, bad, expected=expected)['issues']}
    if not {'missing label', 'detached marker', 'overlap'}.issubset(detected):
        raise RuntimeError('Map controls failed on '+board['key'])

games = [line.split()[0] for line in (root/'games.txt').read_text().splitlines() if line.strip() and not line.startswith('#')]
for game in games:
    frame = pixels(gallery / f'webgpu/{game}.webp')
    assert frame.shape == (1080, 1920, 3)
    report[game] = inspect(frame, reference=pixels(gallery / f'gl/{game}.webp'), material=True)

out = root/'out/gallery-audit.json'
out.parent.mkdir(exist_ok=True)
out.write_text(json.dumps(report, indent=2)+'\n')
issues = {key: row['issues'] for key, row in report.items() if row['issues']}
print(len(games), 'pairs,', sum(len(row['labels']) for row in report.values()), 'labels,', len(issues), 'flagged')
if issues:
    for key, problem in issues.items():
        print(key, problem[:3])
    sys.exit(1)
