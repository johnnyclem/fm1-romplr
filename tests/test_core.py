import pathlib,sys,unittest,tempfile,json,random,struct,wave
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from rompler_core import parse_patch,select_patch,generate_set,write_smf,render_events

class CoreTests(unittest.TestCase):
    def test_patch_parser(self):
        p=parse_patch('x','NAME Guitar\nONESHOT 1\nATTACK 0.01\nZONE 60 0 127 samples/x.wav 1.0')
        self.assertEqual((p.name,p.oneshot,p.zones[0].root),('Guitar',True,60))
    def test_reject_escape(self):
        with self.assertRaises(ValueError):parse_patch('x','ZONE 60 0 127 samples/../secret.wav 1')
    def test_select(self):
        self.assertEqual(select_patch(['bass_one','synth_two'],category='bass'),'bass_one')
        with self.assertRaises(ValueError):select_patch(['bass_one'],exclude=['bass_one'])
    def test_sets(self):
        c=[{'family':'f','filled_roles':2,'parts':{'synth':['a'],'bass':['b'],'chord':[],'lead':[]}}]
        x=generate_set(c,'f',random.Random(1));self.assertEqual(x['parts']['bass'],'b');self.assertFalse(x['harmonic_verified'])
    def test_midi_and_audio(self):
        with tempfile.TemporaryDirectory() as t:
            root=pathlib.Path(t); (root/'samples').mkdir()
            with wave.open(str(root/'samples'/'x.wav'),'wb') as f:
                f.setnchannels(1);f.setsampwidth(2);f.setframerate(48000)
                f.writeframes(struct.pack('<'+'h'*4800,*([1000]*4800)))
            patch=parse_patch('p','NAME Test\nONESHOT 1\nZONE 60 0 127 samples/x.wav 1.0')
            ev=[{'tick':0,'type':'on','note':60,'velocity':100},{'tick':240,'type':'off','note':60,'velocity':0}]
            self.assertEqual(write_smf(ev,root/'x.mid'),2)
            self.assertEqual((root/'x.mid').read_bytes()[:4],b'MThd')
            r=render_events(patch,ev,root/'samples',root/'x.wav')
            self.assertEqual(r['note_count'],1)
            with wave.open(str(root/'x.wav')) as f:self.assertEqual(f.getframerate(),48000)

if __name__=='__main__':unittest.main()
