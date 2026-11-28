"""Host-side reference tools for RmPLR. No MPC firmware hooks or device writes.

Patch syntax follows the supplied Daisy Pod files. ZONE final float interpreted
as linear gain provisionally; verify original firmware parser before release.
"""
from __future__ import annotations
import dataclasses, json, math, pathlib, random, re, struct, wave
from collections import deque

ROLES = ('synth','bass','chord','lead')

@dataclasses.dataclass(frozen=True)
class Zone:
    root: int
    low: int
    high: int
    path: str
    gain: float

@dataclasses.dataclass(frozen=True)
class Patch:
    id: str
    name: str
    oneshot: bool
    attack: float
    decay: float
    sustain: float
    release: float
    level: float
    zones: tuple[Zone,...]


def parse_patch(patch_id: str, content: str) -> Patch:
    props = {}
    zones=[]
    for ln, raw in enumerate(content.splitlines(),1):
        s=raw.strip()
        if not s or s.startswith('#'):continue
        key,_,rest=s.partition(' ')
        if key=='ZONE':
            v=rest.split(maxsplit=4)
            if len(v)!=5: raise ValueError(f'{patch_id}:{ln}: expected ZONE root low high path gain')
            root,low,high=map(int,v[:3]); gain=float(v[4]); path=v[3]
            if not 0 <= low <= root <= high <= 127:raise ValueError(f'{patch_id}:{ln}: invalid range')
            if not path.startswith('samples/') or '..' in pathlib.PurePosixPath(path).parts:raise ValueError(f'{patch_id}:{ln}: unsafe sample path')
            zones.append(Zone(root,low,high,path,gain))
        else:props[key]=rest
    if not zones:raise ValueError(f'{patch_id}: no zones')
    def val(k,default):return float(props.get(k,default))
    return Patch(patch_id,props.get('NAME',patch_id),props.get('ONESHOT','0')=='1',
                 val('ATTACK',0),val('DECAY',0),val('SUSTAIN',1),val('RELEASE',0),val('LEVEL',1),tuple(zones))


def select_patch(ids,category=None,exclude=(),rng=None):
    """Choose uniformly among eligible patches; skip list avoids repeats."""
    rng = rng or random.Random()
    options=[p for p in ids if (not category or p.startswith(category+'_')) and p not in exclude]
    if not options: raise ValueError('no eligible patches')
    return rng.choice(options)


def generate_set(candidates,family=None,rng=None,locked=None):
    """Family-matched candidates only; never assert harmonic compatibility."""
    rng=rng or random.Random(); locked=locked or {}
    choices=[c for c in candidates if (family is None or c['family']==family) and c['filled_roles']>=2]
    if not choices:raise ValueError('no candidate families')
    c=rng.choice(choices)
    parts={}
    for role in ROLES:
        pool=c['parts'].get(role,[])
        if role in locked:
            if locked[role] not in pool:raise ValueError(f'locked {role} not present in {c["family"]}')
            parts[role]=locked[role]
        else:parts[role]=rng.choice(pool) if pool else None
    return {'version':1,'family':c['family'],'parts':parts,'harmonic_verified':False}


