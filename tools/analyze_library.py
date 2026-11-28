#!/usr/bin/env python3
"""Read-only RmPLR SD-card library auditor and conservative Set candidate generator.
Usage: python analyze_library.py Rompler_SD_CARD.zip --supplement symple.zip bb_drums.zip --output output_directory
No dependencies outside Python standard library.
"""
import argparse, collections, csv, io, json, pathlib, re, struct, wave, zipfile

ROLES=('synth','bass','chord','lead')
CATEGORIES=('acoustic_note','ambience','bass','blip_blop','bowed_strings','brass','buzz','chord','click','crackle','glitch','guitar','impact','keys','lick','mallet','noise','organ','piano_keys','sfx','scratch','sound_effects','splice_one_shots','stab_hit','sweep_swell','synth_lead','synth_misc','synth_note','vocal','bb_drums')
STOP={'c','d','e','f','g','a','b','am','bm','cm','dm','em','fm','gm','ab','bb','db','eb','gb','fsharp','major','minor','m','sus','prsm','msv','mnrk','ds','ps','os','vc3','note','synth','bass','chord','lead','lick','keys','pad','guitar','piano','rhodes','organ','arp','brass','pluck','string','strings','drums','vocal','vox','stab','hit','epiano','acoustic','ambient','misc','sfx','melody','one','shots','one_shots','a','the','of','in','with'}

def parse_patch(txt):
    d={}; zones=[]; errors=[]
    for no,line in enumerate(txt.splitlines(),1):
        line=line.strip()
        if not line or line.startswith('#'):continue
        key,_,raw=line.partition(' ')
        if key=='ZONE':
            cols=raw.split()
            if len(cols)!=5: errors.append(f'line {no}: ZONE expects five fields');continue
            try:zones.append(dict(root_note=int(cols[0]),low_note=int(cols[1]),high_note=int(cols[2]),sample=cols[3],gain=float(cols[4])))
            except ValueError: errors.append(f'line {no}: malformed zone')
        else:d[key]=raw
    d['zones']=zones
    return d,errors

def role_of(p):
    n=p.lower()
    if n.startswith('chord_') or n.startswith('synth_misc_chord_') or n.startswith('piano_keys_chord'):return 'chord'
    if n.startswith('bass_') or n.startswith('synth_note_bass_'):return 'bass'
    if n.startswith('synth_lead_') or n.startswith('synth_note_lead_') or n.startswith('acoustic_note_guitar_') or n.startswith('acoustic_note_flute_'):return 'lead'
    if n.startswith(('synth_note_synth_','synth_note_pad_','synth_note_organ_','keys_keys_','keys_piano_','organ_')):return 'synth'
    return None

def family_of(name):
    s=name.lower()
    for prefix in sorted(CATEGORIES,key=len,reverse=True):
        if s.startswith(prefix+'_'):s=s[len(prefix)+1:];break
    s=re.sub(r'_(?:\d+)$','',s)
    toks=[t for t in s.split('_') if t and not t.isdigit() and t not in STOP and not re.fullmatch(r'\d+(?:bpm)?',t)]
    # Avoid treating a category descriptor as a compositional family
    return toks[-1] if toks else None

