"""The points where Boss Match puts the player (tools/gen_native_entry_boxes.py): every one is inside the box that starts the game's own boss,
the header in the tree is the generated one, only that boss counts as evidence, and the script paths are picked right."""
import json, re, subprocess, sys, unittest, struct
from pathlib import Path
from types import SimpleNamespace
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'tools'))
import gen_native_entry_boxes as g
import boss_evidence
I=g.dis.Insn
class Paths(unittest.TestCase):
 def script(self,door=False,wrong=False):
  names=['entry','Function::Wait_InvadeBox_Online','Mission::GatherWarp','Character::CreateAndWait','Function::WaitWarpStart']
  ins=[I(0,0x3b,(10,)),I(10,0x2c,(4,77,0,0,2)),I(20,0x1f,(11,)),I(30,0x29,(78 if wrong else 77,)),I(40,0x2e,(4,0,0,0,0)),I(50,0x1b,(12,))]
  if door:ins.append(I(55,0x1f,(14,)))
  ins += [I(60,0x29,(99,)),I(70,0x1f,(13,))]
  return SimpleNamespace(names=names,syms=[(i,i+10,0) for i in range(5)],insns=ins)
 def test_exact_path(self):
  r=g.paths(self.script(),99);self.assertEqual(len(r),1);self.assertEqual(r[0]['box'],77)
 def test_door(self):self.assertFalse(g.paths(self.script(door=True),99))
 def test_wrong_gather(self):self.assertFalse(g.paths(self.script(wrong=True),99))
 def test_wrong_actor(self):self.assertFalse(g.paths(self.script(),98))
 def test_other_function(self):
  s=self.script();s.insns.insert(-2,I(56,0x3b,(10,)));self.assertFalse(g.paths(s,99))
class WavePaths(unittest.TestCase):
 def script(self,wave=42,host=True):
  names=['entry','Function::Wait_InvadeBox_HostOnly' if host else 'Function::Wait_InvadeBox_Online','Mission::GatherWarp','WaveBattle::RequestID']
  return SimpleNamespace(names=names,syms=[(i,i+10,0) for i in range(4)],insns=[I(0,0x3b,(10,)),I(10,0x2c,(4,77,78,0,0)),I(20,0x1f,(11,)),I(30,0x29,(88,)),I(40,0x2e,(4,0,0,0,0)),I(50,0x1b,(12,)),I(60,0x29,(wave,)),I(70,0x1b,(13,))])
 def enemy(self):
  b=bytearray(8+3*0x138);struct.pack_into('<II',b,0,0x20042200,3)
  for j,(pid,chr,wave,ordinal) in enumerate([(99,100,42,3),(98,101,42,1),(97,102,43,1)]):
   o=8+j*0x138;struct.pack_into('<II',b,o,pid,chr);struct.pack_into('<H',b,o+0x1a,wave);struct.pack_into('<I',b,o+0x1c,ordinal)
  return bytes(b)
 def test_host_wave_different_gather_box(self):
  r=g.paths(self.script(),99,42);self.assertEqual(len(r),1);self.assertEqual(r[0]['wait_boxes'],[77,78]);self.assertEqual(r[0]['wave'],42)
 def test_wrong_or_unlinked_wave_rejected(self):
  self.assertFalse(g.paths(self.script(),99,43));self.assertFalse(g.paths(self.script(),99))
 def test_online_path_still_requires_matching_box(self):self.assertFalse(g.paths(self.script(host=False),99,42))
 def test_enemy_wave_members_join_exact_group(self):
  r=g.wave_members(self.script(),self.enemy(),99);self.assertEqual([m['placement'] for m in r],[99,98]);self.assertEqual([m['ordinal'] for m in r],[3,1])
 def test_wave_link_rejects_wrong_selected_or_request(self):
  self.assertFalse(g.wave_members(self.script(),self.enemy(),97));self.assertFalse(g.wave_members(self.script(),self.enemy(),96));self.assertFalse(g.wave_members(self.script(43),self.enemy(),99))
 def test_warp_setting_request_uses_the_group_behind_the_bools(self):
  s=self.script();s.names=list(s.names)+['WaveBattle::RequestIDWithWhoWarpSetting'];s.syms=list(s.syms)+[(4,14,0)]
  s.insns=s.insns[:-1]+[g.dis.Insn(61,0x15,()),g.dis.Insn(62,0x15,()),g.dis.Insn(63,0x15,()),g.dis.Insn(64,0x15,()),g.dis.Insn(70,0x1b,(14,))]
  r=g.wave_members(s,self.enemy(),99);self.assertEqual([m['placement'] for m in r],[99,98])
  s.insns[-6]=g.dis.Insn(60,0x29,(43,));self.assertFalse(g.wave_members(s,self.enemy(),99))
 def test_wave_path_does_not_cross_function(self):
  s=self.script();s.insns.insert(-2,I(55,0x3b,(10,)));self.assertFalse(g.paths(s,99,42))
 def test_new_wait_invalidates_old_gather(self):
  s=self.script();s.insns[-2:-2]=[I(55,0x2c,(4,79,0,0,0)),I(56,0x1f,(11,))];self.assertFalse(g.paths(s,99,42))
 def test_oriented_box_contains_native_pose(self):
  q=bytearray(0xa0);struct.pack_into('<5f',q,0x10,206038.34375,4439.40185,302049.34375,0,-135.60321);struct.pack_into('<3f',q,0x28,3000.1987,609.3196,2084.7197)
  self.assertTrue(g.inside_xz(q,205000,302620));self.assertFalse(g.inside_xz(q,203290,301270))
