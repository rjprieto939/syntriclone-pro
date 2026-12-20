# -*- coding: utf-8 -*-
# Manual de usuario interactivo del XS-10 (emulador del Ensoniq ASR-10 en XStudio Suite)
from reportlab.lib.pagesizes import letter
from reportlab.lib.units import inch, mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT, TA_CENTER, TA_JUSTIFY
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Image, Table, TableStyle,
                                PageBreak, Flowable, KeepTogether, CondPageBreak, NextPageTemplate)
from reportlab.platypus.tableofcontents import TableOfContents
from PIL import Image as PILImage
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.fonts import addMapping
_F='/usr/share/fonts/truetype/dejavu/'
pdfmetrics.registerFont(TTFont('DejaVu', _F+'DejaVuSans.ttf'))
pdfmetrics.registerFont(TTFont('DejaVu-Bold', _F+'DejaVuSans-Bold.ttf'))
pdfmetrics.registerFont(TTFont('DejaVu-Oblique', _F+'DejaVuSans-Oblique.ttf'))
pdfmetrics.registerFont(TTFont('DejaVu-BoldOblique', _F+'DejaVuSans-BoldOblique.ttf'))
pdfmetrics.registerFont(TTFont('DejaVuMono-Bold', _F+'DejaVuSansMono-Bold.ttf'))
addMapping('DejaVu',0,0,'DejaVu'); addMapping('DejaVu',1,0,'DejaVu-Bold'); addMapping('DejaVu',0,1,'DejaVu-Oblique'); addMapping('DejaVu',1,1,'DejaVu-BoldOblique')

W, H = letter
GOLD = colors.HexColor('#C9A45C')
DARK = colors.HexColor('#1B1C1F')
INK = colors.HexColor('#222222')
GREY = colors.HexColor('#6B6B6B')
TEAL = colors.HexColor('#1F8F86')
LIGHT = colors.HexColor('#F4F1EA')
LINK = colors.HexColor('#1A5FA8')

ss = {}
ss['body'] = ParagraphStyle('body', fontName='DejaVu', fontSize=10.5, leading=14.5, textColor=INK, alignment=TA_LEFT, spaceAfter=6)
ss['h1'] = ParagraphStyle('h1', fontName='DejaVu-Bold', fontSize=21, leading=25, textColor=DARK, spaceBefore=4, spaceAfter=10)
ss['h2'] = ParagraphStyle('h2', fontName='DejaVu-Bold', fontSize=14, leading=18, textColor=DARK, spaceBefore=12, spaceAfter=6)
ss['h3'] = ParagraphStyle('h3', fontName='DejaVu-Bold', fontSize=11.5, leading=15, textColor=TEAL, spaceBefore=8, spaceAfter=3)
ss['small'] = ParagraphStyle('small', fontName='DejaVu', fontSize=8.5, leading=11, textColor=GREY)
ss['cell'] = ParagraphStyle('cell', fontName='DejaVu', fontSize=9, leading=11.5, textColor=INK)
ss['cellb'] = ParagraphStyle('cellb', fontName='DejaVu-Bold', fontSize=9, leading=11.5, textColor=INK)
ss['cellh'] = ParagraphStyle('cellh', fontName='DejaVu-Bold', fontSize=9, leading=11.5, textColor=colors.white)
ss['step'] = ParagraphStyle('step', parent=ss['body'], leftIndent=22, bulletIndent=4, spaceAfter=4, alignment=TA_LEFT)
ss['bullet'] = ParagraphStyle('bullet', parent=ss['body'], leftIndent=16, bulletIndent=4, spaceAfter=3, alignment=TA_LEFT)
ss['note'] = ParagraphStyle('note', parent=ss['body'], fontSize=9.8, leading=13.5, textColor=colors.HexColor('#3A3424'))
ss['caption'] = ParagraphStyle('caption', fontName='DejaVu-Oblique', fontSize=8.5, leading=11, textColor=GREY, alignment=TA_CENTER, spaceAfter=8)
ss['toc1'] = ParagraphStyle('toc1', fontName='DejaVu-Bold', fontSize=11, leading=16, leftIndent=0, textColor=DARK)
ss['toc2'] = ParagraphStyle('toc2', fontName='DejaVu', fontSize=9.8, leading=13.5, leftIndent=16, textColor=INK)


def lnk(target, text):
    return '<a href="#%s" color="#1A5FA8"><u>%s</u></a>' % (target, text)


def ext(url, text):
    return '<a href="%s" color="#1A5FA8"><u>%s</u></a>' % (url, text)


def key(t):
    """Nombre de boton del panel."""
    return '<font name="DejaVu-Bold" color="#8A6A2A">%s</font>' % t


def disp(t):
    """Texto de la pantalla."""
    return '<font name="DejaVuMono-Bold" color="#1F8F86" backColor="#E9F4F2">&nbsp;%s&nbsp;</font>' % t.replace(' ', '&nbsp;')


class Heading(Paragraph):
    def __init__(self, text, style, level, anchor):
        self.level, self.anchor, self.plain = level, anchor, text
        super().__init__('<a name="%s"/>%s' % (anchor, text), style)