def analyze(zip_path, out, supplements=()):
    out.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(zip_path) as z:
        allnames=z.namelist(); prefix=next((n[:n.index('patches/bank.txt')] for n in allnames if n.endswith('patches/bank.txt')),None)
        if prefix is None:raise ValueError('Cannot find patches/bank.txt')
        bank=[v.strip() for v in z.read(prefix+'patches/bank.txt').decode('utf-8-sig').splitlines() if v.strip() and not v.lstrip().startswith('#')]
        bankset=set(bank)
        patchpaths={n[len(prefix+'patches/'):].split('/')[0]:n for n in allnames if n.startswith(prefix+'patches/') and n.endswith('/patch.txt')}
        fileset=set(allnames)
        supplemental_files={}
        supplemental_formats=collections.Counter()
        supplemental_warnings=[]
        for supp in supplements:
            with zipfile.ZipFile(supp) as extra:
                for info in extra.infolist():
                    n=info.filename
                    if info.is_dir() or n.startswith('__MACOSX/') or n.endswith('.DS_Store') or not n.lower().endswith('.wav'):
                        continue
                    relative='samples/'+n.lstrip('/')
                    target=prefix+relative
                    if target in supplemental_files:
                        supplemental_warnings.append(f'Duplicate supplement file: {relative}')
                    supplemental_files[target]=(str(supp),n)
                    with extra.open(n) as f:
                        raw=f.read(64)
                    if raw[:4] not in (b'RIFF',b'RF64') or raw[8:12]!=b'WAVE':
                        supplemental_warnings.append(f'Invalid WAV signature: {supp}:{n}')
                    else:
                        pos=12
                        while pos+24<=len(raw):
                            label=raw[pos:pos+4]; ln=int.from_bytes(raw[pos+4:pos+8],'little')
                            if label==b'fmt ' and ln>=16:
                                supplemental_formats[struct.unpack_from('<HHIIHH',raw,pos+8)[0:3]+(struct.unpack_from('<HHIIHH',raw,pos+8)[5],)]+=1
                                break
                            pos+=8+ln+(ln%2)
        complete_fileset=fileset|set(supplemental_files)
        patches=[]; errors=[]; zones=[]
        for name,p in patchpaths.items():
            doc,probs=parse_patch(z.read(p).decode('utf-8-sig',errors='replace'))
            errors.extend(f'{name}: {e}' for e in probs)
            for zone in doc['zones']:
                path=prefix+zone['sample'].lstrip('/')
                if path not in complete_fileset:errors.append(f'{name}: missing sample {zone["sample"]}')
                if not (0<=zone['low_note']<=zone['root_note']<=zone['high_note']<=127):errors.append(f'{name}: odd note range {zone}')
                zones.append((name,zone,path))
            patches.append(dict(id=name,name=doc.get('NAME',''),role=role_of(name),family=family_of(name),oneshot=doc.get('ONESHOT'),zones=len(doc['zones'])))
        for name in bank:
            if name not in patchpaths:errors.append('bank references missing patch: '+name)
        for name in patchpaths:
            if name not in bankset:errors.append('patch missing from bank: '+name)
        wavs=[n for n in allnames if n.startswith(prefix+'samples/') and n.lower().endswith('.wav')]
        formats=collections.Counter(); bad_wavs=[]
        for n in wavs:
            try:
                with z.open(n) as f:
                    # wave requires seeking, so inspect header only to get base RIFF/WAVE validation
                    raw=f.read(64)
                    if raw[:4] not in (b'RIFF',b'RF64') or raw[8:12]!=b'WAVE':raise ValueError('Not RIFF WAVE')
                    # Most file fmt headers fit first 64 bytes
                    pos=12; fmt=None
                    while pos+8<=len(raw):
                        label=raw[pos:pos+4]; ln=int.from_bytes(raw[pos+4:pos+8],'little')
                        if label==b'fmt ' and ln>=16 and pos+8+16<=len(raw):
                            codec,ch,rate,_,_,bits=struct.unpack_from('<HHIIHH',raw,pos+8);fmt=(codec,ch,rate,bits);break
                        pos+=8+ln+(ln%2)
                    if fmt:formats[fmt]+=1
                    else:bad_wavs.append(n+' (fmt header not in first 64 bytes)')
            except Exception as e:bad_wavs.append(n+' ('+str(e)+')')
        families=collections.defaultdict(lambda:{k:[] for k in ROLES})
        for p in patches:
            if p['role'] and p['family']:families[p['family']][p['role']].append(p['id'])
        sets=[]
        for name,parts in families.items():
            count=sum(bool(parts[k]) for k in ROLES)
            if count>=2:
                sets.append(dict(family=name,filled_roles=count,complete=count==4,parts={k:sorted(v) for k,v in parts.items()},warning='Name-based match only; key/tempo/audio compatibility unverified'))
        sets.sort(key=lambda s:(-s['filled_roles'],-sum(len(x) for x in s['parts'].values()),s['family']))
        with (out/'patch_index.json').open('w') as f:json.dump(patches,f,indent=2)
        with (out/'set_candidates.json').open('w') as f:json.dump(sets,f,indent=2)
        with (out/'validation_errors.txt').open('w') as f:f.write('\n'.join(errors+bad_wavs)+'\n' if errors or bad_wavs else 'No missing references, invalid zone ranges, or WAV headers found.\n')
        cat=collections.Counter(p['id'].split('_')[0] for p in patches)
        summary=dict(bank_entries=len(bank),unique_bank_entries=len(bankset),patch_definitions=len(patchpaths),sample_files=len(wavs)+len(supplemental_files),base_sample_files=len(wavs),supplemental_sample_files=len(supplemental_files),supplements=[str(p) for p in supplements],zones=len(zones),missing_sample_references=sum('missing sample' in e for e in errors),bank_mismatches=sum('bank' in e for e in errors),zone_errors=sum('odd note range' in e for e in errors),wav_header_warnings=len(bad_wavs)+len(supplemental_warnings),wav_formats=[dict(codec=k[0],channels=k[1],sample_rate=k[2],bits=k[3],count=v) for k,v in (formats+supplemental_formats).most_common()],candidate_families=len(sets),complete_four_role_families=sum(s['complete'] for s in sets),three_role_families=sum(s['filled_roles']==3 for s in sets),two_role_families=sum(s['filled_roles']==2 for s in sets),top_candidates=[dict(family=s['family'],roles=s['filled_roles'],patches=sum(len(v) for v in s['parts'].values())) for s in sets[:20]])
        with (out/'summary.json').open('w') as f:json.dump(summary,f,indent=2)
        with (out/'supplemental_manifest.json').open('w') as f:json.dump({k[len(prefix):]:{'archive':v[0],'entry':v[1]} for k,v in sorted(supplemental_files.items())},f,indent=2)
        with (out/'set_candidates.csv').open('w',newline='') as f:
            w=csv.writer(f);w.writerow(['family','roles','synth','bass','chord','lead','verification'])
            for s in sets:w.writerow([s['family'],s['filled_roles'],*[('; '.join(s['parts'][k])) for k in ROLES],'unverified name match'])
        return summary

if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('zip');ap.add_argument('--supplement',nargs='*',default=[],help='Additional sample-folder ZIPs, e.g. symple.zip bb_drums.zip');ap.add_argument('--output',default='rompler_analysis');a=ap.parse_args()
    s=analyze(pathlib.Path(a.zip),pathlib.Path(a.output),[pathlib.Path(p) for p in a.supplement]); print(json.dumps(s,indent=2))
