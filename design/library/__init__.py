# SPDX-License-Identifier: GPL-3.0-only
"""Read a built asset library from any Python client. No runtime dependencies."""
import json
from pathlib import Path


class AssetLibrary:
    def __init__(self, directory):
        self.directory = Path(directory)
        index = json.loads((self.directory / 'manifest.json').read_text())
        if index['version'] != 1:
            raise ValueError('Unsupported design library version')
        self.assets = index['assets']

    def file(self, key, variant):
        """Resolve an explicit output. Missing IDs and formats are errors."""
        return self.directory / self.assets[key]['files'][variant]
