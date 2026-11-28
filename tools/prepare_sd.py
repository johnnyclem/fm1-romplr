#!/usr/bin/env python3
"""Safely assemble a STAGING DIRECTORY (never writes directly to the MPC)."""
import argparse, pathlib, zipfile, shutil, json

BAD={'__MACOSX','.DS_Store'}
def safe_extract(zf,prefix,target,relative_folder=''):
    count=0
    for obj in zf.infolist():
        n=obj.filename
        if obj.is_dir() or any(part in BAD or part.startswith('._') for part in pathlib.PurePosixPath(n).parts):continue
        if not n.startswith(prefix):continue
        part=pathlib.PurePosixPath(n[len(prefix):])
        if part.is_absolute() or '..' in part.parts:raise ValueError('unsafe ZIP member: '+n)
        dest=target/relative_folder/pathlib.Path(*part.parts)
        dest.parent.mkdir(parents=True,exist_ok=True)
        with zf.open(obj) as src,dest.open('wb') as dst:shutil.copyfileobj(src,dst,1024*1024)
        count+=1
    return count

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--base',required=True);p.add_argument('--symple',required=True);p.add_argument('--drums',required=True)
    p.add_argument('--output',required=True);p.add_argument('--bank',default=str(pathlib.Path(__file__).resolve().parent.parent/'library/bank.txt'))
    p.add_argument('--force',action='store_true',help='allow replacing an existing staging dir')
    a=p.parse_args();target=pathlib.Path(a.output).expanduser().resolve()
    if target==pathlib.Path('/') or target==pathlib.Path.home() or len(target.parts)<4:raise SystemExit('Refusing unsafe staging directory')
    if target.exists():
        if not a.force:raise SystemExit('Staging directory exists; choose an empty path or --force')
        if any(target.iterdir()):raise SystemExit('For safety, --force requires an EMPTY directory')
    target.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(a.base) as z:
        bankentry=next(n for n in z.namelist() if n.endswith('patches/bank.txt'))
        prefix=bankentry[:-len('patches/bank.txt')]
        base_count=safe_extract(z,prefix,target)
    with zipfile.ZipFile(a.symple) as z:sym_count=safe_extract(z,'',target,'samples')
    with zipfile.ZipFile(a.drums) as z:drum_count=safe_extract(z,'',target,'samples')
    bad=target/'patches/bb_drums_snare_1'
    if bad.exists():shutil.rmtree(bad)
    (target/'patches/bank.txt').write_bytes(pathlib.Path(a.bank).read_bytes())
    bank=[s.strip() for s in (target/'patches/bank.txt').read_text().splitlines() if s.strip() and not s.startswith('#')]
    assert len(bank)==1718 and len(set(bank))==1718, 'Unexpected bank count'
    assert all((target/'patches'/n/'patch.txt').is_file() for n in bank),'Patch missing'
    missing=[]; zones=0
    for n in bank:
        for line in (target/'patches'/n/'patch.txt').read_text().splitlines():
            if line.startswith('ZONE '):
                path=line.split()[4];zones+=1
                if not (target/path).is_file():missing.append((n,path))
    if missing:raise SystemExit('Unresolved sample paths: '+str(missing[:10]))
    print(json.dumps({'output':str(target),'patches':len(bank),'zones':zones,'missing':len(missing),'extracted':{'base':base_count,'symple':sym_count,'drums':drum_count}},indent=2))

if __name__=='__main__':main()
