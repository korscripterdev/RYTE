"""LLDB command: ryte-hot-swap <JSON config path>.
Only stopped frames, exported entry points and explicitly registered state handles are supported.
"""
import json, shlex, struct, os
import lldb

def patch_bytes(triple, address):
    if 'x86_64' in triple:
        return b'\xf3\x0f\x1e\xfa\xff\x25\x00\x00\x00\x00' + struct.pack('<Q', address)
    if 'aarch64' in triple or 'arm64' in triple:
        return struct.pack('<IIIIQ', 0xd503245f, 0x58000070, 0xd61f0200, 0xd503201f, address)
    raise RuntimeError('Unsupported patch architecture: ' + triple)

def migrate_bytes(old, before, after):
    size = int(after['size'])
    if not 0 < size <= 16 * 1024 * 1024:
        raise RuntimeError('State allocation is out of range')
    output = bytearray(size)
    previous = {f['name']:f for f in before['fields']}
    for field in after['fields']:
        offset, length = int(field['offset']), int(field['size'])
        if any(marker in str(field.get('type','')).lower() for marker in ('*','&','ptr','pointer')):
            raise RuntimeError('Pointer fields need an explicit migration callback')
        if offset < 0 or length <= 0 or offset + length > size:
            raise RuntimeError('Invalid new field layout')
        prior = previous.get(field['name'])
        if prior:
            start = int(prior['offset'])
            if prior.get('type') != field.get('type') or int(prior['size']) != length:
                raise RuntimeError('Field type changed: ' + field['name'])
            if start < 0 or start + length > len(old):
                raise RuntimeError('Invalid old field layout')
            output[offset:offset+length] = old[start:start+length]
    return bytes(output)

def run(debugger, command, result, internal_dict):
    process = None
    attached = False
    edits = []
    allocations = []
    loaded_image = None
    try:
        with open(shlex.split(command)[0], encoding='utf-8') as source:
            config = json.load(source)
        target = debugger.CreateTarget('')
        error = lldb.SBError()
        process = target.AttachToProcessWithID(debugger.GetListener(), int(config['pid']), error)
        if error.Fail(): raise RuntimeError(error.GetCString())
        attached = True
        if process.GetState() != lldb.eStateStopped: raise RuntimeError('Target did not stop')
        symbol = config['symbol']
        matches = target.FindFunctions(symbol)
        originals = []
        executable = os.path.realpath(str(target.GetExecutable()))
        requested_image = config.get('originalImage', '')
        for i in range(matches.GetSize()):
            candidate = matches.GetContextAtIndex(i)
            path = str(candidate.GetModule().GetFileSpec())
            if requested_image:
                if path == requested_image or os.path.basename(path) == requested_image: originals.append(candidate)
            elif os.path.realpath(path) == executable:
                originals.append(candidate)
        if len(originals) != 1: raise RuntimeError('Select one exported function in the executable, or specify originalImage for a library')
        context = originals[0]
        original = context.GetFunction()
        if not original.IsValid(): original = context.GetSymbol()
        start, end = original.GetStartAddress().GetLoadAddress(target), original.GetEndAddress().GetLoadAddress(target)
        if end <= start: raise RuntimeError('The original function has no bounded symbol range')
        for thread in process:
            for frame in thread:
                if start <= frame.GetPC() < end or (frame.GetFunctionName() or '').split('(')[0].lstrip(':') == symbol.lstrip(':'):
                    raise RuntimeError('A thread is executing this function; retry at a safe point')
        loaded_image = process.LoadImage(lldb.SBFileSpec(os.path.abspath(config['library'])), error)
        if error.Fail(): raise RuntimeError(error.GetCString())
        module = next((m for m in target.modules if os.path.realpath(str(m.GetFileSpec())) == os.path.realpath(config['library'])), None)
        if module is None: raise RuntimeError('The replacement module was not loaded')
        candidates = module.FindFunctions(symbol)
        if candidates.GetSize() != 1: raise RuntimeError('The replacement must export one matching symbol')
        replacement = candidates.GetContextAtIndex(0).GetFunction()
        if not replacement.IsValid(): replacement = candidates.GetContextAtIndex(0).GetSymbol()
        address = replacement.GetStartAddress().GetLoadAddress(target)
        patch = patch_bytes(target.GetTriple(), address)
        if end-start < len(patch): raise RuntimeError('The function is too short for a safe entry patch')
        pointer_size = target.GetAddressByteSize()
        if pointer_size != 8 or target.GetByteOrder() != lldb.eByteOrderLittle:
            raise RuntimeError('Only 64-bit little-endian targets are supported')
        layouts = config.get('state', [])
        if len(layouts)>16: raise RuntimeError('Too many state handles in one transaction')
        if layouts and not config.get('stateHandlesOnly', False):
            raise RuntimeError('Migration requires registered handles with no cached aliases')
        # Validate every migration and resolve every handle before changing any application memory.
        migrations = []
        for state in layouts:
            handle = target.FindFirstGlobalVariable(state['handle'])
            location = handle.GetLoadAddress()
            if not handle.IsValid() or location == lldb.LLDB_INVALID_ADDRESS:
                raise RuntimeError('State handle not found: ' + state['handle'])
            previous_address = handle.GetValueAsUnsigned()
            old = process.ReadMemory(previous_address, int(state['before']['size']), error)
            if error.Fail(): raise RuntimeError(error.GetCString())
            migrations.append((location, migrate_bytes(old, state['before'], state['after'])))
        for location, data in migrations:
            options = lldb.SBExpressionOptions()
            options.SetTimeoutInMicroSeconds(2000000)
            value = target.EvaluateExpression('(void*)malloc(%d)' % len(data), options)
            if value.GetError().Fail() or not value.GetValueAsUnsigned(): raise RuntimeError('Could not allocate migrated state')
            allocated = value.GetValueAsUnsigned()
            allocations.append(allocated)
            if process.WriteMemory(allocated, data, error) != len(data) or error.Fail(): raise RuntimeError('Could not write migrated state')
            previous = process.ReadMemory(location, pointer_size, error)
            if error.Fail(): raise RuntimeError('Could not read a state handle')
            edits.append((location, previous))
            if process.WriteMemory(location, struct.pack('<Q', allocated), error) != pointer_size or error.Fail(): raise RuntimeError('Could not update a state handle')
        previous = process.ReadMemory(start, len(patch), error)
        if error.Fail(): raise RuntimeError('Could not back up the entry point')
        edits.append((start, previous))
        if process.WriteMemory(start, patch, error) != len(patch) or error.Fail(): raise RuntimeError('The OS refused the code patch')
        # Keep the loaded image and old allocations alive: existing function pointers/data may refer to them.
        process.Detach()
        attached = False
        result.AppendMessage('Patched %s at 0x%x -> 0x%x; migrated %d state handles' % (symbol,start,address,len(migrations)))
    except Exception as exc:
        rollback_failed = False
        if attached and process:
            for address, previous in reversed(edits):
                err=lldb.SBError()
                if process.WriteMemory(address,previous,err)!=len(previous) or err.Fail(): rollback_failed=True
            if not rollback_failed:
                process.Detach()
                attached=False
        result.SetError(str(exc) + ('; rollback failed: target remains stopped for inspection' if rollback_failed else ''))


def __lldb_init_module(debugger, internal_dict):
    debugger.HandleCommand('command script add -f ' + __name__ + '.run ryte-hot-swap')
