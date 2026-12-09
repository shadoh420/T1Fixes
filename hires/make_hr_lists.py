"""Make the stock size files for the high resolution plugins.

1. DamageScale.txt: the stock size of each PNG in the stock Entities.zip (the shape skins).
   The DamageScale plugin reads it from plugins\\DamageScale.txt.
2. HiResHud.txt: the stock size of each PNG in the stock Interface.zip (HUD and GUI images)
   and in each stock *DML.zip (interior textures).
   The HiResHud plugin reads it from plugins\\HiResHud.txt.

HiResHud finds an image by its name only, and the game keeps one bitmap for each name. Thus
HiResHud.txt does not contain a name that has a different size in a different stock zip
(door, light): the plugin can make the other image smaller. A skin name with the same size
(display5, metal_64b, pannel2, wall1) is in the list; see the note in main().
The script prints each name that it does not put in the list.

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


def write_sizes(stock_root, zip_names, out_path, exclude=None):
    """exclude: name (no extension, lower case) -> reason; these names are not written."""
    sizes = {}
    for zip_name in zip_names:
        for k, (name, size) in zip_sizes(os.path.join(stock_root, 'base', zip_name)).items():
            sizes.setdefault(k, (name, size))
    for k in sorted(exclude or {}):
        for key in [s for s in sizes if os.path.splitext(s)[0] == k]:
            print('  not in the list: %s (%s)' % (sizes.pop(key)[0], exclude[k]))
    with open(out_path, 'w', newline='\r\n') as f:
        for k in sorted(sizes):
            name, (w, h) = sizes[k]
            f.write('%s %d %d\n' % (name, w, h))
    print('%s: %d stock sizes from %s' % (os.path.basename(out_path), len(sizes), ', '.join(zip_names)))


def main():
    stock_root, out_dir = sys.argv[1:3]
    os.makedirs(out_dir, exist_ok=True)
    base = os.path.join(stock_root, 'base')
    zips = sorted(z for z in os.listdir(base) if z.lower().endswith('.zip'))
    dml = [z for z in zips if z.lower().endswith('dml.zip')]
    # Each size of each name, in all stock zips.
    seen = {}
    for z in zips:
        try:
            for k, (name, size) in zip_sizes(os.path.join(base, z)).items():
                seen.setdefault(os.path.splitext(k)[0], {}).setdefault(size, z)
        except zipfile.BadZipFile:
            pass
    exclude = {k: 'two stock sizes: ' + ', '.join('%dx%d in %s' % (s[0], s[1], z) for s, z in v.items())
               for k, v in seen.items() if len(v) > 1}
    # A skin name with the same stock size as the interior texture stays in the list: the game
    # keeps one bitmap per name, and the stock size is right for both. The only harm of a listed
    # skin is a damaged copy of the wrong width, and the four such names in stock (display5,
    # metal_64b, pannel2, wall1) are on doors, elevators and pads, which have no damage skin.
    write_sizes(stock_root, ['Entities.zip'], os.path.join(out_dir, 'DamageScale.txt'))
    write_sizes(stock_root, ['Interface.zip'] + dml, os.path.join(out_dir, 'HiResHud.txt'), exclude)


if __name__ == '__main__':
    main()
