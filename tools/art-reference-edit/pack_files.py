"""Pack-owned text files must replace aliases rather than write into native data."""
import os
from pathlib import Path
import tempfile


def write_pack_text(folder, name, text):
    """Atomically publish one local pack file, including case-insensitive native README collisions."""
    folder = Path(folder)
    if not folder.is_dir() or folder.is_symlink():
        raise ValueError('Pack documentation needs an ordinary pack directory')
    if Path(name).name != name or name in ('', '.', '..'):
        raise ValueError('Pack documentation must be a direct child')
    matches = [p for p in folder.iterdir() if p.name.casefold() == name.casefold()]
    if len(matches) > 1:
        raise ValueError('Ambiguous case-folded pack documentation name')
    target = matches[0] if matches else folder / name
    if target.is_dir() and not target.is_symlink():
        raise ValueError('Pack documentation collides with a directory')
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=folder,
                                         prefix='.pack-text-', delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(text)
            stream.flush()
            os.fsync(stream.fileno())
        # POSIX replace replaces the final directory entry itself, never follows its symlink target.
        os.replace(temporary, target)
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()
