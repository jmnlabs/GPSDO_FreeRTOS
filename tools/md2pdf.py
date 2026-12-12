# md2pdf.py — build the PDFs in ../doc from their Markdown: the manuals
# (MANUAL_*), the tuner's manual (README_TUNER_*) and the flash-ring bring-up
# notes (FLASH_RING_BRINGUP_*), each in EN, PL and ES - nine in one run of
# make_pdf_manuals.cmd (the last two since build 73).
#
# THIS REPLACED A STUB THAT POINTED SOMEWHERE ELSE. The file that used to sit
# here said "the working builder lives OUTSIDE the tree, at the project root,
# ../../md2pdf.py". Two problems with that, both of which had already bitten:
# the path is wrong for this tree (it resolves to gpsdo_v107/, and the builder
# is a level further up, in ZCodeProject/), and that copy has DOCS hardcoded to
#
#     C:\Users\Jarek\ZCodeProject\gpsdo_v5\GPSDO_FreeRTOS\doc
#
# so running it from here would have quietly rebuilt the v1.05 manuals and left
# these ones stale — which is exactly how they went stale. A builder that
# derives its paths from its own location cannot make that mistake. Override
# with MD2PDF_DOCS if you ever need to point it elsewhere on purpose.
#
# Convert each .md to PDF via HTML + a headless Chromium-family browser's
# print-to-pdf.
#
# Portable variant of md2pdf.py. The CSS below is byte-identical to the
# original — that stylesheet is the design work and every comment in it records
# a print bug someone already hit; this file only changes WHERE things are and
# WHICH browser renders them:
#
#   * paths are derived from this file's location instead of one machine's
#   * the browser is looked up: $MD2PDF_BROWSER, then Edge (Windows), then
#     chromium / chrome (Linux, macOS), then Playwright's bundled Chromium
#   * --no-sandbox is added only when running as root on Linux, where
#     Chromium refuses to start without it
#
# FONTS, AND WHY THE SHIPPED PDFs SHOULD STILL BE BUILT ON WINDOWS.
# The stylesheet asks for Segoe UI and falls back to Arial. On Windows with
# Edge you get Segoe UI. On a Linux box you get whatever substitutes — with
# fonts-liberation installed that is Liberation Sans, which is metric-compatible
# with Arial. Checked against the Edge-rendered MANUAL_EN.pdf: same 27 pages,
# same line breaks, no empty pages, only the typeface differs. So this is good
# for checking a manual renders, and for working when the Windows box is not
# to hand — but the PDFs that go out should be the Segoe UI ones, so that every
# published copy looks the same.

import markdown, re, subprocess, sys, os, platform

HERE  = os.path.dirname(os.path.abspath(__file__))
DOCS  = os.environ.get('MD2PDF_DOCS', os.path.join(HERE, '..', 'doc'))
DOCS  = os.path.abspath(DOCS)
BUILD = os.path.join(DOCS, 'pdf-build')
os.makedirs(BUILD, exist_ok=True)

def find_browser():
    env = os.environ.get('MD2PDF_BROWSER')
    if env:
        if os.path.exists(env): return env
        sys.exit('MD2PDF_BROWSER points at nothing: ' + env)
    cands = [
        r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',
        r'C:\Program Files\Microsoft\Edge\Application\msedge.exe',
        r'C:\Program Files\Google\Chrome\Application\chrome.exe',
        '/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge',
        '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
        '/opt/pw-browsers/chromium',
        '/usr/bin/chromium', '/usr/bin/chromium-browser',
        '/usr/bin/google-chrome', '/usr/bin/microsoft-edge',
    ]
    for c in cands:
        if os.path.exists(c): return c
    sys.exit('no Chromium-family browser found; set MD2PDF_BROWSER')

BROWSER = find_browser()
SANDBOX_OFF = (platform.system() == 'Linux' and hasattr(os, 'geteuid')
               and os.geteuid() == 0)

