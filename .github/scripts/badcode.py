# scan.py FILE.exe : finds places where MSVC 19.52 loads the address for a "cmov" from a stack slot nobody wrote.
#   mov R,[slot] ... cmovcc R,S ... mov X,[R]
# scan.py FILE.exe known.txt : only the places that nobody has looked at yet, exit code 2 if there are any.
# A place is known by its function's length, where in it the place is, and the instruction.
import re, struct, sys, bisect, collections
data = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', data, 0x3C)[0]
count = struct.unpack_from('<H', data, pe + 6)[0]
optional = struct.unpack_from('<H', data, pe + 20)[0]
base = struct.unpack_from('<Q', data, pe + 24 + 24)[0]
pdataRva, pdataSize = struct.unpack_from('<II', data, pe + 24 + 112 + 8 * 3)
sections = []
for i in range(count):
    at = pe + 24 + optional + 40 * i
    name = data[at:at + 8].rstrip(b'\0').decode()
    vsize, rva, rsize, raw = struct.unpack_from('<IIII', data, at + 8)
    flags = struct.unpack_from('<I', data, at + 36)[0]
    sections.append((name, rva, vsize, raw, rsize, flags))
def toRaw(rva):
    for name, r, v, raw, rs, flags in sections:
        if r <= rva < r + max(v, rs): return raw + rva - r
    return None
def rootOf(entry):
    begin, end, unwind = entry
    for _ in range(16):
        u = toRaw(unwind)
        if not (data[u] >> 3) & 4: return begin
        n = data[u + 2]
        begin, end, unwind = struct.unpack_from('<III', data, u + 4 + 2 * ((n + 1) & ~1))
    return begin
entries = [struct.unpack_from('<III', data, toRaw(pdataRva) + 12 * i) for i in range(pdataSize // 12)]
entries = [e for e in entries if e[0]]
starts = [e[0] for e in entries]
chunks = collections.defaultdict(list)
roots = {}
for e in entries:
    r = rootOf(e); roots[e[0]] = r; chunks[r].append(e)
print('functions', len(chunks), 'chunks', len(entries))
load = re.compile(rb'[\x48\x4C]\x8B(?:[\x45\x4D\x55\x5D\x65\x6D\x75\x7D].|[\x85\x8D\x95\x9D\xA5\xAD\xB5\xBD].{4}|[\x44\x4C\x54\x5C\x64\x6C\x74\x7C]\x24.|[\x84\x8C\x94\x9C\xA4\xAC\xB4\xBC]\x24.{4})', re.S)
total = 0; found = []
for name, rva, vsize, raw, rsize, flags in sections:
    if not flags & 0x20000000: continue
    text = data[raw:raw + min(vsize, rsize)]
    for m in load.finditer(text):
        b = m.group(); reg = ((b[2] >> 3) & 7) | (8 if b[0] & 4 else 0)
        tail = text[m.end():m.end() + 40]
        cm = None
        for c in re.finditer(rb'[\x48-\x4F]\x0F[\x40-\x4F][\xC0-\xFF]', tail[:24], re.S):
            q = c.group()
            if (((q[3] >> 3) & 7) | (8 if q[0] & 4 else 0)) == reg: cm = c; break
        if not cm: continue
        after = tail[cm.end():cm.end() + 14]
        used = False
        for d in re.finditer(rb'([\x40-\x4F]?)(?:\x8B|\x3B|\x39|\x03|\x2B|\x63|\x0F\xB6|\x0F\xB7)([\x00-\x3F])', after, re.S):
            rex = d.group(1)[0] if d.group(1) else 0x40
            rm = d.group(2)[0] & 7
            if rm in (4, 5): continue
            if (rm | (8 if rex & 1 else 0)) == reg: used = True; break
        if not used: continue
        total += 1
        here = rva + m.start()
        i = bisect.bisect_right(starts, here) - 1
        if i < 0 or here >= entries[i][1]: continue
        root = roots[entries[i][0]]
        # the same slot with any register: modrm without its reg field, then the rest
        rest = b[3:]
        mod = b[2] & 0xC7
        forms = b'[' + b''.join(re.escape(bytes([mod | (r << 3)])) for r in range(8)) + b']' + re.escape(rest)
        slot = re.compile(rb'(?:[\x88\x89\x8D\xC6\xC7\x11\x29\x7F\xD6\x01\x21\x09\x31\x29\x83\xFF\x87])' + forms, re.S)
        written = False
        for e in chunks[root]:
            at = toRaw(e[0]); code = data[at:at + e[1] - e[0]]
            if slot.search(code): written = True; break
        found.append((here, root, b.hex() + ("" if written else " NOT WRITTEN")))
if len(sys.argv) > 2:
    known = set(open(sys.argv[2]).read().split('\n'))
    new = []
    for here, root, b in found:
        size = max(e[1] for e in chunks[root] if e[0] >= root and e[0] - root < 1 << 20) - root
        key = '%x %x %s' % (size, here - root, b.split()[0])
        if key not in known: new.append((key, hex(base + here), b))
    print('compiler bug: %d places, %d of them new' % (len(found), len(new)))
    for n in new: print(*n)
    sys.exit(2 if new else 0)
print('candidates', total, 'listed', len(found))
for here, root, b in found: print(hex(base + here), 'function', hex(base + root), hex(base + max(e[1] for e in chunks[root] if e[0] >= root and e[0] - root < 1 << 20)), b)
