"""Portable native recording archives. Links/devices and traversal are rejected on import."""
import os, sys, tarfile, pathlib, tempfile
MAX_BYTES = 32 * 1024**3
MAX_FILES = 100000

def pack(source, output):
    source = pathlib.Path(source).resolve()
    if not source.is_dir(): raise ValueError('Recording directory does not exist')
    output = pathlib.Path(output).resolve()
    if output == source or source in output.parents: raise ValueError('Write the archive outside the recording')
    temporary = str(output) + '.partial'
    try:
        with tarfile.open(temporary, 'w:gz', dereference=True) as archive:
            count = size = 0
            for folder, dirs, files in os.walk(source, followlinks=False):
                dirs[:] = [d for d in dirs if not pathlib.Path(folder,d).is_symlink()]
                for name in files:
                    file = pathlib.Path(folder,name)
                    if not file.is_file(): continue
                    count += 1; size += file.stat().st_size
                    if count > MAX_FILES or size > MAX_BYTES: raise ValueError('Recording archive limit exceeded')
                    archive.add(str(file), arcname=str(pathlib.Path(source.name)/file.relative_to(source)), recursive=False)
        os.replace(temporary, output)
    except BaseException:
        if os.path.exists(temporary): os.unlink(temporary)
        raise

def unpack(source, destination):
    destination = pathlib.Path(destination).resolve()
    destination.mkdir(parents=True, exist_ok=True)
    if any(destination.iterdir()): raise ValueError('Destination must be empty')
    with tarfile.open(source, 'r:gz') as archive:
        members = archive.getmembers()
        if len(members)>MAX_FILES or sum(m.size for m in members)>MAX_BYTES: raise ValueError('Recording archive limit exceeded')
        roots = set()
        for member in members:
            path = pathlib.PurePosixPath(member.name)
            resolved = (destination/member.name).resolve()
            if path.is_absolute() or '..' in path.parts or destination not in resolved.parents or not (member.isfile() or member.isdir()):
                raise ValueError('Unsafe recording archive member: '+member.name)
            roots.add(path.parts[0])
        if len(roots)!=1: raise ValueError('Expected one recording directory')
        for member in members:
            target = destination/member.name
            if member.isdir(): target.mkdir(parents=True, exist_ok=True); continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.extractfile(member) as src, open(target,'xb') as dst:
                while True:
                    chunk = src.read(1024*1024)
                    if not chunk: break
                    dst.write(chunk)
            target.chmod(member.mode & 0o777)
    return str(destination/next(iter(roots)))

if __name__=='__main__':
    if sys.argv[1]=='pack': pack(sys.argv[2],sys.argv[3])
    elif sys.argv[1]=='unpack':
        trace = unpack(sys.argv[2],sys.argv[3])
        if len(sys.argv)>4: os.execv(sys.argv[4],[sys.argv[4],'replay',trace])
        print(trace)
    else: raise ValueError('Unknown archive action')
