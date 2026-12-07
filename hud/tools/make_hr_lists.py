"""Make the two texture size files for high resolution textures.

1. DamageScale.txt: the stock size of each PNG in the stock Entities.zip (the shape skins).
   The DamageScale plugin reads it from plugins\\DamageScale.txt.
2. An hrfix list (mjhires format, no throwaway server) for an install with high resolution
   textures: the 2024 list, plus each map texture (stock copy in a *DML.zip) that the
   install has at a larger size than stock. Shape skins (Entities.zip) are not added: shapes
   do not need the stock size, and a listed skin with damage gives a wrong damage copy.

Usage: python make_hr_lists.py <stock install> <HD install> <out folder>
The game finds a loose file before a file in a zip, thus a loose file wins here too.
"""
import os
import re
import struct
import sys
import zipfile


def png_size(head):
    if head[:8] != b'\x89PNG\r\n\x1a\n':
        return None
    return struct.unpack('>II', head[16:24])


def zip_sizes(path):
    out = {}
    with zipfile.ZipFile(path) as zf:
        for info in zf.infolist():
            name = os.path.basename(info.filename)
            if name.lower().endswith('.png'):
                size = png_size(zf.open(info).read(24))
                if size:
                    out.setdefault(name.lower(), (name, size))
    return out


def install_sizes(root):
    """name -> (name, size, source). Loose files in base\\<folder> first, then the zips."""
    base = os.path.join(root, 'base')
    out = {}
    for folder in sorted(os.listdir(base)):
        path = os.path.join(base, folder)
        if os.path.isdir(path) and folder not in ('missions', 'scripts'):
            for f in os.listdir(path):
                if f.lower().endswith('.png'):
                    with open(os.path.join(path, f), 'rb') as fh:
                        size = png_size(fh.read(24))
                    if size:
                        out.setdefault(f.lower(), (f, size, 'base\\' + folder))
    for z in sorted(os.listdir(base)):
        if z.lower().endswith('.zip'):
            try:
                for k, (name, size) in zip_sizes(os.path.join(base, z)).items():
                    out.setdefault(k, (name, size, z))
            except zipfile.BadZipFile:
                pass
    return out


def stock_zip_of(stock_root):
    """name -> (stock size, stock zip) over the stock base zips."""
    base = os.path.join(stock_root, 'base')
    out = {}
    for z in sorted(os.listdir(base)):
        if z.lower().endswith('.zip'):
            for k, (name, size) in zip_sizes(os.path.join(base, z)).items():
                out.setdefault(k, (size, z))
    return out


def main():
    stock_root, hd_root, out_dir = sys.argv[1:4]
    os.makedirs(out_dir, exist_ok=True)

    entities = zip_sizes(os.path.join(stock_root, 'base', 'Entities.zip'))
    with open(os.path.join(out_dir, 'DamageScale.txt'), 'w', newline='\r\n') as f:
        for k in sorted(entities):
            name, (w, h) = entities[k]
            f.write('%s %d %d\n' % (name, w, h))
    print('DamageScale.txt: %d stock sizes' % len(entities))

    stock = stock_zip_of(stock_root)
    hd = install_sizes(hd_root)
    list_2024 = open(os.path.join(hd_root, 'config', 'Modules', 'mjhires2024.acs.cs')).read()
    old = re.findall(r'^\$mj::hr\[\$mj::hr_max\+\+\] = "(\S+) (\d+) (\d+)";', list_2024, re.M)
    have = {n.lower() for n, w, h in old}
    added, other = [], {}
    for k, (name, size, src) in sorted(hd.items()):
        if k not in stock or k in have:
            continue
        (sw, sh), szip = stock[k]
        if size[0] <= sw and size[1] <= sh:
            continue
        if szip.lower().endswith('dml.zip'):
            added.append((name, sw, sh, size, src))
        else:
            other[szip] = other.get(szip, 0) + 1
    with open(os.path.join(out_dir, 'mjhires_full.acs.cs'), 'w', newline='\r\n') as f:
        f.write('// hrfix list made by tools/make_hr_lists.py (T1HudStuff) from %s.\n' % hd_root)
        f.write('// The 2024 list (%d lines), then %d map textures that the install has at a larger\n' % (len(old), len(added)))
        f.write('// size than stock. No throwaway server: the DLL reads the list at the first connect.\n')
        f.write('// Do not add shape skins (armor, vehicles, turrets, stations): see DamageScale.\n')
        f.write('$mj::hr_max = 0;\n')
        for n, w, h in old:
            f.write('$mj::hr[$mj::hr_max++] = "%s %s %s";\n' % (n, w, h))
        f.write('// Added map textures (real size, source):\n')
        for name, sw, sh, size, src in added:
            f.write('$mj::hr[$mj::hr_max++] = "%s %d %d"; // %dx%d %s\n' % (name, sw, sh, size[0], size[1], src))
        f.write('echo("mjhires_full loaded, for " @ $mj::hr_max @ " images.");\n')
    print('mjhires_full.acs.cs: %d old + %d added map textures' % (len(old), len(added)))
    # Two risks of the stock DLL: it reads the list once (a name in a zip that is not
    # mounted at that time stays empty), and it locks each texture it loads (never freed).
    by_src, locked = {}, 0
    for k in [n.lower() for n, w, h in old] + [a[0].lower() for a in added]:
        if k in hd:
            name, (w, h), src = hd[k]
            sw, sh = stock[k][0] if k in stock else (w, h)
            if w > sw or h > sh:
                by_src[src] = by_src.get(src, 0) + 1
                locked += w * h * 4
    print('listed HD entries by source:', dict(sorted(by_src.items())))
    print('pixels locked if all HD entries load (4 bytes a pixel, no mipmaps): %.0f MB' % (locked / 2**20))
    print('larger than stock, not added (not map textures), by stock zip:', other)


if __name__ == '__main__':
    main()