CSS_TEXT = """
@page { size: A4; margin: 17mm 16mm 18mm 16mm; }
html, body { margin: 0; padding: 0; background: #ffffff; }
body { font-family: "Segoe UI", Arial, "Helvetica Neue", sans-serif;
       font-size: 9.5pt; line-height: 1.45; color: #1a1a1a; hyphens: auto; }
h1 { font-size: 18.5pt; line-height: 1.25; margin: 0 0 4mm; }
h2 { font-size: 14pt; margin: 0 0 3mm; padding-bottom: 1.5mm;
     border-bottom: 1.2pt solid #36454f; break-before: page; break-after: avoid; }
h2:first-of-type { break-before: auto; }
h3 { font-size: 11.5pt; margin: 4mm 0 1.5mm; break-after: avoid; }
p { margin: 0 0 2.2mm; text-align: justify; }
ul, ol { margin: 0 0 2.5mm; padding-left: 6mm; }
li { margin-bottom: 0.9mm; }
blockquote { margin: 2.5mm 0; padding: 2mm 3.5mm; border-left: 2.5pt solid #567;
             background: #f2f4f6; }
blockquote p { margin: 0 0 1.5mm; }
blockquote p:last-child, blockquote ul:last-child { margin-bottom: 0; }
code { font-family: Consolas, "Cascadia Mono", Menlo, monospace; font-size: 88%;
       background: #eceff1; padding: 0 1pt; border-radius: 2pt;
       -webkit-box-decoration-break: clone; box-decoration-break: clone; }
/* without clone, a code span that wraps across lines paints EACH fragment
   with the FULL span's background width — bleeding past the page edge in
   the print PDF (fine on screen, wrong on paper) */
td code, th code { background: none; padding: 0; border-radius: 0; }
/* inline-code pills in narrow table cells wrap mid-span, and Chromium
   mis-paints the rounded fragment background into the page margin */
pre { background: #f6f8fa; border: 0.5pt solid #ccc; padding: 2.5mm;
      font-size: 8pt; line-height: 1.35; white-space: pre-wrap;
      overflow-wrap: anywhere; margin: 2mm 0 3mm; }
pre code { background: none; padding: 0; font-size: 100%; }
table { border-collapse: collapse; width: 100%; font-size: 8pt;
        margin: 2mm 0 3.5mm; }
th, td { border: 0.5pt solid #b8bcc0; padding: 1.2mm 2mm; text-align: left;
         vertical-align: top; overflow-wrap: anywhere; }
/* 'anywhere', not 'break-word': break-word does not shrink a table's
   min-content width, so wide tables got clipped at the page edge */
th { background: #e6e9ec; font-weight: 600; }
thead { display: table-header-group; }
tr { break-inside: avoid; }
hr { display: none; }  /* parts already start on a fresh page; an hr alone on
                          its own page renders as a blank page */
a { color: inherit; text-decoration: none; }
strong { font-weight: 600; }
"""

def slug(text):
    text = text.strip().lower()
    out = []
    for c in text:
        if c.isalnum() or c == '-':
            out.append(c)
        elif c == ' ':
            out.append('-')
        # everything else (punctuation, dashes) is dropped, GitHub-style
    return ''.join(out)

def add_heading_ids(html):
    def repl(m):
        tag, inner = m.group(1), m.group(2)
        plain = re.sub(r'<[^>]+>', '', inner)
        return '<%s id="%s">%s</%s>' % (tag, slug(plain), inner, tag)
    return re.sub(r'<(h[123])>(.*?)</\1>', repl, html)

# The lines at the top of each document - the languages, the PDFs, the project
# home - link to the other documents by relative paths ("MANUAL_PL.md",
# "../README.md"), and Chromium resolves a relative link against the HTML file
# it prints. So they reached the PDF as file:///C:/Users/.../doc/pdf-build/...,
# a path on the machine that built it and dead for every reader (build 75).
# Web links and the anchors within the document stay links; any other loses
# the link and keeps its text. The stylesheet prints links as plain text
# anyway, so the pages look as they did.
LINK_RE = re.compile(r'<a href="([^"]*)"([^>]*)>(.*?)</a>', re.S)

def unlink_local(html):
    def repl(m):
        href = m.group(1)
        if href.startswith('#') or re.match(r'(?i)(https?|mailto):', href):
            return m.group(0)
        return m.group(3)
    return LINK_RE.sub(repl, html)

# The manuals are books: every part (h2) opens a page. The tuner's manual and
# the flash-ring notes are short - eight sections of a few lines each in the
# notes - and a page per section would leave them mostly white paper, so there
# a section follows on the same page, with room above its heading. Added to
# CSS_TEXT, which stays as it was.
FLOW_CSS = """
h2 { break-before: auto; margin-top: 6mm; }
h2:first-of-type { margin-top: 4mm; }
"""

