import csv, pathlib, statistics, sys
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
root=pathlib.Path(sys.argv[1])
sizes=['small','medium','large','extreme']
methods=['greedy','nearby']
fig, axes=plt.subplots(1,3,figsize=(13,4.3),layout='constrained')
summary=[]
for method in methods:
    rates=[]; times=[]; memory=[]
    for size in sizes:
        with (root/f'{size}-{method}.csv').open(newline='') as f: rows=list(csv.DictReader(f))
        rates.append(statistics.median(100*int(r['completed'])/int(r['input_missions']) for r in rows))
        times.append(statistics.median(float(r['total_ms']) for r in rows))
        memory.append(statistics.median(float(r['peak_memory_bytes'])/1048576 for r in rows))
        summary.append([size,method,rows[0]['completed'],rows[0]['input_missions'],f'{times[-1]:.2f}',f'{memory[-1]:.2f}',f"{statistics.median(float(r['planning_score']) for r in rows):.3f}",rows[0]['budget_stop']])
    label='All ships' if method=='greedy' else 'Nearby 8 ships'
    for ax,values in zip(axes,[rates,times,memory]): ax.plot([s.title() for s in sizes],values,marker='o',label=label)
for ax,title,ylabel in zip(axes,['Mission completion','Runtime (median of 3)','Peak resident memory (median of 3)'],['Completed / input missions (%)','Milliseconds (log scale)','MiB']):
    ax.set_title(title); ax.set_ylabel(ylabel); ax.grid(alpha=.25); ax.legend()
axes[0].set_ylim(0,100); axes[1].set_yscale('log')
fig.suptitle('Same search limits: 2,000,000 queue pops and 10,000 ship candidates; horizon 240 h',fontsize=11)
fig.savefig(root/'bounded-comparison.png',dpi=160)
fig.savefig(root/'bounded-comparison.svg')
svg=root/'bounded-comparison.svg'
svg.write_text('\n'.join(line.rstrip() for line in svg.read_text().splitlines())+'\n')
with (root/'comparison-summary.csv').open('w',newline='') as f:
    writer=csv.writer(f); writer.writerow(['dataset','method','completed','missions','median_ms','median_peak_mib','median_score','stop_reason']); writer.writerows(summary)
for row in summary: print(' | '.join(row))
