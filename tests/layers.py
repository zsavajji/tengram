#!/usr/bin/env python3
"""Fails when a feature folder includes a header from a folder above it.

Each list is ordered from the lowest layer to the highest: a folder may include its own headers and those
of the folders before it. Files at the root of a half (main.cpp) wire the features and may include anything.
"""
import os
import re
import sys

LAYERS = {
    'engine': ['core', 'session', 'settings', 'chats', 'storage', 'translation', 'stickers', 'voice', 'people',
               'account', 'notifications', 'location', 'calls', 'device'],
    'app/src': ['core', 'media', 'video', 'stickers', 'settings', 'storage', 'account', 'chat', 'cards', 'chatlist', 'people', 'location',
                'calls'],
}


def check(root, order):
    rank = {name: i for i, name in enumerate(order)}
    owner, errors = {}, []
    sources = []
    for folder, _, files in os.walk(root):
        rel = os.path.relpath(folder, root)
        top = rel.split(os.sep)[0]
        for f in files:
            if not f.endswith(('.h', '.cpp')):
                continue
            if rel != '.' and top not in rank:
                errors.append(f'{root}/{rel}: folder is not in the layer list')
                continue
            if f.endswith('.h'):
                owner[f] = None if rel == '.' else top
            sources.append((os.path.join(folder, f), None if rel == '.' else top))
    for path, top in sources:
        if top is None:
            continue
        for inc in re.findall(r'^\s*#include "([^"]+)"', open(path, errors='replace').read(), re.M):
            dep = owner.get(os.path.basename(inc), top)
            if dep is None:
                errors.append(f'{path}: includes {inc}, a header of the root')
            elif rank[dep] > rank[top]:
                errors.append(f'{path}: {top} includes {inc} from {dep}, a layer above it')
    return errors


if __name__ == '__main__':
    problems = [e for root, order in LAYERS.items() for e in check(root, order)]
    print('\n'.join(problems) if problems else 'layers: ok')
    sys.exit(1 if problems else 0)
