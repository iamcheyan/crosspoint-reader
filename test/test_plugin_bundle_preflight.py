#!/usr/bin/env python3
"""Source checks for bundle preflight ordering and reserved names (no build)."""
from pathlib import Path

source = (Path(__file__).resolve().parents[1] / 'src/activities/plugins/PluginCatalogActivity.cpp').read_text()
body = source.split('HttpDownloader::DownloadError PluginCatalogActivity::downloadBundle(', 1)[1].split(
    'HttpDownloader::DownloadError PluginCatalogActivity::downloadBook(', 1)[0]
preflight = body.index('for (const auto& entry : item.files)')
assert preflight < body.index('Storage.mkdir(dir.c_str())') < body.index('downloadFile(')
for suffix in ('".new"', '".part"', '".bak"', '".new.part"', '".new.bak"'):
    assert suffix in body
for check in ('strncasecmp(path.c_str(), candidate.c_str(), n)',
              "path[n] == '/' || candidate[n] == '/'", 'Storage.exists(candidate.c_str())',
              'protectedpaths::isShortAlias(first, last)', 'existing.isDirectory()',
              'hasFile(PluginLocations::INSTALL_MARKER)', 'hasFile("plugin.js")',
              'hasFile("device.json")', 'hasFile("manifest.json")', '!file.isDirectory()'):
    assert check in body
assert 'if (createdDir) Storage.rmdir(dir.c_str())' in body
assert 'Storage.exists(reserved.c_str())' in body
assert 'markerSuffixes[] = {"", ".tmp", ".bak"}' in body
assert 'bundle requires manual recovery' in body
assert 'Storage.writeFile(marker.c_str()' in body
assert 'Storage.remove(marker.c_str())' in body
assert 'createdParents.rbegin()' in body
print('bundle preflight source checks passed')
