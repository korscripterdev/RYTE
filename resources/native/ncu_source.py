"""Convert Nsight Compute's source-correlated measurements without inventing time units."""
import csv, importlib, math, os, pathlib, sys

def convert(report, output):
    rows = {}
    for range_index in range(report.num_ranges()):
        section = report.range_by_idx(range_index)
        for action_index in range(section.num_actions()):
            action = section.action_by_idx(action_index)
            for name in action.metric_names():
                metric = action.metric_by_name(name)
                if metric is None or not metric.has_correlation_ids(): continue
                ids = metric.correlation_ids()
                if ids is None: continue
                for i in range(min(metric.num_instances(), ids.num_instances())):
                    try: source = action.source_info(ids.as_uint64(i))
                    except (ValueError,RuntimeError): continue
                    if source is None or not source.file_name() or source.line()<1: continue
                    value = metric.value(i)
                    if not isinstance(value,(int,float)) or not math.isfinite(value) or value<0: continue
                    key=(source.file_name(),source.line(),name,metric.unit() or 'count')
                    rows[key]=rows.get(key,0)+value
                    if len(rows)>200000: raise ValueError('Too many source measurements')
    if not rows: raise ValueError('No source-correlated metrics; compile with line info and collect source metrics')
    temporary=str(output)+'.partial'
    try:
        with open(temporary,'w',newline='',encoding='utf-8') as stream:
            writer=csv.writer(stream);writer.writerow(['File','Line','Metric','Unit','Value'])
            for key,value in sorted(rows.items()): writer.writerow([*key,value])
        os.replace(temporary,output)
    except BaseException:
        if os.path.exists(temporary):os.unlink(temporary)
        raise

if __name__=='__main__':
    # The SDK folder is explicitly chosen by the user; never search the workspace for Python modules.
    if sys.argv[2]:sys.path.insert(0,str(pathlib.Path(sys.argv[2]).resolve()))
    api=importlib.import_module('ncu_report')
    if sys.argv[1]=='--probe':print('Nsight Python interface ready')
    else:convert(api.load_report(sys.argv[1]),sys.argv[3])