def H1(text, anchor):
    return Heading(text, ss['h1'], 0, anchor)


def H2(text, anchor):
    return Heading(text, ss['h2'], 1, anchor)


def P(t, st='body'):
    return Paragraph(t, ss[st])


def bullets(items, st='bullet'):
    return [Paragraph(i, ss[st], bulletText='\u2022') for i in items]


def steps(items):
    return [Paragraph(t, ss['step'], bulletText='%d.' % (n + 1)) for n, t in enumerate(items)]


class NoteBox(Flowable):
    def __init__(self, title, text, color=GOLD, width=None):
        super().__init__()
        self.title, self.text, self.color = title, text, color
        self.p = Paragraph('<b>%s</b>&nbsp;&nbsp;%s' % (title, text), ss['note'])
        self.w = width

    def wrap(self, aw, ah):
        self.aw = aw
        w, h = self.p.wrap(aw - 22, ah)
        self.h = h + 14
        return aw, self.h

    def draw(self):
        c = self.canv
        c.setFillColor(colors.HexColor('#FBF6EA'))
        c.setStrokeColor(self.color)
        c.roundRect(0, 0, self.aw, self.h, 5, fill=1, stroke=0)
        c.setFillColor(self.color)
        c.rect(0, 0, 4, self.h, fill=1, stroke=0)
        self.p.drawOn(c, 13, 7)


def img(path, width, caption=None):
    im = PILImage.open(path)
    h = width * im.height / im.width
    out = [Image(path, width=width, height=h)]
    if caption:
        out.append(Paragraph(caption, ss['caption']))
    return out


def table(rows, widths, header=True, zebra=True):
    data = []
    for i, r in enumerate(rows):
        st = ss['cellh'] if header and i == 0 else ss['cell']
        data.append([c if isinstance(c, Flowable) else Paragraph(str(c), st) for c in r])
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [('VALIGN', (0, 0), (-1, -1), 'TOP'), ('LEFTPADDING', (0, 0), (-1, -1), 5), ('RIGHTPADDING', (0, 0), (-1, -1), 5),
             ('TOPPADDING', (0, 0), (-1, -1), 3), ('BOTTOMPADDING', (0, 0), (-1, -1), 3),
             ('LINEBELOW', (0, 0), (-1, -1), 0.25, colors.HexColor('#D8D2C4'))]
    if header:
        style += [('BACKGROUND', (0, 0), (-1, 0), DARK)]
    if zebra:
        for i in range(1 if header else 0, len(rows)):
            if i % 2 == 0:
                style.append(('BACKGROUND', (0, i), (-1, i), LIGHT))
    t.setStyle(TableStyle(style))
    return t


class PanelMap(Flowable):
    """Foto del panel con zonas que llevan a su explicacion (clic)."""
    def __init__(self, path, width, zones):
        super().__init__()
        im = PILImage.open(path)
        self.path, self.w, self.iw, self.ih = path, width, im.width, im.height
        self.h = width * im.height / im.width
        self.zones = zones

    def wrap(self, aw, ah):
        return self.w, self.h

    def draw(self):
        c = self.canv
        c.drawImage(self.path, 0, 0, self.w, self.h)
        s = self.w / self.iw
        c.setLineWidth(1.1)
        for n, (x0, y0, x1, y1, target, label) in enumerate(self.zones):
            rx0, rx1 = x0 * s, x1 * s
            ry0, ry1 = self.h - y1 * s, self.h - y0 * s
            c.setStrokeColor(colors.HexColor('#E8C36A'))
            c.setDash(3, 2)
            c.rect(rx0, ry0, rx1 - rx0, ry1 - ry0, stroke=1, fill=0)
            c.setDash()
            # numero
            c.setFillColor(colors.HexColor('#E8C36A'))
            c.circle(rx0 + 7, ry1 - 7, 6.2, stroke=0, fill=1)
            c.setFillColor(DARK)
            c.setFont('DejaVu-Bold', 7)
            c.drawCentredString(rx0 + 7, ry1 - 9.4, str(n + 1))
            c.linkRect('', target, (rx0, ry0, rx1, ry1), relative=1, thickness=0)


class Checklist(Flowable):
    """Lista de primeros pasos con casillas que se pueden marcar en el PDF."""
    def __init__(self, items, name):
        super().__init__()
        self.items, self.name = items, name
        self.ps = [Paragraph(t, ss['body']) for t in items]

    def wrap(self, aw, ah):
        self.aw = aw
        self.hs = [p.wrap(aw - 30, ah)[1] for p in self.ps]
        self.h = sum(h + 6 for h in self.hs)
        return aw, self.h

    def draw(self):
        c = self.canv
        y = self.h
        for i, (p, h) in enumerate(zip(self.ps, self.hs)):
            y -= h + 6
            c.acroForm.checkbox(name='%s_%d' % (self.name, i), x=0, y=y + h - 13, size=12, relative=True,
                                borderColor=GOLD, fillColor=colors.white, buttonStyle='check', borderWidth=1,
                                tooltip='Marcar cuando este hecho')
            p.drawOn(c, 22, y)


