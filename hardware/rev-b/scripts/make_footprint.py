# Mini-HDMI socket XUNPU HDMI-201 (LCSC C720618). Drawn here from the pad positions in the
# JLCEDA/EasyEDA Official Library (https://easyeda.com, https://lceda.cn), package HDMI-SMD_HDMI-201.
# Not checked against a real part. Pin 1 is on the right when the opening points down.
o=['(footprint "HDMI_C_XUNPU_HDMI-201" (version 20221018) (generator glide)',' (layer "F.Cu")',' (descr "Mini HDMI type C socket, XUNPU HDMI-201, LCSC C720618. Dimensions from the JLCEDA/EasyEDA Official Library, https://easyeda.com")',' (attr smd)',
 ' (fp_text reference "REF**" (at 0 -1.6) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))',' (fp_text value "HDMI-201" (at 0 4) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))']
for n in range(1,20): o.append(f' (pad "{n}" smd rect (at {3.6-.4*(n-1):.3f} 0) (size 0.2 1.35) (layers "F.Cu" "F.Paste" "F.Mask"))')
for x in(-5.425,5.425):
    o.append(f' (pad "SH" thru_hole oval (at {x} 1.275) (size 1.2 2.2) (drill oval 0.6 1.6) (layers "*.Cu" "*.Mask"))'); o.append(f' (pad "SH" thru_hole oval (at {x} 5.775) (size 1.2 2) (drill oval 0.6 1.4) (layers "*.Cu" "*.Mask"))')
for x in(-3.75,3.75): o.append(f' (pad "" np_thru_hole circle (at {x} 1.9375) (size 1 1) (drill 1) (layers "*.Cu" "*.Mask"))')
def ln(a,b,c,d,l,w): o.append(f' (fp_line (start {a} {b}) (end {c} {d}) (stroke (width {w}) (type solid)) (layer "{l}"))')
for l,w,x,y0,y1 in(('F.Fab',.1,5.6,.28,7.78),('F.CrtYd',.05,6.3,-.95,8.1)):
    ln(-x,y0,x,y0,l,w); ln(x,y0,x,y1,l,w); ln(x,y1,-x,y1,l,w); ln(-x,y1,-x,y0,l,w)
for s in(-1,1): ln(s*5.6,2.6,s*5.6,4.5,'F.SilkS',.12)
o.append(' (model "${KIPRJMOD}/HDMI-201.wrl" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0)))'); o.append(')'); open('../kicad/GlideISA.pretty/HDMI_C_XUNPU_HDMI-201.kicad_mod','w').write('\n'.join(o)+'\n')
