#!/usr/bin/env python3
"""Inventory asset-related compiler inputs of native CODE_OBJS. Not a release audit."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import sys

from elfmini import Elf, SHF_ALLOC, SHT_PROGBITS, SHT_SYMTAB

INITIALIZER = re.compile(
    r'\b(\w+)(?:\[[^;\]{}]*\])?\s*(?:RGDS_ROM_PAYLOAD\s*)?=\s*\{\s*'
    r'#\s*include\s+"(assets/[^"\n]+\.inc\.c)"'
)

def rule(path):
    # GCC -MMD -MP places the main rule first; later rules are phony targets.
    line = re.sub(r'\\\r?\n', ' ', path.read_text()).splitlines()[0]
    tokens, token, lhs = [], [], None
    i = 0
    while i < len(line):
        ch = line[i]
        i += 1
        if ch == '\\' and i < len(line):
            token.append(line[i])
            i += 1
        elif ch == '$' and i < len(line) and line[i] == '$':
            token.append(ch)
            i += 1
        elif ch == ':' and lhs is None:
            lhs = tokens + ([''.join(token)] if token else [])
            tokens, token = [], []
        elif ch.isspace():
            if token:
                tokens.append(''.join(token))
                token = []
        else:
            token.append(ch)
    if token:
        tokens.append(''.join(token))
    if lhs is None or len(lhs) != 1 or not tokens:
        raise ValueError('unrecognized compiler dependency rule')
    return lhs[0], tokens

def classify(path):
    if path.parts[0] == 'baseroms' or path.suffix in ('.z64', '.n64', '.v64'):
        return 'rom-input'
    if path.parts[0] == 'extracted':
        return 'extracted-input'
    if path.name.endswith('.inc.c'):
        return 'inline-initializer'
    if path.parts[0] in ('build', 'assets') or path.parts[:2] == ('port', 'src_gen'):
        return 'generated-or-asset-input'
    return None

def collect(root, objects):
    root = root.resolve()
    rows, missing = [], []
    for item in sorted(set(objects)):
        obj = (root / item).resolve()
        if not obj.is_relative_to(root) or obj.suffix != '.o':
            raise ValueError('manifest must contain object paths inside worktree')
        rel = obj.relative_to(root).as_posix()
        dep = obj.with_suffix('.d')
        if not obj.is_file() or not dep.is_file():
            missing.append(rel)
            continue
        target, inputs = rule(dep)
        if (root / target).resolve() != obj:
            raise ValueError('dependency target mismatch: ' + rel)
        hits, external = set(), 0
        for name in set(inputs):
            joined = root / name
            # Use both origin and resolved location; a symlink must not
            # disguise that an input came through an extracted path.
            resolved = joined.resolve()
            kind = None
            for location in (joined, resolved):
                if location.is_relative_to(root):
                    part = location.relative_to(root)
                    if part.parts and (kind := classify(part)):
                        hits.add((part.as_posix(), kind))
            if not resolved.is_relative_to(root):
                external += 1
        if hits or external:
            rows.append({'object': rel, 'suspect_inputs': [
                {'path': path, 'kind': kind} for path, kind in sorted(hits)],
                'external_input_count': external})
    counts = Counter(dep['kind'] for row in rows for dep in row['suspect_inputs'])
    return {'object_count': len(set(objects)), 'missing_object_or_depfile': missing,
            'suspect_counts': dict(sorted(counts.items())), 'objects_to_review': rows,
            'compiler_scope': '-MMD non-system inputs only',
            'certifies_clean_elf': False}

def linked_initializers(root, objects, rows, candidate):
    # Converted objects are named by manifest index; unconverted locals
    # keep the fixed object's file scope.
    scopes = {obj: {Path(obj).name + '.fixed.i', f'{index}.o'}
              for index, obj in enumerate(objects)}
    image = Elf(candidate)
    if (image.bits != 64 or image.e != '<' or image.data[16:20] != b'\x02\x00\xb7\x00' or
            not any(section.type == SHT_SYMTAB for section in image.sections)):
        raise ValueError('expected an unstripped AArch64 executable candidate')
    linked = defaultdict(list)
    scope = ''
    for name, address, size, kind, bind, index in image.symbols():
        if kind == 4:
            scope = name
        if kind == 1 and size and 0 < index < len(image.sections):
            linked[name].append((scope, address, size, bind, image.sections[index]))

    resident, missing = [], []
    root = root.resolve()
    parsed_sources = {}
    for row in rows:
        obj = row['object']
        paths = {'assets/' + dep['path'].split('/assets/', 1)[1] for dep in row['suspect_inputs']
                 if dep['path'].startswith(('extracted/', 'build/')) and '/assets/' in dep['path'] and
                 dep['path'].endswith('.inc.c')}
        if not paths:
            continue
        obj_path = root / obj
        _, dependencies = rule(obj_path.with_suffix('.d'))
        declarations = defaultdict(set)
        for item in dependencies:
            source = (root / item).resolve()
            if (not source.is_relative_to(root) or source.suffix not in ('.c', '.h') or
                    source.name.endswith('.inc.c')):
                continue
            if source not in parsed_sources:
                parsed_sources[source] = INITIALIZER.findall(source.read_text())
            for name, asset in parsed_sources[source]:
                if asset in paths:
                    declarations[name].add(asset)
        original = Elf(obj_path)
        expected = {(name, size, bind) for name, _, size, kind, bind, _ in original.symbols()
                    if kind == 1 and size and name in declarations}
        found = set()
        for name, size, bind in sorted(expected):
            matches = [(scope, address, section) for scope, address, count, binding, section in linked[name]
                       if count == size and bind == binding and (bind or scope in scopes[obj])]
            if len(matches) != 1:
                continue
            found.update(declarations[name])
            scope, address, section = matches[0]
            if (section.flags & SHF_ALLOC and section.type == SHT_PROGBITS and
                    section.addr <= address <= section.addr + section.size - size):
                resident.append({'object': obj, 'scope_object': obj, 'symbol': name,
                                 'address': address, 'size': size,
                                 'section': section.name, 'scope': scope,
                                 'sources': sorted(declarations[name])})
        missing.extend({'object': obj, 'source': path} for path in sorted(paths - found))
    return {'candidate_sha256': hashlib.sha256(image.data).hexdigest(),
            'file_backed_initializers': resident, 'file_backed_bytes': sum(row['size'] for row in resident),
            'unmapped_initializers': missing}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--worktree', type=Path, required=True)
    p.add_argument('--manifest', type=Path, required=True)
    p.add_argument('--candidate', type=Path, help='audit extracted initializer symbols in an unstripped player ELF')
    a = p.parse_args()
    try:
        objects = [line for line in a.manifest.read_text().splitlines() if line]
        if not objects:
            p.error('object manifest is empty')
        result = collect(a.worktree, objects)
        if a.candidate and not result['missing_object_or_depfile']:
            result['linked_initializers'] = linked_initializers(a.worktree, objects, result['objects_to_review'],
                                                                a.candidate)
    except (ValueError, OSError, IndexError) as exc:
        p.exit(1, 'Native payload dependency report stopped: ' + str(exc) + '\n')
    print(json.dumps(result, indent=2))
    findings = result.get('linked_initializers', {})
    return int(bool(result['missing_object_or_depfile'] or findings.get('file_backed_initializers') or
                    findings.get('unmapped_initializers')))

if __name__ == '__main__':
    sys.exit(main())