class ManualDoc(BaseDocTemplate):
    def __init__(self, fn, **kw):
        super().__init__(fn, pagesize=letter, leftMargin=0.85 * inch, rightMargin=0.85 * inch, topMargin=0.85 * inch,
                         bottomMargin=0.8 * inch, title=DOC_TITLE, author='XStudio Suite',
                         subject=DOC_SUBJECT, **kw)
        frame = Frame(self.leftMargin, self.bottomMargin, self.width, self.height, id='f')
        self.addPageTemplates([PageTemplate('cover', [Frame(0, 0, W, H, id='c', leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)], onPage=self.cover),
                               PageTemplate('normal', [frame], onPage=self.decorate)])

    def cover(self, c, doc):
        c.saveState()
        c.setFillColor(DARK)
        c.rect(0, 0, W, H, fill=1, stroke=0)
        c.setFillColor(ACCENT)
        c.rect(0, H - 9, W, 9, fill=1, stroke=0)
        c.restoreState()

    def decorate(self, c, doc):
        c.saveState()
        c.setStrokeColor(GOLD)
        c.setLineWidth(1.2)
        c.line(self.leftMargin, H - 0.6 * inch, W - self.rightMargin, H - 0.6 * inch)
        c.setFont('DejaVu-Bold', 8)
        c.setFillColor(DARK)
        c.drawString(self.leftMargin, H - 0.52 * inch, HEADER_LEFT)
        c.setFont('DejaVu', 8)
        c.setFillColor(GREY)
        c.drawRightString(W - self.rightMargin, H - 0.52 * inch, HEADER_RIGHT)
        # pie con navegacion
        y = 0.45 * inch
        c.setStrokeColor(colors.HexColor('#D8D2C4'))
        c.line(self.leftMargin, y + 12, W - self.rightMargin, y + 12)
        c.setFont('DejaVu', 8)
        c.setFillColor(LINK)
        items = FOOTER_LINKS
        x = self.leftMargin
        for label, target in items:
            w = c.stringWidth(label, 'DejaVu', 8)
            c.drawString(x, y, label)
            c.linkRect('', target, (x - 2, y - 3, x + w + 2, y + 9), relative=0, thickness=0)
            x += w + 18
        c.setFillColor(GREY)
        c.drawRightString(W - self.rightMargin, y, 'Página %d' % doc.page)
        c.restoreState()

    def afterFlowable(self, f):
        if isinstance(f, Heading):
            self.canv.bookmarkPage(f.anchor)
            self.canv.addOutlineEntry(f.plain.replace('&amp;', '&'), f.anchor, level=f.level, closed=f.level > 0)
            self.notify('TOCEntry', (f.level, f.plain, self.page, f.anchor))



DOC_TITLE = 'Manual'; DOC_SUBJECT = ''; HEADER_LEFT = ''; HEADER_RIGHT = ''; FOOTER_LINKS = [('Índice', 'indice')]; ACCENT = GOLD

def setup(title, subject, left, right, links, accent=None):
    global DOC_TITLE, DOC_SUBJECT, HEADER_LEFT, HEADER_RIGHT, FOOTER_LINKS, ACCENT
    DOC_TITLE, DOC_SUBJECT, HEADER_LEFT, HEADER_RIGHT, FOOTER_LINKS = title, subject, left, right, links
    if accent is not None: ACCENT = accent


def toc_page(story):
    story.append(H1('Índice', 'indice'))
    t = TableOfContents()
    t.levelStyles = [ss['toc1'], ss['toc2']]
    story.append(t)
    story.append(PageBreak())


def cover(story, kicker, title, subtitle, image=None, imgw=5.6 * inch, note=None):
    story.append(Spacer(1, 1.0 * inch))
    story.append(Paragraph('<font color="#C9A45C">%s</font>' % kicker, ParagraphStyle('k', fontName='DejaVu-Bold', fontSize=11, leading=14, alignment=TA_CENTER, textColor=GOLD)))
    story.append(Spacer(1, 8))
    story.append(Paragraph(title, ParagraphStyle('t', fontName='DejaVu-Bold', fontSize=36, leading=42, alignment=TA_CENTER, textColor=colors.white)))
    story.append(Spacer(1, 6))
    story.append(Paragraph(subtitle, ParagraphStyle('s', fontName='DejaVu', fontSize=13, leading=18, alignment=TA_CENTER, textColor=colors.HexColor('#D8D2C4'))))
    story.append(Spacer(1, 28))
    if image:
        im = PILImage.open(image)
        h = imgw * im.height / im.width
        t = Table([[Image(image, width=imgw, height=h)]], colWidths=[W])
        t.setStyle(TableStyle([('ALIGN', (0, 0), (-1, -1), 'CENTER')]))
        story.append(t)
    if note:
        story.append(Spacer(1, 24))
        story.append(Paragraph(note, ParagraphStyle('n', fontName='DejaVu', fontSize=9.5, leading=13, alignment=TA_CENTER, textColor=colors.HexColor('#A9A39A'))))
    story.append(NextPageTemplate('normal'))
    story.append(PageBreak())