def build(md_name, lang, title, subject, chapters=True):
    src = os.path.join(DOCS, md_name)
    if not os.path.exists(src):
        print('skip (missing): ' + md_name); return
    text = open(src, encoding='utf-8').read()
    body = markdown.markdown(text, extensions=['tables', 'fenced_code'])
    # A pipe inside a table cell has to be written \| for GitHub to keep the
    # cell whole, and Python-Markdown then prints the backslash: `TL 0\|1` came
    # out as "TL 0\|1" in the PDF. In a cell it is always an escaped pipe.
    body = re.sub(r'<td>(.*?)</td>',
                  lambda m: m.group(0).replace('\\|', '|'), body, flags=re.S)
    body = add_heading_ids(body)
    body = unlink_local(body)
    # glue em-dashes to the preceding word (outside <pre>!) so a dash never
    # starts a line; NBSP inside code blocks would corrupt copy-paste
    body = re.sub(r'(<pre>.*?</pre>)|( \u2014 )',
                  lambda m: m.group(1) or '\u00A0\u2014 ',
                  body, flags=re.S)
    html = ('<!DOCTYPE html><html lang="%s"><head><meta charset="utf-8">'
            '<title>%s</title><style>%s</style></head><body>%s</body></html>'
            % (lang, title, CSS_TEXT + ('' if chapters else FLOW_CSS), body))
    html_path = os.path.join(BUILD, md_name.replace('.md', '.html'))
    open(html_path, 'w', encoding='utf-8').write(html)

    pdf_path = os.path.join(DOCS, md_name.replace('.md', '.pdf'))
    if os.path.exists(pdf_path):
        os.remove(pdf_path)
    # Rendered through Playwright's own Chromium. The previous direct call to
    # headless Edge broke the way headless Edge always eventually breaks: with
    # the user's browser open it handed the URL to the running instance and
    # exited rc=0 without printing (and a later Edge update killed even the
    # isolated-profile form). Playwright bundles a browser that has no shared
    # state with anything, so the render cannot be perturbed from outside.
    # Margins are zero HERE so the CSS @page rule (size A4, 17/16/18/16 mm)
    # stays the single source of pagination truth, as it was designed to be.
    from playwright.sync_api import sync_playwright
    with sync_playwright() as _pw:
        _br = _pw.chromium.launch()
        _pg = _br.new_page()
        _pg.goto('file:///' + html_path.replace('\\', '/'))
        _pg.pdf(path=pdf_path, format='A4', print_background=True,
                prefer_css_page_size=True,
                margin={'top': '0', 'bottom': '0', 'left': '0', 'right': '0'})
        _br.close()
    assert os.path.exists(pdf_path) and os.path.getsize(pdf_path) > 1000, \
        'render failed: %s' % md_name

    import pymupdf
    doc = pymupdf.open(pdf_path)
    doc.set_metadata({'title': title, 'author': 'J. M. Niewinski (jmnlabs)',
                      'subject': subject,
                      'creator': 'GPSDO_FreeRTOS v1.10 documentation'})
    doc.saveIncr()
    empty = [i + 1 for i in range(len(doc)) if len(doc[i].get_text().strip()) < 5]
    fonts = sorted({f[3].split('+')[-1] for pg in range(len(doc))
                    for f in doc[pg].get_fonts()})
    print('%s: %d pages, %.1f MB, empty pages: %s'
          % (os.path.basename(pdf_path), len(doc),
             os.path.getsize(pdf_path) / 1e6, empty or 'none'))
    print('    fonts: %s' % ', '.join(fonts))
    doc.close()

if __name__ == '__main__':
    print('render:  Playwright Chromium')
    print('docs:    ' + DOCS)
    build('MANUAL_EN.md', 'en', 'GPSDO v1.10 — User Manual (EN)',
          'Complete user manual: build, flash, calibrate, commands, algorithms 0-13')
    build('MANUAL_PL.md', 'pl', 'GPSDO v1.10 — Instrukcja obslugi (PL)',
          'Kompletna instrukcja: kompilacja, wgrywanie, kalibracja, komendy, algorytmy 0-13')
    build('MANUAL_ES.md', 'es', 'GPSDO v1.10 — Manual de usuario (ES)',
          'Manual completo: compilacion, grabacion, calibracion, comandos, algoritmos 0-13')
    build('README_TUNER_EN.md', 'en', 'GPSDO Tuner 1.10 — User Manual (EN)',
          'The PC tuner: requirements, version matching, tabs, plots, limitations',
          chapters=False)
    build('README_TUNER_PL.md', 'pl', 'GPSDO Tuner 1.10 — Instrukcja (PL)',
          'Tuner na PC: wymagania, zgodnosc wersji, zakladki, wykresy, ograniczenia',
          chapters=False)
    build('README_TUNER_ES.md', 'es', 'GPSDO Tuner 1.10 — Manual (ES)',
          'El tuner para PC: requisitos, versiones, pestanas, graficos, limitaciones',
          chapters=False)
    build('FLASH_RING_BRINGUP_EN.md', 'en', 'GPSDO v1.10 — Flash ring bring-up (EN)',
          'The settings ring in flash sector 7: backup, checks, back to defaults',
          chapters=False)
    build('FLASH_RING_BRINGUP_PL.md', 'pl', 'GPSDO v1.10 — Uruchomienie pierscienia Flash (PL)',
          'Pierscien ustawien w sektorze 7 Flash: kopia, sprawdzenie, powrot do domyslnych',
          chapters=False)
    build('FLASH_RING_BRINGUP_ES.md', 'es', 'GPSDO v1.10 — Puesta en marcha del anillo Flash (ES)',
          'El anillo de ajustes en el sector 7: copia, comprobaciones, valores por defecto',
          chapters=False)
