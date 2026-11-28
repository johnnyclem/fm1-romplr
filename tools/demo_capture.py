#!/usr/bin/env python3
"""Render a short synthetic MIDI performance with the first real included patch and WAV.
Requires staged SD library prepared by prepare_sd.py."""
import argparse,pathlib,json
from rompler_core import parse_patch,write_smf,render_events
p=argparse.ArgumentParser();p.add_argument('sd_root');p.add_argument('--output',default='demo_out');args=p.parse_args()
root=pathlib.Path(args.sd_root);out=pathlib.Path(args.output);out.mkdir(parents=True,exist_ok=True)
name='acoustic_note_guitar_almostthere'; patch=parse_patch(name,(root/'patches'/name/'patch.txt').read_text())
events=[]
for i,n in enumerate([60,64,67,72]):
    events.append({'tick':i*480,'type':'on','note':n,'velocity':100})
    events.append({'tick':(i+1)*480,'type':'off','note':n,'velocity':0})
write_smf(events,out/'demo.mid',120)
result=render_events(patch,events,root/'samples',out/'demo.wav',120)
(out/'capture.json').write_text(json.dumps({'preset_id':name,'bpm':120,'ppq':480,'events':events,'render':result},indent=2))
print(json.dumps(result,indent=2))
