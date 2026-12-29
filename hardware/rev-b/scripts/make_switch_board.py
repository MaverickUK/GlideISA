# The switch board's schematic: the same pass-through, with a full-size HDMI socket, a regulator and a control header.
import json,re
from schlib import *; import passthrough
D='../../switch-board/'; lib=Lib(); passthrough.load(lib,ms9292())
for f in('Regulator_Linear:AMS1117-3.3','Connector_Generic:Conn_02x05_Odd_Even','Connector_Generic:Conn_01x02'): lib.load(f)
s=Sheet(lib,'GlideSwitch'); s.root=uid('switch-board')
passthrough.draw(s,25,85,False)
X=25; s.text('Power: 5 V in, 3.3 V for the converter',X,25,2.5,True)
s.place('J1','Connector_Generic:Conn_01x02','5 V in',X+15,45,{'1':'+5V','2':'GND'},'Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical')
s.place('U6','Regulator_Linear:AMS1117-3.3','AMS1117-3.3',X+60,42,{'3':'+5V','2':'+3V3','1':'GND'},'Package_TO_SOT_SMD:SOT-223-3_TabPin2','C6186',rx=-6,ry=-9)
for i,(r,n) in enumerate([('C1','+5V'),('C2','+3V3')]): s.place(r,'Device:C','10uF',X+95+i*18,45,{'1':n,'2':'GND'},passthrough.C8,'C15850')
s.text('Control header: rev A\'s LED signal can drive SEL. Left open, the PC picture shows.',X+150,25,2.5,True)
s.place('J2','Connector_Generic:Conn_02x05_Odd_Even','Control',X+185,45,{'1':'+5V','2':'GND','3':'VGA_SEL','4':'CONV_VS','5':'CONV_RST#','6':'+3V3','7':'CONV_SDA','8':'CONV_SCL','9':'MON_SDA_T','10':'MON_SCL_T'},'Connector_PinHeader_2.54mm:PinHeader_2x05_P2.54mm_Vertical',rx=-4,ry=-12,far={'1':15.24,'2':15.24,'6':15.24})
s.text('Pins 9 and 10 can carry 5 V.',X+165,62)
s.place('#FLG1','power:PWR_FLAG','PWR_FLAG',X+240,45,{'1':'+5V'},bom=False); s.place('#FLG2','power:PWR_FLAG','PWR_FLAG',X+260,45,{'1':'GND'},bom=False)
used=sorted({m for m in re.findall(r'lib_id "([^"]+)"','\n'.join(s.out))})
open(D+'GlideSwitch.kicad_sch','w').write(f'(kicad_sch (version 20230121) (generator eeschema)\n(uuid {s.root})\n(paper "A2")\n(title_block (title "Glide ISA switch board") (date "2026-12-29") (rev "1") (comment 1 "Tests the VGA pass-through before it goes on the card") (comment 2 "Design only: never built, no board layout yet"))\n(lib_symbols\n'+'\n'.join(lib.sym[k] for k in used)+'\n)\n'+'\n'.join(s.out)+'\n(sheet_instances (path "/" (page "1")))\n)\n')
json.dump(s.comp,open(D+'comps.json','w'),indent=1)
