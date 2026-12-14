# independent check: pc_kit's selfdec.py (PyCryptodome) decrypts a SELF; prints the ELF sha1 only
import sys, hashlib
sys.path.insert(0, sys.argv[1]); import selfdec
raw, sce, sh, ai, meta, sections, keypool, ks = selfdec.decrypt_self(sys.argv[2], keys_path=sys.argv[3], log=lambda *a, **k: None)
elf = selfdec.rebuild_elf(raw, sh, meta, sections, keypool, log=lambda *a, **k: None)
elf = elf[0] if isinstance(elf, tuple) else elf
print("ELF sha1", hashlib.sha1(elf).hexdigest(), len(elf))