def read_mono_pcm16(path):
    with wave.open(str(path),'rb') as w:
        if (w.getnchannels(),w.getsampwidth(),w.getframerate(),w.getcomptype()) != (1,2,48000,'NONE'):
            raise ValueError(f'incompatible WAV {path}: expected mono PCM16 48kHz')
        raw=w.readframes(w.getnframes())
    return struct.unpack('<'+'h'*(len(raw)//2),raw)


def render_events(patch:Patch,events,samples_root,output_path,bpm=120,tail_sec=1.0,normalize=False):
    """Offline deterministic PCM renderer (48 kHz mono), demonstration not realtime MPC DSP.
    Events: [{'type':'on'|'off','note':60,'velocity':100,'tick':0}], PPQ=480.
    Uses naive linear pitch resampling and amplitude ADSR; no sustain pedal or effects.
    """
    rate=48000; ppq=480
    ordered=sorted(events,key=lambda e:(e['tick'],e['type']!='off'))
    end=max((e['tick'] for e in ordered),default=0)
    end_seconds=end*60/(bpm*ppq)
    nframes=int((end_seconds+tail_sec)*rate)+1
    if nframes > rate*600:raise ValueError('render exceeds 10 minute safety limit')
    out=[0.0]*nframes
    active={}; notes=[]
    for e in ordered:
        note=int(e['note']); tick=int(e['tick'])
        if not 0<=note<=127 or tick<0:raise ValueError('bad note event')
        key=(int(e.get('channel',0)),note)
        if e['type']=='on' and int(e.get('velocity',0))>0:
            active.setdefault(key,[]).append(e)
        elif e['type'] in ('off','on'):
            if active.get(key):
                start=active[key].pop(0)
                notes.append((start,tick))
        else:raise ValueError('unknown event type')
    for stack in active.values():
        for start in stack:notes.append((start,end))
    cache={}
    for start,offtick in notes:
        note=int(start['note']); velocity=int(start['velocity'])
        if not 0<velocity<=127:continue
        zones=[z for z in patch.zones if z.low<=note<=z.high]
        for z in zones:
            source=pathlib.Path(samples_root)/pathlib.PurePosixPath(z.path).relative_to('samples')
            if source not in cache:cache[source]=read_mono_pcm16(source)
            audio=cache[source]
            pos0=round(start['tick']*60/(bpm*ppq)*rate)
            off=round(offtick*60/(bpm*ppq)*rate)
            speed=2**((note-z.root)/12)
            release_frames=round(patch.release*rate)
            # One-shot ignores note off; gated notes terminate after release. No looping in v0.
            for frame in range(max(0,min(nframes-pos0,math.ceil(len(audio)/speed)))):
                idx=frame*speed; i=int(idx)
                if i+1>=len(audio):break
                amp=1.0
                elapsed=frame/rate
                if patch.attack>0 and elapsed<patch.attack:amp=elapsed/patch.attack
                elif patch.decay>0 and elapsed<patch.attack+patch.decay:
                    amp=1-(1-patch.sustain)*(elapsed-patch.attack)/patch.decay
                else:amp=patch.sustain
                if not patch.oneshot and pos0+frame >= off:
                    if release_frames==0:break
                    r=(pos0+frame-off)/release_frames
                    if r>=1:break
                    amp*=1-r
                raw=audio[i]*(1-(idx-i))+audio[i+1]*(idx-i)
                out[pos0+frame]+=raw/32768*amp*patch.level*z.gain*velocity/127
    peak=max((abs(v) for v in out),default=0)
    gain=(0.98/peak if peak>0 else 1) if normalize else 1
    with wave.open(str(output_path),'wb') as f:
        f.setnchannels(1);f.setsampwidth(2);f.setframerate(rate)
        for idx in range(0,len(out),4096):
            buf=b''.join(struct.pack('<h',round(max(-1,min(0.999969,v*gain))*32767)) for v in out[idx:idx+4096])
            f.writeframesraw(buf)
    return {'frames':nframes,'seconds':nframes/rate,'peak_before_clip':peak,'note_count':len(notes)}


def write_smf(events,output_path,bpm=120,ppq=480):
    """Write standard MIDI type-0, tempo and note events; no quantization."""
    def vlq(n):
        if n<0:raise ValueError('negative tick')
        data=[n&127];n>>=7
        while n:data.insert(0,(n&127)|128);n>>=7
        return bytes(data)
    tempo=round(60000000/bpm)
    if not 1<=tempo<=0xffffff:raise ValueError('BPM out of supported range')
    msgs=[(0,0,b'\xff\x51\x03'+tempo.to_bytes(3,'big'))]
    for event in events:
        ch=int(event.get('channel',0));note=int(event['note']);v=int(event.get('velocity',0))
        if not 0<=ch<16 or not 0<=note<128 or not 0<=v<128:raise ValueError('invalid MIDI event')
        typ=event['type']
        msg=(bytes([0x90|ch,note,v]) if typ=='on' and v>0 else bytes([0x80|ch,note,0]))
        msgs.append((int(event['tick']),1 if msg[0]&0xf0==0x90 else 0,msg))
    msgs.sort(key=lambda v:(v[0],v[1])); buf=bytearray();last=0
    for tick,_,msg in msgs:
        buf.extend(vlq(tick-last));buf.extend(msg);last=tick
    buf.extend(b'\x00\xff\x2f\x00')
    output_path=pathlib.Path(output_path)
    output_path.write_bytes(b'MThd'+struct.pack('>IHHH',6,0,1,ppq)+b'MTrk'+struct.pack('>I',len(buf))+buf)
    return len(msgs)-1
