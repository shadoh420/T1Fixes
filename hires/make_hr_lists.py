"""Make the stock size files for the high resolution plugins.

1. DamageScale.txt: the stock size of each PNG in the stock Entities.zip (the shape skins).
   The DamageScale plugin reads it from plugins\\DamageScale.txt.
2. HiResHud.txt: the stock size of each PNG in the stock Interface.zip (HUD and GUI images).
   The HiResHud plugin reads it from plugins\\HiResHud.txt.

Map textures (interiors, sky) and skins do not need a list: in 1.40 their texture
coordinates do not depend on the bitmap size.

Usage: python make_hr_lists.py <stock Tribes folder> <out folder>
"""
import os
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


def write_sizes(stock_root, zip_name, out_path):
    sizes = zip_sizes(os.path.join(stock_root, 'base', zip_name))
    with open(out_path, 'w', newline='\r\n') as f:
        for k in sorted(sizes):
            name, (w, h) = sizes[k]
            f.write('%s %d %d\n' % (name, w, h))
    print('%s: %d stock sizes from %s' % (os.path.basename(out_path), len(sizes), zip_name))


def main():
    stock_root, out_dir = sys.argv[1:3]
    os.makedirs(out_dir, exist_ok=True)
    write_sizes(stock_root, 'Entities.zip', os.path.join(out_dir, 'DamageScale.txt'))
    write_sizes(stock_root, 'Interface.zip', os.path.join(out_dir, 'HiResHud.txt'))


if __name__ == '__main__':
    main()
