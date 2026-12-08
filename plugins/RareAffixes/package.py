from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import argparse
cli=argparse.ArgumentParser()
cli.add_argument("excel",type=Path,help="Current VanillaDeluxe data/global/excel directory")
args=cli.parse_args()
p=Path(__file__).parent
files={}
for variant in ('','base/'):
    source=(args.excel/variant/'itemstatcost.txt').read_bytes()
    lines=source.splitlines(keepends=True)
    names=lines[0].decode().rstrip('\r\n').split('\t')
    target=[n for n,s in enumerate(lines) if s.startswith(b'item_find_item\t255\t')]
    assert len(target)==1
    n=target[0]
    row=lines[n].rstrip(b'\r\n').split(b'\t')
    assert all(not row[names.index(k)] for k in ('Send Bits','Save Bits','Save Param Bits','descfunc','op','direct'))
    for key,value in {'Stat':'r3ni_rare_affix_id','Signed':'','Send Bits':'16','Send Param Bits':'4','Save Bits':'16','Save Param Bits':'4'}.items():row[names.index(key)]=value.encode()
    lines[n]=b'\t'.join(row)+lines[n][len(lines[n].rstrip(b'\r\n')):]
    data=b''.join(lines)
    assert sum(a!=b for a,b in zip(source.splitlines(),data.splitlines()))==1
    files['mods/VanillaDeluxe/VanillaDeluxe.mpq/data/global/excel/'+variant+'itemstatcost.txt']=data
files['mods/VanillaDeluxe/d2rloader/plugins/R3niRareAffixes.dll']=(p/'build/R3niRareAffixes.dll').read_bytes()
out=p/'VanillaDeluxe_Rare_Affix_Ranges_014_MODS.zip'
with ZipFile(out,'w',ZIP_DEFLATED) as z:
    for name,data in files.items():z.writestr(name,data)
with ZipFile(out) as z:
    assert z.testzip() is None and set(z.namelist())==set(files)
    for name,data in files.items():assert z.read(name)==data
