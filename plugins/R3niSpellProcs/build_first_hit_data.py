"""Generate drop tables on the current VanillaDeluxe data; keep existing row numbers."""
import csv
import io
import json
from pathlib import Path
from zipfile import ZipFile
import sys

DATA='mods/VanillaDeluxe/VanillaDeluxe.mpq/data/'
TYPES=['wand','staf','orb','Marr']
STAT='vd_skillonspellhit'
PROPERTY='vd-spell-hit'
DESC='vd_first_spell_hit'
SUFFIX='vd_of_evocation'
DORMANT=[430,434,435,445,446,453,454,455,456,457,458,460]
TIERS=[421,423,424,426,427,429,436,438,442,444,447,449]
TRANSLATIONS={
'enUS':('of Evocation','%d%% Chance to Cast Level %d %s on Spells'),
'plPL':('Ewokacji','%d%% szans na rzucenie zaklęcia %d. poziomu %s przy trafieniu czarem'),
'deDE':('der Beschwörung','%d%% Chance, Stufe %d %s bei einem Zaubertreffer zu wirken'),
'frFR':("d’évocation",'%d%% de chances de lancer le sort de niveau %d %s en touchant avec un sort'),
'esES':('de evocación','%d%% de probabilidad de lanzar el hechizo de nivel %d %s al golpear con hechizos'),
'itIT':('dell’evocazione','%d%% di probabilità di lanciare al livello %d %s quando una magia colpisce'),
'ptBR':('da Evocação','%d%% de chance de lançar no nível %d %s ao atingir com um feitiço'),
'ruRU':('колдовства','%d%% вероятности применить умение уровня %d «%s» при попадании заклинанием'),
'jaJP':('の詠唱','呪文命中時、%d%%の確率でレベル%dの%sを発動'),
'koKR':('환기의','주문 적중 시 %d%% 확률로 %d레벨 %s 시전'),
'zhCN':('唤法之','法术命中时有 %d%% 的几率施放等级 %d 的%s'),
'zhTW':('喚法之','法術命中時有 %d%% 機率施展等級 %d 的%s'),
}
TRANSLATIONS['esMX']=TRANSLATIONS['esES']

def update(name,raw):
    lines=raw.splitlines(keepends=True)
    records=list(csv.DictReader(io.StringIO(raw.decode('utf-8-sig')),delimiter='\t'))
    keys=list(records[0])
    def put(index,row):
        line=('\t'.join(row[k] for k in keys)+'\r\n').encode()
        if index+1==len(lines):lines.append(line)
        else:lines[index+1]=line
    if name=='itemstatcost':
        assert records[304]['Stat']=='item_find_gems_bytime' and records[255]['Stat']=='r3ni_rare_affix_id'
        assert not records[304]['Save Bits'] and not records[304]['Send Bits']
        src=records[198].copy()
        src.update({'*ID':'304','Stat':STAT,'descstrpos':DESC,'descstrneg':DESC})
        for k in ['itemevent1','itemeventfunc1','itemevent2','itemeventfunc2','fCallback','damagerelated']:src[k]=''
        put(304,src)
    elif name=='properties':
        assert records[-1]['code']=='vd-ruined-life'
        src=next(r for r in records if r['code']=='hit-skill').copy()
        src.update({'code':PROPERTY,'*Id':str(len(records)),'stat1':STAT,'*Tooltip':'#% Chance to Cast Level # [Skill] on Spells'})
        put(len(records),src)
    else:
        for i,j in zip(DORMANT,TIERS):
            assert not records[i]['spawnable'] and not records[i]['mod1code']
            src=records[j].copy()
            assert src['rare']=='1' and src['spawnable']=='1' and src['itype1']=='weap' and src['itype2']=='Marr'
            src.update({'Name':SUFFIX,'mod1code':PROPERTY})
            for k,v in enumerate(TYPES,1):src['itype'+str(k)]=v
            put(i,src)
    return b''.join(lines)

def package(out,dll,stats,props,suffix,strings):
    paths={}
    for name,archive in [('itemstatcost',stats),('properties',props),('magicsuffix',suffix)]:
        with ZipFile(archive) as z:
            for variant in ('','base/'):
                n=DATA+'global/excel/'+variant+name+'.txt'
                paths[n]=update(name,z.read(n))
    with ZipFile(strings) as z:
        loc=DATA+'local/lng/strings/item-modifiers.json'
        raw=z.read(loc)
        items=json.loads(raw.decode('utf-8-sig'))
        additions=[]
        for i,k in enumerate([SUFFIX,DESC]):
            entry={'id':64560+i,'Key':k,**{lang:txt[i] for lang,txt in TRANSLATIONS.items()}}
            assert not any(e['id']==entry['id'] or e['Key']==k for e in items)
            additions.append(entry)
        last=raw.rindex(b']')
        paths[loc]=raw[:last].rstrip()+b',\n'+(',\n'.join(json.dumps(e,ensure_ascii=False,indent=2) for e in additions)).encode()+b'\n'+raw[last:]
        assert json.loads(paths[loc].decode('utf-8-sig'))==items+additions
    paths['mods/VanillaDeluxe/d2rloader/plugins/R3niSpellProcs.dll']=dll.read_bytes()
    from zipfile import ZIP_DEFLATED
    with ZipFile(out,'w',ZIP_DEFLATED) as z:
        for n,b in paths.items():z.writestr(n,b)
    with ZipFile(out) as z:
        assert z.testzip() is None and set(z.namelist())==set(paths)
        assert all(z.read(n)==b for n,b in paths.items())
if __name__=='__main__':package(*(Path(p) for p in sys.argv[1:]))