class EntryPoints(unittest.TestCase):
 rows=g.arena_rows()
 def entries(self,text=None):
  text=text or (g.ROOT/'mod/training/native_entry_boxes_gen.h').read_text()
  return {(m[1],int(m[2])):[float(v.rstrip('f')) for v in m[4].split(', ')] for m in re.finditer(r'{"(\w+)", (\d+)u, (\d+)u, {([^}]+)}}',text)}
 def outside(self,entries):
  """as NativeEntryBoxFor picks: the header's point for this row and placement, else the table's spot"""
  return [r['id'] for r in self.rows if not g.in_box(r['geo'],*entries.get((r['id'],r['placement']),r['spot'])[:3])]
 def test_every_fight_starts_inside_its_box(self):
  self.assertGreaterEqual(len(self.rows),19);self.assertEqual(self.outside(self.entries()),[])
 def test_the_table_alone_fails_for_yamagata_okita_and_shiro(self):  # what 7b544a962 did: the game never created them
  self.assertEqual(self.outside({}),['R1CBC','R1DEA','RF8CE'])
 def test_practice_spot_is_not_the_entry_point(self):  # practice starts where the game puts the player after the intro
  spot={r['id']:r['spot'] for r in self.rows};self.assertEqual(spot['R1CBC'],[334650,10200,206713,89.1]);self.assertEqual(spot['R1DEA'],[181124,28406,140840,175.2])
 def test_header_is_the_generated_one(self):
  r=subprocess.run([sys.executable,'-I',str(g.ROOT/'tools/gen_native_entry_boxes.py'),'--check'],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
class Evidence(unittest.TestCase):
 own='ENTER R1CBC: native boss placement 65092 live; request-to-boss 9000 ms, warp-to-boss 1200 ms; no Training HP/Ki write'
 late=['ENTER R1CBC: no native boss after waiting; one in-mission arena fallback','ENTER R1CBC: fallback accepted 1, request-to-fallback 37000 ms','FIGHT start: Yamagata Masakage | boss | boss_id=R1CBC character_id=307259','STYLE MOVE: x | HIT | landed 2']
 def test_only_the_own_boss_counts(self):
  c=boss_evidence.boss_came
  self.assertEqual(c([self.own],'R1CBC',65092),'native');self.assertEqual(c(self.late,'R1CBC',65092),'replacement');self.assertEqual(c([self.own]+self.late,'R1CBC'),'replacement')
  self.assertEqual(c(self.late[2:],'R1CBC'),'unknown');self.assertEqual(c([self.own],'R1DEA'),'unknown');self.assertEqual(c([self.own],'R1CBC',1),'unknown')
 def test_the_entry_log_lines_are_the_ones_training_writes(self):
  s=(g.ROOT/'mod/training/training_native_entry.h').read_text()
  for part in ('native boss placement %u live','no native boss after waiting','fallback accepted %d','native wave member placement %u live','native script prerequisite placement %u live'):self.assertIn(part,s)
 def test_record_of_a_replacement_confirms_nothing(self):
  e=next(r for r in json.loads((g.ROOT/'tools/boss_confirmed.json').read_text(encoding='utf-8'))['rows'] if r['id']=='R1CBC')
  def confirmed(entry):
   import tempfile
   with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'c.json';p.write_text(json.dumps({'path_fields':list(entry['path']),'rows':[entry]}));o=dict(entry['path'],id='R1CBC');g.cat.apply_confirmed([o],p);return o['confirmed']
  self.assertEqual(confirmed(e),'-');self.assertEqual(confirmed(dict(e,log=self.late)),'-');self.assertEqual(confirmed(dict(e,log=[self.own])),e['date'])
 def test_confirmed_column_is_in_sync(self):
  r=subprocess.run([sys.executable,'-I',str(g.ROOT/'tools/rematch_catalog.py'),'--confirmed','--check'],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stdout+r.stderr)
if __name__=='__main__':unittest.main()
