"""The page explains every choice of every setting, and no other: web.c has the settings, page.html the words for them."""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__)); page = open(here + '/../web/page.html').read(); web = open(here + '/../src/web.c').read(); bad = 0
def ok(good, what):
    global bad
    if not good: bad += 1; print('FAIL', what)
items = re.findall(r'\{ "([A-Z]+)", "([^"]+)", "([^"]+)", "([^"]+)", (GS_LOOK_\w+|\d, \d), (?:NULL|&lab\.\w+) \}', web)
table = web[web.index('items[] = {'):web.index('#define ITEMS')]
ok(len(items) == table.count('{ "'), 'only %d of the settings were read' % len(items))
text = page[page.index('const HELP={') + 11:]; text = text[:text.index('};') + 1]
helps = dict(re.findall(r"(?:[{\n])([A-Z]+):(\[(?:'(?:[^'\\]|\\.)*',?)*\]|'(?:[^'\\]|\\.)*')", text))
for name, group, title, words, bits in items:
    ok(name in helps, name + ' is not explained')
    lines = re.findall(r"'((?:[^'\\]|\\.)*)'", helps.get(name, '')); many = bits.endswith(', 0')
    ok(len(lines) == (1 if many else words.count('|') + 1), '%s has %d explanations for %d choices' % (name, len(lines), words.count('|') + 1))
    for l in lines: ok(5 <= len(l) <= 125, '%s: too long to read at a glance, or empty: %s' % (name, l))
for name in helps: ok(name in [i[0] for i in items], name + ' is explained, but is not a setting')
print('page: %d settings explained, %d wrong' % (len(items), bad)); sys.exit(bad > 0)
