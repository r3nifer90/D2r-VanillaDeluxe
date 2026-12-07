# ClientSend experiment
# Apply to a current missiles.txt without reordering or changing other fields.
from pathlib import Path
import sys
p=Path(sys.argv[1])
lines=p.read_bytes().splitlines(keepends=True)
fields=lines[0].rstrip(b'\r\n').split(b'\t')
idcol=fields.index(b'*ID')
col=fields.index(b'ClientSend')
targets={b'58':b'firebolt',b'59':b'icebolt',b'62':b'fireball',b'91':b'iceblast',b'96':b'glacialspike',b'697':b'miasmabolt'}
seen=set()
for i,line in enumerate(lines[1:],1):
    body=line.rstrip(b'\r\n')
    row=body.split(b'\t')
    if len(row)<=col or row[idcol] not in targets: continue
    assert row[0]==targets[row[idcol]] and row[col] in (b'',b'0',b'1')
    assert row[idcol] not in seen
    seen.add(row[idcol])
    row[col]=b'1'
    lines[i]=b'\t'.join(row)+line[len(body):]
assert seen==set(targets)
Path(sys.argv[2]).write_bytes(b''.join(lines))
