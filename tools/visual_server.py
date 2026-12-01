"""Local, bounded CSV explorer for the real C++ simulator. No optimizer lives here."""
import argparse
import csv
import json
import math
import re
import shutil
import subprocess
import threading
import time
import uuid
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit, parse_qs

ROOT = Path(__file__).resolve().parents[1]
LOCK = threading.Lock()
RUNS = {}
TABLES = {'missions','resources','population','construction','spacecraft','forecasts','replanning','score','convergence'}
EVENTS = ('events','route-events','ship-events','population-events','colony-events','mission-events','resource-availability','route-additions')
COUNTS = {}

def records(path):
    if path.exists():
        with path.open(encoding='utf-8-sig', newline='') as f:
            yield from csv.DictReader(f)

def rows(path, limit=None):
    import itertools
    return list(itertools.islice(records(path), limit)) if limit is not None else list(records(path))

def count(path):
    if not path.exists(): return 0
    key=(str(path),path.stat().st_mtime_ns,path.stat().st_size)
    if key not in COUNTS: COUNTS[key]=sum(1 for _ in records(path))
    return COUNTS[key]

def presets():
    cases={'civilization':ROOT/'examples/civilization','kaggle':ROOT/'datasets/kaggle-openflights'}
    for name in ('small','medium','large','extreme'):
        for directory in (ROOT/'datasets'/name.capitalize(),ROOT.parent/f'dataset-{name}'):
            if (directory/'planets.csv').exists():
                cases[name]=directory
                break
    return cases

def metadata(dataset):
    directory=presets()[dataset]
    return {name:count(directory/(filename+'.csv')) for name,filename in (
        ('planets','planets'),('routes','routes'),('ships','spacecraft'),('missions','missions'),('facilities','facilities'))} | {
        'events':sum(count(directory/(name+'.csv')) for name in EVENTS),
        'horizon':48 if dataset=='civilization' else 240,
        'forecast_days':2 if dataset=='civilization' else 0,
        'construction_budget':20 if dataset=='civilization' else 0}

def scene(directory):
    planets=(rows(directory/'planets.csv',120)+rows(directory/'colony-events.csv',120))[:120]
    ids={p['id'] for p in planets}
    routes=rows(directory/'routes.csv',5000)+rows(directory/'route-additions.csv',120)
    events=[{'family':name,**r} for name in EVENTS for r in rows(directory/(name+'.csv'),100)]
    return {'planets':planets,'routes':[r for r in routes if r['from'] in ids and r['to'] in ids][:800],
            'events':sorted(events,key=lambda e:float(e['time_hours']))}

def table_page(run, name, page=0, status='', query=''):
    if name not in TABLES or page<0 or page>100000: raise ValueError('Tabela ose faqja nuk është e vlefshme.')
    if status not in ('','completed','failed','unscheduled'): raise ValueError('Gjendje e panjohur.')
    if len(query)>80: raise ValueError('Kërkimi është tepër i gjatë.')
    path=run/'plan'/(name+'.csv'); result=[]; total=0; size=50; fields=[]
    with path.open(encoding='utf-8-sig',newline='') as f:
        reader=csv.DictReader(f);fields=reader.fieldnames or []
        for row in reader:
            if status and row.get('status')!=status:continue
            # Exact ID search avoids confusing mission 1 with mission 10001.
            key={'missions':'mission','resources':'planet','population':'planet','spacecraft':'ship','construction':'facility','forecasts':'planet','replanning':'mission'}.get(name)
            if query and row.get(key)!=query:continue
            if page*size<=total<(page+1)*size:result.append(row)
            total+=1
    return {'rows':result,'columns':fields,'total':total,'page':page,'page_size':size}

def mission_detail(run, directory, mission_id):
    mission=next((m for m in records(run/'plan/missions.csv') if m['mission']==mission_id),None)
    if mission is None:raise ValueError('Misioni nuk u gjet.')
    route_ids=set(filter(None,mission['route_ids'].split(';')));routes=[]
    # Read the full graph: a mission outside the overview's first 120 nodes remains inspectable.
    for filename in ('routes','route-additions'):
        for r in records(directory/(filename+'.csv')):
            if r['id'] in route_ids:routes.append(r)
    ids={mission['origin'],mission['destination']}
    for r in routes:ids.update((r['from'],r['to']))
    planets=[]
    for filename in ('planets','colony-events'):
        for p in records(directory/(filename+'.csv')):
            if p['id'] in ids:planets.append(p)
    # Keep the textual route complete, bound the drawing for an extreme-length path.
    displayed=planets[:120];shown={p['id'] for p in displayed}
    return {'mission':mission,'route_ids':mission['route_ids'].split(';') if route_ids else [],
            'node_count':len(planets),'truncated':len(planets)>120,
            'scene':{'planets':displayed,'routes':[r for r in routes if r['from'] in shown and r['to'] in shown][:800],'events':[]}}

def number(data,key,default,low,high,integer=False):
    v=data.get(key,default)
    if isinstance(v,bool) or not isinstance(v,(int,float)) or not math.isfinite(v) or not low<=v<=high or (integer and int(v)!=v):
        raise ValueError(f'Vlerë e pavlefshme: {key}')
    return int(v) if integer else v

