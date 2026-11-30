const $=id=>document.getElementById(id);
const labels={civilization:'Civilizimi · ngjarje dinamike',kaggle:'Kaggle · OpenFlights',small:'Small · 100 planetë',medium:'Medium · 1,000 planetë',large:'Large · 10,000 planetë',extreme:'Extreme · 100,000 planetë'};
const resources=['Ushqim','Ujë','Energji','Karburant','Ilaçe','Minerale','Materiale'];
const fmt=(value,d=2)=>Number(value).toLocaleString('sq-AL',{maximumFractionDigits:d});
const esc=value=>String(value??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let active=null,world=null;
// A deterministic schematic layout; positions do not represent travel distance.
let layoutScene=null,layoutPoints=null;
function positions(scene){
 if(scene===layoutScene)return layoutPoints;
 const nodes=scene.planets,points=new Map(),n=nodes.length;
 const anchors=[[180,155],[440,100],[320,305],[635,250],[620,90],[115,300]];
 nodes.forEach((p,i)=>{const a=i*2.399963,r=Math.sqrt((i+.5)/Math.max(n,1));points.set(p.id,n<=6?{x:anchors[i][0],y:anchors[i][1]}:{x:400+310*r*Math.cos(a),y:210+160*r*Math.sin(a)});});
 // Spread larger networks using graph connectivity, without changing their data.
 if(n>6)for(let step=0;step<100;step++){
  const forces=new Map(nodes.map(p=>[p.id,{x:0,y:0}]));
  for(let i=0;i<n;i++)for(let j=i+1;j<n;j++){
   const a=points.get(nodes[i].id),b=points.get(nodes[j].id),dx=a.x-b.x,dy=a.y-b.y,d2=Math.max(40,dx*dx+dy*dy),scale=110/d2;
   forces.get(nodes[i].id).x+=dx*scale;forces.get(nodes[i].id).y+=dy*scale;
   forces.get(nodes[j].id).x-=dx*scale;forces.get(nodes[j].id).y-=dy*scale;
  }
  for(const r of scene.routes){const a=points.get(r.from),b=points.get(r.to);if(!a||!b)continue;const dx=(b.x-a.x)*.0015,dy=(b.y-a.y)*.0015;forces.get(r.from).x+=dx;forces.get(r.from).y+=dy;forces.get(r.to).x-=dx;forces.get(r.to).y-=dy;}
  for(const [id,a] of points){const f=forces.get(id);a.x=Math.max(65,Math.min(735,a.x+Math.max(-4,Math.min(4,f.x))));a.y=Math.max(45,Math.min(365,a.y+Math.max(-4,Math.min(4,f.y))));}
 }
 layoutScene=scene;layoutPoints=points;return points;
}
function draw(scene,routeIds=[]){
 world=scene;const nodes=scene.planets,points=positions(scene),n=nodes.length;
 const chosen=new Set(routeIds),onPath=new Set();
 let svg='<defs><marker id="arrow" viewBox="0 0 10 10" refX="16" refY="5" markerWidth="5" markerHeight="5" orient="auto"><path d="M 0 0 L 10 5 L 0 10 z" fill="#918c7e"/></marker><marker id="chosen-arrow" viewBox="0 0 10 10" refX="16" refY="5" markerWidth="5" markerHeight="5" orient="auto"><path d="M 0 0 L 10 5 L 0 10 z" fill="#302f2b"/></marker></defs>';
 // Selected routes are painted last so they remain visible in dense networks.
 const routes=[...scene.routes].sort((a,b)=>Number(chosen.has(a.id))-Number(chosen.has(b.id)));
 for(const r of routes){const a=points.get(r.from),b=points.get(r.to);if(!a||!b)continue;const selected=chosen.has(r.id);if(selected){onPath.add(r.from);onPath.add(r.to);}svg+=`<line x1="${a.x}" y1="${a.y}" x2="${b.x}" y2="${b.y}" stroke="${selected?'#302f2b':'#a6a092'}" stroke-width="${selected?2.5:1}" opacity="${selected?1:chosen.size?.18:n>25?.25:.65}" marker-end="url(#${selected?'chosen-arrow':'arrow'})"/>`;}
 nodes.forEach(p=>{const a=points.get(p.id),selected=onPath.has(p.id),size=n>25?4:8;svg+=`<g><title>${esc(p.name)} · ${esc(p.population)} banorë${p.time_hours?' · shfaqet në '+esc(p.time_hours)+' h':''}</title>${selected?`<circle cx="${a.x}" cy="${a.y}" r="${size+6}" fill="none" stroke="#9b9584" stroke-width="1"/>`:''}<circle cx="${a.x}" cy="${a.y}" r="${size}" fill="${selected?'#302f2b':'#faf9f6'}" stroke="#67644f" stroke-width="1.5" ${p.time_hours?'stroke-dasharray="3 2"':''}/>${n<=25?`<text x="${a.x}" y="${a.y+29}" text-anchor="middle" fill="#444139" font-family="Georgia,serif" font-size="18">${esc(p.name)}</text>`:''}</g>`;});
 $('map').innerHTML=svg;$('world-size').textContent=`${n} vende në hartë`;
}
const eventNames={'events':'Ndryshim resursi','route-events':'Ndryshim rruge','ship-events':'Ngjarje anijeje','population-events':'Ndryshim popullsie','colony-events':'Koloni e re','mission-events':'Mision i ri','resource-availability':'Qasje në resurs','route-additions':'Rrugë e re'};
function showEvents(scene){$('event-count').textContent=scene.events.length;$('events').innerHTML=scene.events.length?scene.events.map(e=>`<div class="event"><time>ORA ${esc(e.time_hours)}</time><p>${eventNames[e.family]}</p><small>${esc(e.type||e.name||e.resource||'')} ${e.ship?'· Anija '+esc(e.ship):e.planet?'· Planeti '+esc(e.planet):e.route?'· Rruga '+esc(e.route):''}</small></div>`).join(''):'<p class="note">Ky skenar nuk ka ngjarje të paracaktuara.</p>';}
function display(data){active=data;const r=data.report;$('quality').textContent=fmt(r.civilization_quality);$('completed').textContent=`${fmt(r.completed,0)} / ${fmt(Number(r.input_missions)+Number(r.generated_missions)+Number(r.event_missions),0)}`;$('failed').textContent=`${r.failed} të dështuara · ${r.unscheduled} pa caktim`;$('time').textContent=fmt(r.total_ms)+' ms';$('memory').textContent='Memoria: '+fmt(Number(r.peak_memory_bytes)/1048576)+' MiB';$('delivered').textContent=fmt(r.delivered);$('shortage').textContent='Mungesat: '+fmt(r.unmet_consumption);draw(data.scene);showEvents(data.scene);$('mission-count').textContent=`${data.missions.length} misione të shfaqura`;
 $('missions').innerHTML=data.missions.length?data.missions.map((m,i)=>`<tr><td><button data-mission="${i}">#${esc(m.mission)}</button></td><td>${esc(m.origin)} → ${esc(m.destination)}</td><td>${resources[Number(m.resource)]}</td><td>${fmt(m.amount)}</td><td>${esc(m.ship||'—')}</td><td>${m.arrival?fmt(m.arrival)+' h':'—'}</td><td><span class="badge ${esc(m.status)}" title="${esc(m.reason)}">${{completed:'Përfunduar',failed:'Dështuar',unscheduled:'Pa caktim'}[m.status]||esc(m.status)}</span></td></tr>`).join(''):'<tr><td colspan="7">Nuk ka misione në këtë skenar.</td></tr>';
 $('map-label').textContent=labels[data.dataset]+' · hartë skematike';
}
$('missions').addEventListener('click',e=>{const b=e.target.closest('[data-mission]');if(!b||!active)return;document.querySelectorAll('tr.selected').forEach(t=>t.classList.remove('selected'));b.closest('tr').classList.add('selected');const m=active.missions[Number(b.dataset.mission)];draw(world,m.route_ids.split(';'));$('map-label').textContent=`Misioni #${m.mission} · ${m.reason||'rruga e planifikuar'}${m.status==='completed'?' · dërgesë e përfunduar':''}`;});
async function request(planner){const response=await fetch('/api/run',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({dataset:$('dataset').value,planner})});const data=await response.json();if(!response.ok)throw new Error(data.error);return data;}
async function execute(compare){$('run').disabled=$('compare').disabled=$('dataset').disabled=$('planner').disabled=true;$('comparison').hidden=true;try{$('status').textContent=compare?'Po llogaritet metoda bazë…':'Po llogaritet plani…';const baseline=compare?await request('greedy'):null;if(compare)$('status').textContent='Po llogaritet plani i zgjedhur me të njëjtat kufizime…';const result=await request($('planner').value);display(result);if(baseline){const fields=[['Cilësia Q','civilization_quality'],['Misione të kryera','completed'],['Mungesat','unmet_consumption'],['Koha (ms)','total_ms'],['Hapa kërkimi','states_explored']];$('comparison-body').innerHTML='<table><thead><tr><th>Matja</th><th>Baza · greedy</th><th>'+esc(result.planner)+'</th><th>Ndryshimi</th></tr></thead><tbody>'+fields.map(([label,key])=>{const delta=Number(result.report[key])-Number(baseline.report[key]);return `<tr><td>${label}</td><td>${fmt(baseline.report[key])}</td><td>${fmt(result.report[key])}</td><td>${delta>0?'+':''}${fmt(delta)}</td></tr>`;}).join('')+'</tbody></table>';$('comparison').hidden=false;}$('status').textContent=`Plani përfundoi. ${result.report.completed} misione të kryera · ${result.report.events} ngjarje.${result.report.budget_stop==='complete'?'':' U arrit kufiri i kërkimit.'}`;}catch(e){$('status').textContent='Gabim: '+e.message;}finally{$('run').disabled=$('compare').disabled=$('dataset').disabled=$('planner').disabled=false;}}
const plannerNotes={selective:'Merr parasysh rezervat dhe rëndësinë e misioneve.',hybrid:'Provon ndryshime në plan për të përmirësuar rezultatin.',greedy:'Cakton misionet sipas afatit. Përdoret si bazë krahasimi.'};
$('planner').addEventListener('change',()=>{$('planner-note').textContent=plannerNotes[$('planner').value];});
for(const id of ['dataset','planner']) $(id).addEventListener('change',()=>{$('status').textContent='Zgjedhja ndryshoi. Ekzekuto planin; rezultatet poshtë i përkasin ekzekutimit të fundit.';});
$('run').addEventListener('click',()=>execute(false));$('compare').addEventListener('click',()=>execute(true));
fetch('/api/presets').then(r=>r.json()).then(d=>{$('dataset').innerHTML=d.presets.map(k=>`<option value="${k}">${labels[k]}</option>`).join('');draw(d.scene);showEvents(d.scene);}).catch(e=>{$('status').textContent='Nuk u lidh me programin: '+e.message;});
