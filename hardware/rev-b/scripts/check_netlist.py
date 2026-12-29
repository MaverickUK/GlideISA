# KiCad's own netlist against the intended connections (comps.json). Usage: check_netlist.py net.xml comps.json
import sys,json,xml.etree.ElementTree as T
net={}
for n in T.parse(sys.argv[1]).iter('net'):
    for x in n.iter('node'):
        nm=n.get('name').lstrip('/'); net[x.get('ref'),x.get('pin')]=None if nm.startswith('unconnected') else nm
want={(r,p):v for r,c in json.load(open(sys.argv[2])).items() if not r.startswith('#') for p,v in c['nets'].items()}
bad=[(k,net.get(k),want.get(k)) for k in sorted(set(net)|set(want)) if (net.get(k) or None)!=(want.get(k) or None)]
print(len(net),'pins,',len(want),'connected,',len(bad),'differences'); [print(' ',b) for b in bad[:40]]
one={}
for k,v in net.items():
    if v: one.setdefault(v,[]).append(k)
print('nets with one pin:',[ (k,v) for k,v in one.items() if len(v)<2]); sys.exit(bool(bad))