class Handler(BaseHTTPRequestHandler):
    def send(self,status,payload,kind='application/json; charset=utf-8'):
        data=json.dumps(payload,ensure_ascii=False,allow_nan=False).encode() if kind.startswith('application/json') else payload
        self.send_response(status);self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(data)))
        self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.end_headers();self.wfile.write(data)

    def valid_host(self):
        return self.headers.get('Host') in (f'127.0.0.1:{self.server.server_port}',f'localhost:{self.server.server_port}')

    def do_GET(self):
        if not self.valid_host():return self.send(403,{'error':'Host rejected'})
        url=urlsplit(self.path);q={k:v[0] for k,v in parse_qs(url.query).items()}
        try:
            if url.path=='/api/presets':return self.send(200,{'presets':list(presets())})
            if url.path=='/api/dataset':return self.send(200,metadata(q['dataset']))
            if url.path in ('/api/table','/api/mission','/api/download'):
                run_id=q['run']
                if not re.fullmatch('[a-f0-9]{32}',run_id) or run_id not in RUNS:raise ValueError('Ekzekutimi nuk u gjet. Ekzekuto përsëri planin.')
                info=RUNS[run_id];run=info['path']
                if url.path=='/api/table':return self.send(200,table_page(run,q['name'],int(q.get('page',0)),q.get('status',''),q.get('query','')))
                if url.path=='/api/mission':return self.send(200,mission_detail(run,info['dataset'],q['id']))
                name=q['name']
                if name not in TABLES|{'report'}:raise ValueError('Skedar i panjohur.')
                path=run/'report.csv' if name=='report' else run/'plan'/(name+'.csv')
                self.send_response(200);self.send_header('Content-Type','text/csv; charset=utf-8')
                self.send_header('Content-Disposition',f'attachment; filename="chronos-{name}.csv"')
                self.send_header('Content-Length',str(path.stat().st_size));self.send_header('X-Content-Type-Options','nosniff');self.end_headers()
                with path.open('rb') as f:shutil.copyfileobj(f,self.wfile)
                return
            assets={'/':('index.html','text/html'),'/app.js':('app.js','text/javascript'),'/style.css':('style.css','text/css')}
            if url.path not in assets:return self.send(404,{'error':'Not found'})
            name,kind=assets[url.path];self.send(200,(ROOT/'visual'/name).read_bytes(),kind+'; charset=utf-8')
        except (ValueError,KeyError,OSError) as e:self.send(400,{'error':str(e)})

    def do_POST(self):
        if not self.valid_host():return self.send(403,{'error':'Host rejected'})
        if self.path!='/api/run':return self.send(404,{'error':'Not found'})
        if self.headers.get('Origin') not in (None,f"http://{self.headers.get('Host')}"):return self.send(403,{'error':'Origin rejected'})
        if not LOCK.acquire(blocking=False):return self.send(409,{'error':'Një ekzekutim është duke punuar. Prit përfundimin.'})
        try:
            length=int(self.headers.get('Content-Length','0'))
            if not 0<length<=4096:raise ValueError('Invalid request size')
            data=json.loads(self.rfile.read(length))
            if not isinstance(data,dict) or not isinstance(data.get('dataset'),str):raise ValueError('Invalid dataset request')
            directory=presets()[data['dataset']];planner=data.get('planner','auto')
            if planner not in ('auto','greedy','hybrid','selective'):raise ValueError('Unknown planner')
            horizon=number(data,'horizon',48 if data['dataset']=='civilization' else 240,1,720)
            days=number(data,'forecast_days',2 if data['dataset']=='civilization' else 0,0,14)
            construction=number(data,'construction_budget',20 if data['dataset']=='civilization' else 0,0,100000,True)
            profile=data.get('budget','quick')
            if profile not in ('quick','extended'):raise ValueError('Kufi i panjohur.')
            node_cap,candidate_cap=(2000000,10000) if profile=='quick' else (8000000,400000)
            run=ROOT/'work/visual-runs'/uuid.uuid4().hex;run.mkdir(parents=True)
            command=[str(self.server.executable),'--dataset',str(directory),'--until-hours',str(horizon),'--planner',planner,
                     '--max-search-nodes',str(node_cap),'--max-candidates',str(candidate_cap),'--search-evaluations','12',
                     '--search-ms','5000','--planner-ms','20000','--objective','civilization','--summary',
                     '--construction-budget',str(construction),'--report',str(run/'report.csv'),'--plan-output',str(run/'plan')]
            # Let auto choose K. An explicit zero used to silently disable its scalable policy.
            if planner=='selective':command+=['--candidate-ships','8']
            if days:command+=['--forecast-days',str(days)]
            command+=['--react-to-events']
            start=time.perf_counter()
            completed=subprocess.run(command,capture_output=True,text=True,timeout=60,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0))
            wall_ms=(time.perf_counter()-start)*1000
            if completed.returncode:raise ValueError(completed.stderr.strip() or 'Programi C++ nuk përfundoi')
            RUNS[run.name]={'path':run,'dataset':directory}
            report=rows(run/'report.csv')[0]
            self.send(200,{'run':run.name,'planner':planner,'dataset':data['dataset'],'report':report,
                'settings':{'horizon':horizon,'forecast_days':days,'construction_budget':construction,'node_cap':node_cap,'candidate_cap':candidate_cap,'timeout_seconds':60},
                'wall_ms':wall_ms,'tables':{name:count(run/'plan'/(name+'.csv')) for name in sorted(TABLES)},
                'scene':scene(directory),'missions':rows(run/'plan/missions.csv',50)})
        except subprocess.TimeoutExpired:self.send(408,{'error':'Ekzekutimi kaloi 60 sekonda dhe u ndal. Ul horizontin ose përdor Auto pa parashikim për dataset të madh.'})
        except (ValueError,KeyError,OSError,IndexError) as e:self.send(400,{'error':str(e)})
        finally:LOCK.release()

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--executable',type=Path,required=True);parser.add_argument('--port',type=int,default=8765);args=parser.parse_args()
    server=ThreadingHTTPServer(('127.0.0.1',args.port),Handler);server.executable=args.executable.resolve(strict=True)
    print(f'Chronos Nexus: http://127.0.0.1:{args.port}',flush=True);server.serve_forever()
