#!/usr/bin/env python3
"""Group ThreadSanitizer reports by the first QInk frame of each of the two stacks."""
import re, sys, collections
path = sys.argv[1]
groups = collections.Counter()
examples = {}
kinds = collections.Counter()
cur = None
def flush(rep):
    if not rep: return
    # split into stacks: sections starting with two-space-indented headers
    secs = []
    head = None; frames = []
    for line in rep[1:]:
        if re.match(r'^  \S', line):
            if head is not None: secs.append((head, frames))
            head = line.strip(); frames = []
        elif re.match(r'^\s+#\d+ ', line):
            frames.append(line.strip())
    if head is not None: secs.append((head, frames))
    def first_qink(frames):
        for f in frames:
            m = re.search(r'#\d+ (.*?) (/home/user/qink/(?:src|tests)/[^ ]+)', f)
            if m:
                fn = re.sub(r'\(.*', '', m.group(1))[:70]
                loc = m.group(2).replace('/home/user/qink/', '')
                return f"{loc} {fn}"
        return "(no QInk frame)"
    def top(frames):
        if not frames: return "(none)"
        m = re.search(r'#0 (\S+)', frames[0])
        return m.group(1) if m else "?"
    acc = [s for s in secs if re.match(r'^(Write|Read|Previous|Atomic)', s[0], re.I)]
    if len(acc) >= 2:
        a, b = acc[0], acc[1]
        key = (re.sub(r' of size.*', '', a[0]).split(' at ')[0], top(a[1]), first_qink(a[1]),
               re.sub(r' of size.*', '', b[0]).split(' at ')[0], top(b[1]), first_qink(b[1]))
    else:
        key = ('?', rep[0].strip()[:80], '', '', '', '')
    groups[key] += 1
    examples.setdefault(key, rep)
rep = []
with open(path, errors='replace') as f:
    for line in f:
        line = re.sub(r'^\d+: ', '', line.rstrip('\n'))
        if line.startswith('WARNING: ThreadSanitizer'):
            flush(rep); rep = [line]
        elif line.startswith('SUMMARY: ThreadSanitizer'):
            rep.append(line); flush(rep); rep = []
        elif rep:
            rep.append(line)
flush(rep)
out = sys.argv[2]
with open(out, 'w') as o:
    o.write(f"{sum(groups.values())} reports in {len(groups)} groups\n\n")
    for i, (k, n) in enumerate(groups.most_common()):
        o.write(f"[{i}] x{n}\n   A: {k[0]} | top {k[1]} | {k[2]}\n   B: {k[3]} | top {k[4]} | {k[5]}\n")
with open(out + '.examples', 'w') as o:
    for i, (k, n) in enumerate(groups.most_common()):
        o.write(f"===== group [{i}] x{n} =====\n" + "\n".join(examples[k][:80]) + "\n\n")
print(open(out).read()[:6000])
