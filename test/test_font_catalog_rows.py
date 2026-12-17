"""The larger font catalog must format visible rows without per-family UI arrays."""
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
header=(ROOT/'src/activities/settings/FontDownloadActivity.h').read_text()
source=(ROOT/'src/activities/settings/FontDownloadActivity.cpp').read_text()
assert 'rowLabels_' not in header and 'rowItems_' not in header, 'Catalog UI tables must not grow with every family'
assert 'props.rowProvider = &FontDownloadActivity::provideRow;' in source
assert 'props.rowProviderCtx = this;' in source
assert 'props.count = static_cast<uint16_t>(listCount());' in source
assert 'formatSizeTo(' in source
print('PASS: catalog uses a bounded visible-row provider rather than per-family row storage')
