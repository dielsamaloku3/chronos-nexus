import json
import unittest
from urllib.request import Request,urlopen
from urllib.error import HTTPError
class VisualIntegration(unittest.TestCase):
 def request(self,path,data=None,headers=None):
  return urlopen(Request('http://127.0.0.1:8765'+path,data=json.dumps(data).encode() if data is not None else None,headers={'Content-Type':'application/json',**(headers or {})}),timeout=70)
 def test_real_cpp_and_all_outputs(self):
  with self.request('/api/run',{'dataset':'civilization','planner':'auto'}) as r:d=json.load(r)
  self.assertEqual(d['report']['completed'],'3');self.assertEqual(d['report']['events'],'17')
  self.assertGreater(d['tables']['construction'],0);self.assertGreater(d['tables']['forecasts'],0)
  self.assertGreater(d['tables']['replanning'],0)
  for name in d['tables']:
   with self.request('/api/table?run='+d['run']+'&name='+name) as r:page=json.load(r)
   self.assertEqual(page['total'],d['tables'][name]);self.assertLessEqual(len(page['rows']),50)
  with self.request('/api/mission?run='+d['run']+'&id=4') as r:detail=json.load(r)
  self.assertEqual(detail['mission']['destination'],'4');self.assertIn('4',[p['id'] for p in detail['scene']['planets']])
  with self.request('/api/table?run='+d['run']+'&name=missions&status=failed') as r:page=json.load(r)
  self.assertEqual(page['total'],1);self.assertEqual(page['rows'][0]['mission'],'2')
  with self.request('/api/table?run='+d['run']+'&name=missions&query=2') as r:page=json.load(r)
  self.assertEqual(page['total'],1);self.assertEqual(page['rows'][0]['mission'],'2')
  with self.request('/api/download?run='+d['run']+'&name=missions') as r:
   self.assertIn('attachment',r.headers['Content-Disposition']);self.assertIn(b'mission,origin',r.read())
 def test_invalid_requests(self):
  for data in ({'dataset':'../../','planner':'auto'},{'dataset':'civilization','planner':'shell'},[],{'dataset':'civilization','horizon':True},{'dataset':'civilization','forecast_days':-1}):
   with self.assertRaises(HTTPError) as e:self.request('/api/run',data)
   self.assertEqual(e.exception.code,400)
  for path in ('/api/table?run=../../&name=missions','/api/download?run=bad&name=../report','/api/dataset?dataset=unknown'):
   with self.assertRaises(HTTPError) as e:self.request(path)
   self.assertEqual(e.exception.code,400)
 def test_origin_and_static_paths(self):
  with self.assertRaises(HTTPError) as e:self.request('/api/run',{'dataset':'civilization'}, {'Origin':'https://unrelated.example'})
  self.assertEqual(e.exception.code,403)
  with self.assertRaises(HTTPError) as e:self.request('/../README.md')
  self.assertEqual(e.exception.code,404)
if __name__=='__main__':unittest.main()
