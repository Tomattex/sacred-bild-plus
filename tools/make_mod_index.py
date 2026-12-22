#!/usr/bin/env python3
"""Write mod-index.json: the index the Gear Mod Manager reads to install and update Sacred-Bild+ (ddraw.dll) and its Sacred Gear (SacredGear.dll).

The index (schema 1, kinds, install rules and downloads are described in the mod manager's docs/ModIndex.md) is generated from
ITEMS below and the version files, so a version is never copied by hand.
The manager only takes an exact address (download.url) with its sha256; it no longer reads download.github and skips such an item ("it has
no usable download"). So the versions and download addresses in the committed file describe one published release. Only a run with
--release-tag changes them, after the release's zips are up; other runs keep them and refresh the rest from ITEMS.

    python tools/make_mod_index.py            # rewrite mod-index.json
    python tools/make_mod_index.py --release-tag TAG --release-sha SHA --assets DIR   # after publishing a release (DIR: its zips)
    python tools/make_mod_index.py --check    # CI: exit 1 with a diff when the file is out of date
"""
import argparse, difflib, hashlib, json, os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bump_versions as bv

REPOSITORY = 'Tomattex/sacred-bild-plus'
IMAGES = 'https://raw.githubusercontent.com/%s/main/docs/images/' % REPOSITORY  # thumbnails: docs/images/mod-index-*.png (1420x800)
# What a release publishes: SacredBild-v<version>.zip (ddraw.dll, SacredBild.ini, version file) and SacredGear-v<version>.zip
# (SacredGear.dll, version file), laid out like the game folder, both under the tag v<SacredBild version>.
# Keyed by the component id of bump_versions.py; 'id' is the id in the index. ddraw.dll has an id of its own, so the manager does not take
# kirides' Sacred-Bild for it (it asks the player to swap, both own ddraw.dll). Sacred Gear keeps `sacred-gear`: every Gear mod requires that
# id, and the first source that offers an id wins, so with this index first (or alone) the mods get this build.
ITEMS = {
    'sacred-bild': {
        'id': 'sacred-bild-plus',
        'kind': 'plugin',
        'path': '',
        'platforms': ['win'],
        'name': 'Sacred-Bild+',
        'author': 'Tomattex',
        'description': "A fork of kirides' Sacred-Bild (ddraw.dll): Sacred Gold on a modern renderer (Direct3D 9, window scaling, controller "
                       'support, UDP multiplayer) with more fixes and quality-of-life features.',
        'tags': ['graphics', 'controller', 'multiplayer'],
        'thumbnail': IMAGES + 'mod-index-sacred-bild.png',
        'install': {'files': ['ddraw.dll']},
        'zip': 'SacredBild',  # the release asset is <zip>-v<version>.zip
    },
    'sacred-gear': {
        'kind': 'plugin',
        'path': '',
        'platforms': ['win'],
        'name': 'Sacred Gear (Sacred-Bild+)',
        'author': 'kirides, Tomattex',
        'description': "kirides' Lua mod kit for Sacred Gold (SacredGear.dll) as Sacred-Bild+ builds it, with its fixes: the version is the "
                       "kirides Gear it is based on and a fourth number for the fork's revision. Runs next to Sacred-Bild+ or on its own; the "
                       'Gear mods need it.',
        'tags': ['tools'],
        'thumbnail': IMAGES + 'mod-index-sacred-gear.png',
        'install': {'files': ['SacredGear.dll']},
        'zip': 'SacredGear',  # the release asset is <zip>-v<version>.zip
    },
}
ORDER = ['id', 'kind', 'path', 'platforms', 'name', 'version', 'author', 'description', 'tags', 'thumbnail', 'install', 'download', 'versions']

RELEASED = ('version', 'download', 'thumbnail', 'versions')  # what only a release changes


