"""Checks recomplauncher.json against RecompLauncher's schema: python tests/check_manifest.py MANIFEST SCHEMA    (the parts of JSON Schema that schema uses; no package needed)
Then plants mistakes and expects each to be found."""
import copy, json, re, sys
m, S = (json.load(open(p, encoding='utf-8')) for p in sys.argv[1:3]); KNOWN = {'type', 'required', 'properties', 'items', 'enum', 'pattern', 'additionalProperties', 'minLength', 'maxLength', 'minItems', 'maxItems', 'minProperties', 'maxProperties', 'anyOf', 'oneOf', 'allOf', '$ref', 'const', 'not', 'if', 'then', 'else', 'description', 'default', 'title', 'definitions', '$schema', '$id', 'uniqueItems', 'propertyNames', 'minimum', 'maximum', 'exclusiveMinimum', 'format', 'dependencies', 'patternProperties', 'examples', 'contains', '$comment'}
T = {'object': dict, 'array': list, 'string': str, 'boolean': bool, 'null': type(None)}
def is_type(v, t): return (isinstance(v, (int, float)) and not isinstance(v, bool)) if t == 'number' else (isinstance(v, int) and not isinstance(v, bool)) if t == 'integer' else isinstance(v, T[t])
def bad(v, s, at='$'):
    if s is True: return []
    if s is False: return [at + ': not allowed']
    out = [f'{at}: the checker does not know {k}' for k in s if k not in KNOWN]
    if '$ref' in s:
        t = S
        for k in s['$ref'].lstrip('#/').split('/'): t = t[k]
        out += bad(v, t, at)
    if 'type' in s and not any(is_type(v, t) for t in ([s['type']] if isinstance(s['type'], str) else s['type'])): return out + [f'{at}: is not {s["type"]}']
    if 'enum' in s and v not in s['enum']: out.append(f'{at}: {v!r} is not one of {s["enum"]}')
    if 'const' in s and v != s['const']: out.append(f'{at}: is not {s["const"]!r}')
    if isinstance(v, str):
        if 'pattern' in s and not re.search(s['pattern'], v): out.append(f'{at}: {v!r} does not fit {s["pattern"]}')
        if len(v) < s.get('minLength', 0) or len(v) > s.get('maxLength', 1 << 30): out.append(f'{at}: length')
    if is_type(v, 'number') and not s.get('minimum', v) <= v <= s.get('maximum', v): out.append(f'{at}: out of range')
    if isinstance(v, list):
        if not s.get('minItems', 0) <= len(v) <= s.get('maxItems', 1 << 30): out.append(f'{at}: number of entries')
        if s.get('uniqueItems') and len({json.dumps(x, sort_keys=True) for x in v}) != len(v): out.append(f'{at}: twice the same')
        if isinstance(s.get('items'), (dict, bool)):
            for i, x in enumerate(v): out += bad(x, s['items'], f'{at}[{i}]')
        if 'contains' in s and not any(not bad(x, s['contains'], at) for x in v): out.append(f'{at}: contains')
    if isinstance(v, dict):
        out += [f'{at}: {k} is missing' for k in s.get('required', []) if k not in v]; pr = s.get('properties', {}); pp = s.get('patternProperties', {})
        if not s.get('minProperties', 0) <= len(v) <= s.get('maxProperties', 1 << 30): out.append(f'{at}: number of entries')
        for k, x in v.items():
            if 'propertyNames' in s: out += bad(k, s['propertyNames'], f'{at}.{k} (name)')
            hit = [p for p in pp if re.search(p, k)]
            for p in hit: out += bad(x, pp[p], f'{at}.{k}')
            if k in pr: out += bad(x, pr[k], f'{at}.{k}')
            elif not hit and 'additionalProperties' in s: out += bad(x, s['additionalProperties'], f'{at}.{k}')
    for x in s.get('allOf', []): out += bad(v, x, at)
    if 'anyOf' in s and all(bad(v, x, at) for x in s['anyOf']): out.append(f'{at}: fits none of anyOf')
    if 'oneOf' in s and sum(not bad(v, x, at) for x in s['oneOf']) != 1: out.append(f'{at}: does not fit exactly one of oneOf')
    if 'not' in s and not bad(v, s['not'], at): out.append(f'{at}: fits what it must not')
    if 'if' in s: out += bad(v, s.get('then', True) if not bad(v, s['if'], at) else s.get('else', True), at)
    return out
errors = bad(m, S)
ids = [x['id'] for x in m['settings']]; errors += ['setting twice: ' + i for i in set(ids) if ids.count(i) > 1]; groups = {g['id'] for g in m['groups']}; errors += ['no such group: ' + s['group'] for s in m['settings'] if s['group'] not in groups]
for s in m['settings']:
    if 'choices' in s and len(s['choices']) < 2: errors.append(f'{s["id"]}: one choice only, RecompLauncher refuses the file')
    for k, v in s['defaults'].items():
        if 'choices' in s and not any(c['set'].get(k) == v for c in s['choices']): errors.append(f'{s["id"]}: the default {v} is not a choice')
used = set(re.findall(r'\{input:(\w+)\}', json.dumps(m['prepare']) + json.dumps(m['start']))); errors += ['no such input: ' + u for u in used - {i['id'] for i in m['inputs']}]
print(*errors or ['the manifest fits the schema'], sep='\n'); plants = 0
def plant(f):
    global plants
    c = copy.deepcopy(m); f(c)
    if not bad(c, S): print('a planted mistake was not found:', f.__code__.co_consts); return
    plants += 1
P = [lambda c: c.pop('format'), lambda c: c.update(colour='red'), lambda c: c['inputs'][0].update(role='cartridge'), lambda c: c['inputs'][0].update(id='a b'), lambda c: c['settings'][0].pop('label'), lambda c: c['config'][0].update(format='xml'), lambda c: c['prepare'].pop('program'), lambda c: c['settings'].append(5)]
for f in P: plant(f)
print(f'{plants} of {len(P)} planted mistakes found'); sys.exit(bool(errors) or plants != len(P))
