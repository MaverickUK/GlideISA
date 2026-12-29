# The VGA pass-through, used by both the switch board and the rev B card.
R4='Resistor_SMD:R_0402_1005Metric'; C4='Capacitor_SMD:C_0402_1005Metric'; C8='Capacitor_SMD:C_0805_2012Metric'
OPEN='Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm'
VGA='Connector_Dsub:DSUB-15-HD_Female_Horizontal_P2.29x1.98mm_EdgePinOffset3.03mm_Housed_MountingHolesOffset4.94mm'
SO='Package_SO:SOIC-%s_P1.27mm'
def load(l,ms):
    for f in('74xx:74CBTLV3257','74xx:74LS157','74xx:74HC86','Connector:HDMI_C_1.4','Connector:HDMI_A_1.4','Connector:DE15_Receptacle_HighDensity_MountingHoles','Memory_EEPROM:24LC02','Device:R','Device:C','Device:L','Jumper:SolderJumper_2_Open','power:PWR_FLAG'): l.load(f)
    l.add_text('GlideVGA:MS9292',ms)
def draw(s,X,Y,mini):
    G='GND'
    s.text('Pi HDMI in',X,Y,2.5,True); s.text('HDMI to VGA converter (circuit from the MS9292 datasheet, figure 3)',X+75,Y,2.5,True)
    d=dict(d2p='HD2+',d2n='HD2-',d1p='HD1+',d1n='HD1-',d0p='HD0+',d0n='HD0-',cp='HDC+',cn='HDC-')
    if mini: s.place('J6','Connector:HDMI_C_1.4','mini HDMI',X+30,Y+55,{**{k:G for k in('1','4','7','10','13','SH')},'2':d['d2p'],'3':d['d2n'],'5':d['d1p'],'6':d['d1n'],'8':d['d0p'],'9':d['d0n'],'11':d['cp'],'12':d['cn'],'15':'HD_SCL','16':'HD_SDA','18':'HD_5V','19':'HD_HPD'},'GlideISA:HDMI_C_XUNPU_HDMI-201','C720618',rx=10,ry=-22)
    else: s.place('J6','Connector:HDMI_A_1.4','HDMI',X+30,Y+55,{**{k:G for k in('2','5','8','11','17','SH')},'1':d['d2p'],'3':d['d2n'],'4':d['d1p'],'6':d['d1n'],'7':d['d0p'],'9':d['d0n'],'10':d['cp'],'12':d['cn'],'15':'HD_SCL','16':'HD_SDA','18':'HD_5V','19':'HD_HPD'},'Connector_HDMI:HDMI_A_Molex_208658-1001_Horizontal',rx=10,ry=-22)
    n={1:'HDC-',2:'HDC+',3:'+1V2',4:'HD0-',5:'HD0+',6:'+3V3',7:'HD1-',8:'HD1+',9:'+1V2',10:'HD2-',11:'HD2+',12:'CONV_MCUSEL',13:'CONV_SDA',14:'CONV_SCL',15:'CONV_RST#',16:'+3V3',17:G,19:G,20:'+3V3',23:'CONV_HS',24:'CONV_VS',25:'CONV_VMID',29:'CONV_DACREF',30:G,31:'CONV_B',32:'CONV_G',33:'CONV_R',34:'+3V3',35:'CONV_DDC_SDA',36:'CONV_DDC_SCL',37:'+1V2',38:G,39:G,40:'+1V2',41:'CONV_LX',42:'+3V3',43:'HD_HPD',44:'HD_5V',45:'HD_SDA',46:'HD_SCL',47:'+3V3',48:'CONV_REXT',49:G}
    s.place('U7','GlideVGA:MS9292','MS9292',X+130,Y+65,{str(k):v for k,v in n.items()},'Package_DFN_QFN:QFN-48-1EP_6x6mm_P0.4mm_EP4.2x4.2mm_ThermalVias','C2874140',rx=-6,ry=-3)
    def row(items,x,y,step=15):
        for i,(ref,kind,val,a,b,lc,*o) in enumerate(items):
            f={'R':('Device:R',R4),'C':('Device:C',C4),'E':('Device:C',C8),'L':('Device:L','Inductor_SMD:L_Sunlord_SWPA4030S')}[kind]
            s.place(ref,f[0],val,x+i*step,y,{'1':a,'2':b},f[1],lc,dnp=bool(o))
    n1='C1525'; u10='C15850'; k10='C25744'; k47='C25900'
    row([('L2','L','10uH','CONV_LX','+1V2','C38117'),('C43','E','10uF','+1V2',G,u10),('C50','C','100nF','+1V2',G,n1),('C51','C','100nF','+1V2',G,n1),('C52','C','100nF','+1V2',G,n1),('C41','E','10uF','+3V3',G,u10),('C42','E','10uF','+3V3',G,u10),('C45','C','100nF','+3V3',G,n1),('C46','C','100nF','+3V3',G,n1),('C47','C','100nF','+3V3',G,n1),('C48','C','100nF','+3V3',G,n1),('C49','C','100nF','+3V3',G,n1)],X+10,Y+137)
    row([('C40','E','10uF','HD_5V',G,u10),('C44','E','10uF','CONV_VMID',G,u10),('R40','R','10k','CONV_REXT',G,k10),('R41','R','560','CONV_DACREF',G,'C25126'),('R42','R','75','CONV_R',G,'C25133'),('R43','R','75','CONV_G',G,'C25133'),('R44','R','75','CONV_B',G,'C25133'),('R45','R','10k','+3V3','CONV_RST#',k10),('R47','R','4.7k','+3V3','CONV_SDA',k47),('R48','R','4.7k','+3V3','CONV_SCL',k47),('R49','R','4.7k','+3V3','CONV_DDC_SDA',k47),('R50','R','4.7k','+3V3','CONV_DDC_SCL',k47)],X+10,Y+170)
    s.text('75R on the converter only. The PC picture is loaded by the monitor alone.',X,Y+190)
    # switches
    Q=X+215
    s.text('Colour switch: SEL low = PC',Q,Y,2.5,True)
    F=(SO%'16_3.9x9.9mm'); g=dict(fp=F,lcsc='C2652482')
    for u,(n2,n3,n4,nn) in enumerate([('PC_R','CONV_R','OUT_R','234'),('PC_G','CONV_G','OUT_G','567')],1):
        s.place('U8','74xx:74CBTLV3257','TS5V330C',Q+25,Y+15+(u-1)*20,{nn[0]:n2,nn[1]:n3,nn[2]:n4},unit=u,rx=-3,ry=-9,**g)
    s.place('U8','74xx:74CBTLV3257','TS5V330C',Q+25,Y+55,{'11':'PC_B','10':'CONV_B','9':'OUT_B'},unit=3,rx=-3,ry=-9,**g)
    s.place('U8','74xx:74CBTLV3257','TS5V330C',Q+25,Y+75,{'14':G,'13':G,'12':G},unit=4,rx=-3,ry=-9,**g)
    s.place('U8','74xx:74CBTLV3257','TS5V330C',Q+25,Y+102,{'1':'VGA_SEL','15':G,'16':'+5V','8':G},unit=5,rx=4,ry=8,**g)
    Z=Q+60
    s.text('Sync switch',Z,Y,2.5,True)
    s.place('U9','74xx:74LS157','74HCT157',Z+30,Y+40,{'1':'VGA_SEL','2':'PC_HS','3':'CONV_HS_P','4':'MUX_HS','5':'PC_VS','6':'CONV_VS_P','7':'MUX_VS','8':G,'10':G,'11':G,'13':G,'14':G,'15':G,'16':'+5V'},F,'C5969',rx=3,ry=-23)
    s.text('Converter sync polarity: bridge JP5 or JP6 to invert',Z,Y+76,1.8,True)
    H=dict(fp=SO%'14_3.9x8.7mm',lcsc='C6005')
    for u,(nn,yy) in enumerate([({'1':'CONV_HS','2':'POL_HS','3':'CONV_HS_P'},88),({'4':'CONV_VS','5':'POL_VS','6':'CONV_VS_P'},102),({'9':G,'10':G},116),({'12':G,'13':G},130)],1): s.place('U10','74xx:74HC86','74HCT86',Z+25,Y+yy,nn,unit=u,rx=-3,ry=-7.5,**H)
    s.place('U10','74xx:74HC86','74HCT86',Z+55,Y+102,{'14':'+5V','7':G},unit=5,rx=5,ry=0,**H)
    # connectors
    W=Z+75
    s.text('VGA in, from the PC',W,Y,2.5,True); s.text('VGA out, to the monitor',W,Y+66,2.5,True)
    com={k:G for k in('5','6','7','8','10','0')}; com.update({'4':'MON_ID2','9':'VGA_5V','11':'MON_ID0','12':'MON_SDA','15':'MON_SCL'})
    far={k:12.7 for k in('5','6','7','8','10')}
    DE='Connector:DE15_Receptacle_HighDensity_MountingHoles'
    s.place('J7',DE,'VGA in',W+25,Y+30,{**com,'1':'PC_R','2':'PC_G','3':'PC_B','13':'PC_HS','14':'PC_VS'},VGA,'C711364',rx=-5,ry=-23,far=far)
    s.place('J8',DE,'VGA out',W+25,Y+97,{**com,'1':'OUT_R','2':'OUT_G','3':'OUT_B','13':'OUT_HS','14':'OUT_VS'},VGA,'C711364',rx=-5,ry=-23,far=far)
    row([('R51','R','10k','PC_HS',G,k10),('R52','R','10k','PC_VS',G,k10),('R53','R','33','MUX_HS','OUT_HS','C25105'),('R54','R','33','MUX_VS','OUT_VS','C25105'),('R55','R','100','MON_SDA','MON_SDA_T','C25076'),('R56','R','100','MON_SCL','MON_SCL_T','C25076'),('R46','R','4.7k','VGA_SEL',G,k47),('R57','R','10k','POL_HS',G,k10),('R58','R','10k','POL_VS',G,k10)],Q+5,Y+170,13)
    row([('C53','C','100nF','+5V',G,n1),('C54','C','100nF','+5V',G,n1),('C55','C','100nF','+5V',G,n1),('C56','C','100nF','+3V3',G,n1,1)],W+70,Y+15,13)
    s.text('Optional EEPROM for converter settings. Leave off.',W+65,Y+38,1.5,True)
    s.place('U11','Memory_EEPROM:24LC02','24C02 (not fitted)',W+88,Y+58,{'1':G,'2':G,'3':G,'4':G,'5':'CONV_SDA','6':'CONV_SCL','7':G,'8':'+3V3'},SO%'8_3.9x4.9mm',dnp=True,bom=False,rx=8,ry=-10)
    s.text('Solder jumpers, all open',W+65,Y+78,1.5,True)
    for i,(r,a,b,t) in enumerate([('JP5','POL_HS','+5V','invert H'),('JP6','POL_VS','+5V','invert V'),('JP7','CONV_DDC_SDA','MON_SDA','ID data'),('JP8','CONV_DDC_SCL','MON_SCL','ID clock'),('JP9','CONV_MCUSEL','GND','ext. MCU')]): s.place(r,'Jumper:SolderJumper_2_Open',t,W+95,Y+88+i*10,{'1':a,'2':b},OPEN,bom=False,rx=-4,ry=-6)
    s.text('JP7 and JP8 let the converter read the monitor ID. Only for a PC that never does.',W+65,Y+136)
    s.place('#FLG10','power:PWR_FLAG','PWR_FLAG',W+75,Y+165,{'1':'HD_5V'},bom=False); s.place('#FLG11','power:PWR_FLAG','PWR_FLAG',W+90,Y+165,{'1':'+1V2'},bom=False)
