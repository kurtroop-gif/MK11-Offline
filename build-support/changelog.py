"""Format the GitHub body and the reviewed changelog entry together."""
from datetime import datetime, timezone
import re


def ota_code(version):
    """Pack major.minor.patch into the integer understood by legacy clients."""
    if isinstance(version, int):
        return version
    if not re.fullmatch(r'[1-9][0-9]{0,4}(?:\.(?:0|[1-9][0-9]?)){2}', version):
        raise ValueError('Expected major.minor.patch with minor and patch below 100')
    major, minor, patch = map(int, version.split('.'))
    return major * 10000 + minor * 100 + patch


def render(history, version, notes, digest):
    notes = notes.strip()
    if not re.fullmatch(r'### EN\n\n(?:- [^\n]+\n)+\n### RU\n\n- [^\n]+(?:\n- [^\n]+)*', notes):
        raise ValueError('Expected EN and RU bullet lists as in CHANGELOG.md')
    header, *entries = re.split(r'(?m)(?=^## (?:T\d+|v\d+\.\d+\.\d+) · )', history)
    code = ota_code(version)
    label = ('T' if isinstance(version, int) else 'v') + str(version)
    prefix = f'## {label} · '
    date = datetime.now(timezone.utc).date().isoformat()
    if entries and entries[0].startswith(prefix):
        date = entries[0].splitlines()[0][len(prefix):]
    elif entries:
        previous = entries[0].split()[1]
        if code <= (int(previous[1:]) if previous.startswith('T') else ota_code(previous[1:])):
            raise ValueError('Release must follow the latest changelog entry')
    body = f'{prefix}{date}\n\n{notes}\n\nSHA-256 `mk11-offline.prx`\n\n`{digest}`'
    if entries and entries[0].startswith(prefix):
        if entries[0].strip() != body:
            raise ValueError('Existing version has different notes or PRX')
        return history, body
    return header + body + '\n\n' + ''.join(entries), body


if __name__ == '__main__':
    import argparse
    import hashlib
    from pathlib import Path

    parser = argparse.ArgumentParser(description='Prepare CHANGELOG.md and print the GitHub release body')
    parser.add_argument('version')
    parser.add_argument('notes', type=Path)
    parser.add_argument('prx', type=Path)
    args = parser.parse_args()
    path = Path('CHANGELOG.md')
    digest = hashlib.sha256(args.prx.read_bytes()).hexdigest()
    history = path.read_text()
    updated, body = render(history, args.version, args.notes.read_text(), digest)
    if updated != history:
        path.write_text(updated)
    print(body)
