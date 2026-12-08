"""Generate the Inspect icon index from the mod's extracted game data."""
import csv
import json
import re
import sys
from pathlib import Path

excel, hd, output = map(Path, sys.argv[1:])
def entries(name):
    return {k:v for row in json.loads((hd/'items'/(name+'.json')).read_bytes()) for k,v in row.items()}
def key(name):
    return re.sub('[^a-z0-9]', '', name.lower())
images = {str(f.relative_to(hd/'global/ui/items')).replace('\\','/').removesuffix('.lowend.sprite') for f in (hd/'global/ui/items').rglob('*.lowend.sprite')}
paths = {path.split('/',1)[1]:path for path in images}
names = {}
items = entries('items')
rows = []
for table, group in [('weapons','weapon'),('armor','armor'),('misc','misc')]:
    with (excel/(table+'.txt')).open(encoding='utf-8-sig',errors='replace') as source:
        for record in csv.DictReader(source,delimiter='\t'):
            code=record['code']
            if not code: continue
            path=group+'/'+items.get(code,{}).get('asset','')
            rows.append(path if path in images else '')
            if path in images: names[key(record['name'])]=path
for file in ['sets','uniques']:
    for name,value in entries(file).items():
        path=paths.get(value.get('normal',''))
        if path: names[key(name)]=path
with output.open('w',encoding='ascii',newline='\n') as out:
    for i,path in enumerate(rows):
        if path: print('@'+str(i),path,sep='\t',file=out)
    for name,path in sorted(names.items()):
        if name: print(name,path,sep='\t',file=out)