def build(repo, old=None, release=None):
    """release: (tag, commit, folder with the release's zips). Without it, entries of `old` that name an exact asset keep their RELEASED fields."""
    released = {m.get('id'): m for m in (old or {}).get('mods', []) if m.get('download', {}).get('url')}
    mods = []
    for comp in bv.COMPONENTS:
        with open(os.path.join(repo, comp.version_file), encoding='utf-8-sig') as fh:
            version = bv.read_version(fh.read())
        if version is None:
            sys.exit('%s does not hold a version (a.b.c[.d])' % comp.version_file)
        item = {'id': comp.id, **ITEMS[comp.id], 'version': version}
        if release:
            tag, commit, assets = release
            name = '%s-v%s.zip' % (item['zip'], version)
            with open(os.path.join(assets, name), 'rb') as fh:
                digest = hashlib.sha256(fh.read()).hexdigest()
            item['download'] = {'url': 'https://github.com/%s/releases/download/%s/%s' % (REPOSITORY, tag, name), 'version': tag, 'sha256': digest}
            item['thumbnail'] = item['thumbnail'].replace('/%s/main/' % REPOSITORY, '/%s/%s/' % (REPOSITORY, commit))
            # the release before stays installable (the manager's older versions)
            was = released.get(item['id']) or {}
            history = list(was.get('versions') or [])
            if was.get('version') not in (None, version):
                history.insert(0, {'version': was['version'], 'download': was['download']})
            history = [r for r in history if r.get('version') != version][:20]
            if history:
                item['versions'] = history
        elif item['id'] in released:
            item.update({k: released[item['id']][k] for k in RELEASED if k in released[item['id']]})
        mods.append({k: item[k] for k in ORDER if k in item})
    return {
        'schema': 1,
        'name': 'Sacred-Bild+',
        'author': 'Tomattex',
        'description': "Sacred-Bild+ and its Sacred Gear build, the plugins for Sacred Gold: a fork of kirides' Sacred-Bild. The Gear mods have "
                       'an index of their own (sacred-gear-mods).',
        'homepage': 'https://github.com/' + REPOSITORY,
        'mods': mods,
        'indexes': [
            {'url': 'https://raw.githubusercontent.com/kirides/sacred-gear-mods/main/mod-index.json', 'name': 'Sacred Gear mods'},
            {'url': 'sacred-dsoal.json', 'name': 'Sacred DSOAL'},  # sibling file next to this one, written by tools/make_dsoal_index.py
        ],
    }


def main(argv=None):
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('--repo', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
    a.add_argument('--check', action='store_true', help='write nothing; exit 1 when the file differs')
    a.add_argument('--release-tag', help='the published release the index moves to (with --release-sha and --assets)')
    a.add_argument('--release-sha', help='the released commit')
    a.add_argument('--assets', help="folder with the release's zips")
    o = a.parse_args(argv)
    if o.release_tag and not (o.release_sha and o.assets):
        a.error('--release-tag needs --release-sha and --assets')
    out = os.path.join(o.repo, 'mod-index.json')
    old = ''
    if os.path.exists(out):
        with open(out, encoding='utf-8-sig', newline='') as fh:
            old = fh.read().replace('\r\n', '\n')
    try:
        previous = json.loads(old or '{}')
    except ValueError:
        previous = {}
    release = (o.release_tag, o.release_sha, o.assets) if o.release_tag else None
    text = json.dumps(build(o.repo, previous, release), indent=2, ensure_ascii=False) + '\n'
    if o.check:
        if text == old:
            return 0
        sys.stdout.writelines(difflib.unified_diff(old.splitlines(True), text.splitlines(True), 'mod-index.json (on disk)', 'mod-index.json (generated)'))
        print('mod-index.json is out of date: run python tools/make_mod_index.py', file=sys.stderr)
        return 1
    if text != old:
        with open(out, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(text)
    print('mod-index.json: %s' % ', '.join('%s %s' % (m['id'], m['version']) for m in json.loads(text)['mods']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
