# pack.py PROGRAM_FOLDER FILE.zip : packs LuxGram for Windows.
import os, sys, zipfile

folder, whole = sys.argv[1], sys.argv[2]
names = ['LuxGram.exe']
for root, _, files in os.walk(folder + '/modules'):
    names += [os.path.relpath(os.path.join(root, f), folder).replace('\\', '/') for f in files if not f.lower().endswith('.pdb')]
if not os.path.isfile(folder + '/LuxGram.exe') or len(names) < 2:
    sys.exit('the program is not complete in ' + folder)
with zipfile.ZipFile(whole, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for name in sorted(names):
        # Always the same date: the archive must not tell when and where it was packed.
        info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        with open(folder + '/' + name, 'rb') as f, z.open(info, 'w') as t:
            while block := f.read(1 << 20):
                t.write(block)
print('packed %d files, %.1f MB' % (len(names), os.path.getsize(whole) / 1e6))
