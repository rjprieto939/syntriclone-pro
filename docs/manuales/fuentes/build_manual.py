# El manual integrado (resources/manual.txt) en PDF
import re, sys
from reportlab.lib.pagesizes import letter
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import SimpleDocTemplate, Paragraph, Table, TableStyle, PageBreak, Spacer, KeepTogether
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
D='/usr/share/fonts/truetype/dejavu/'; pdfmetrics.registerFont(TTFont('S',D+'DejaVuSans.ttf')); pdfmetrics.registerFont(TTFont('B',D+'DejaVuSans-Bold.ttf')); pdfmetrics.registerFontFamily('S',normal='S',bold='B',italic='S',boldItalic='B')
src,out,knobs=sys.argv[1:4]
A=colors.HexColor('#0b6f94'); P=ParagraphStyle('p',fontName='S',fontSize=11,leading=16,spaceAfter=6); H1=ParagraphStyle('h1',parent=P,fontName='B',fontSize=20,leading=26,spaceAfter=10); H2=ParagraphStyle('h2',parent=P,fontName='B',fontSize=13,leading=18,spaceBefore=10,textColor=A,keepWithNext=1); L=ParagraphStyle('l',parent=P,leftIndent=20,bulletIndent=4); C=ParagraphStyle('c',parent=P,fontSize=10,leading=14,spaceAfter=0); N=ParagraphStyle('n',parent=P,backColor=colors.HexColor('#e8f4f9'),borderPadding=7,spaceBefore=8,spaceAfter=12)
k=re.findall(r'\{ ("[^}]*") \}',open(knobs).read()[open(knobs).read().index('knobNames (int f)'):])[:20]; k=[re.findall(r'"([^"]*)"',x) for x in k]
fmt=lambda s: re.sub(r'\*\*(.+?)\*\*',r'<b>\1</b>',s.replace('&','&amp;').replace('<','&lt;').replace('>','&gt;'))
s=[Paragraph('Manual de XStudio Suite',ParagraphStyle('t',parent=H1,fontSize=28,leading=36,spaceBefore=200)),Paragraph('Como usar el estudio y sus 20 máquinas. Es el mismo texto de Ayuda, Manual (F1).'.replace('Como','Cómo'),P)]; rows=[]
def flush():
    global rows
    if rows:
        n=len(rows[0]); w=[150]+[(500-150)/(n-1)]*(n-1) if n>1 else [500]
        s.append(Table([[Paragraph(('<b>%s</b>' if i==0 or j==0 else '%s')%fmt(c),C) for j,c in enumerate(r)] for i,r in enumerate(rows)],colWidths=w,repeatRows=1,style=TableStyle([('BACKGROUND',(0,0),(-1,0),colors.HexColor('#dcebf2')),('LINEBELOW',(0,0),(-1,-1),.4,colors.HexColor('#c4ced4')),('VALIGN',(0,0),(-1,-1),'TOP'),('TOPPADDING',(0,0),(-1,-1),5),('BOTTOMPADDING',(0,0),(-1,-1),5)]))); s.append(Spacer(1,10)); rows=[]
for x in open(src,encoding='utf-8').read().split('\n'):
    if x.startswith('|'): rows.append(x[1:].split('|')); continue
    flush()
    if not x or x.startswith('%maquina'): continue
    if x.startswith('# Atajos'): break
    if x.startswith('# '): s+= [PageBreak(),Paragraph(fmt(x[2:]),H1)]
    elif x.startswith('## '): s.append(Paragraph(fmt(x[3:]),H2))
    elif x.startswith('- '): s.append(Paragraph(fmt(x[2:]),L,bulletText='•'))
    elif x[:2] in('> ','! '): s.append(Paragraph(fmt(x[2:]),N))
    elif re.match(r'\d+\. ',x): s.append(Paragraph(fmt(x.split('. ',1)[1]),L,bulletText=x.split('.')[0]+'.'))
    elif x.startswith('%mpk'):
        s.append(Paragraph('Perillas de la MPK',H2)); q=k[int(x[5:])]; rows=[['Perilla','Mueve']]+[['K%d'%(i+1),q[i]] for i in range(8)]; flush()
    else: s.append(Paragraph(fmt(x),P))
foot=lambda c,d:(c.setFont('S',8.5),c.setFillColor(colors.grey),c.drawRightString(556,30,str(d.page)))
SimpleDocTemplate(out,pagesize=letter,leftMargin=56,rightMargin=56,topMargin=54,bottomMargin=54,title='Manual de XStudio Suite').build(s,onFirstPage=lambda c,d:None,onLaterPages=foot)
