# SPDX-License-Identifier: GPL-2.0-or-later
"""Check both languages without requiring an Android SDK or an installed locale."""
from pathlib import Path
from xml.etree import ElementTree
import re

root = Path(__file__).resolve().parents[1]


def resources(folder):
    strings = {}
    for node in ElementTree.parse(root / 'android/res' / folder / 'strings.xml').getroot():
        if node.get('translatable') == 'false':
            continue
        key = node.tag, node.attrib['name']
        assert key not in strings, key
        variants = list(node) if node.tag == 'plurals' else [node]
        if node.tag == 'plurals':
            assert any(item.get('quantity') == 'other' for item in variants), key
        for item in variants:
            assert item.text and item.text.strip(), key
            args = sorted(re.findall(r'%\d+\$[a-zA-Z]', item.text))
            assert strings.setdefault(key, args) == args, key
    return strings


en, zh = resources('values'), resources('values-zh')
assert en.keys() == zh.keys(), en.keys() ^ zh.keys()
for key in en:
    assert en[key] == zh[key], key

# C format arguments are positional, including the length limit on pairing IDs.
catalog = (root / 'src/messages.inc').read_text()
entries = re.findall(r'MESSAGE\((\w+),\s*"([^"]*)",\s*"([^"]*)"\)', catalog)
assert len(entries) == catalog.count('MESSAGE(')
for key, english, chinese in entries:
    assert re.findall(r'%[.0-9]*\w', english) == re.findall(r'%[.0-9]*\w', chinese), key
