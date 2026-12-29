# Reads a Freerouting .ses file: KiCad 7's own importer only works from its window.
import re
def load(path):
    s=open(path).read(); i=s.index('(routes'); res=re.search(r'\(resolution (\w+) (\d+)\)',s[i:]); k=float(res[2])*(1000 if res[1]=='um' else 1)
    tok=re.findall(r'"[^"]*"|[()]|[^\s()"]+',s[i:]); p=0
    def rd():
        nonlocal p; p+=1; o=[]
        while tok[p]!=')':
            if tok[p]=='(': o.append(rd())
            else: o.append(tok[p].strip('"')); p+=1
        p+=1; return o
    t=rd(); W=[];VI=[]
    for net in [n for x in t if x[0]=='network_out' for n in x[1:] if n[0]=='net']:
        for e in net[2:]:
            if e[0]=='wire':
                q=e[1]; c=[float(v)/k for v in q[3:]]; pts=[(c[j],-c[j+1]) for j in range(0,len(c),2)]
                W.append((net[1],q[1],float(q[2])/k,pts))
            elif e[0]=='via': VI.append((net[1],e[1],float(e[2])/k,-float(e[3])/k))
    return W,VI
