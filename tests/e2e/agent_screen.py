# The AI's own RYTE through ryte-mcp, the way Claude Code uses it: start a hidden RYTE, press keys,
# type, get pictures back, stop. Usage: agent_screen.py <ryte-mcp> <folder to open>
import base64, json, subprocess, sys, os, pathlib, tempfile

mcp, folder = sys.argv[1], sys.argv[2]
p = subprocess.Popen([mcp, "--root", folder], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env={**os.environ, "RYTE_LANGUAGE":"en", "QT_SCALE_FACTOR":"1"})
n = 0

def rpc(method, params):
    global n
    n += 1
    p.stdin.write(json.dumps({"jsonrpc": "2.0", "id": n, "method": method, "params": params}) + "\n")
    p.stdin.flush()
    return json.loads(p.stdout.readline())

def tool(name, args=None):
    r = rpc("tools/call", {"name": name, "arguments": args or {}})["result"]
    text = r["content"][0]["text"]
    images = [base64.b64decode(c["data"]) for c in r["content"] if c["type"] == "image"]
    print(name, "->", text.splitlines()[0])
    return r["isError"], text, images

try:
    rpc("initialize", {"protocolVersion": "2025-06-18"})
    names = {t["name"] for t in rpc("tools/list", {})["result"]["tools"]}
    assert {"app_start", "app_click", "app_type", "app_key", "app_stop"} <= names, names
    error, text, _ = tool("app_click", {"x": 1, "y": 1})
    assert error and "app_start" in text, text  # nothing running yet
    error, text, images = tool("app_start", {"folder": folder})
    assert not error, text
    assert images and images[0][:2] == b"\xff\xd8", "a JPEG picture"
    assert "1280×800" in text, text  # the default size, and coordinates are its pixels
    error, text, images = tool("app_key", {"keys": "Ctrl+Shift+P"})
    assert not error and images, text
    assert "(modal)" not in text
    error, text, images = tool("app_type", {"text": "Settings"})
    assert not error and images, text
    error, text, _ = tool("app_stop")
    assert not error and "closed" in text, text
    # Shader integration: open by suffix, edit via the real UI, save, undo/redo, then
    # destroy the editor. This also catches ODR collisions with the web ShaderPreview.
    with tempfile.TemporaryDirectory(prefix="ryte-shader-e2e-") as temporary:
        root = pathlib.Path(temporary)
        shader = root / "material.ryshader"
        original = {"nodes":[{"id":"color1","type":"color","x":40,"y":60,"rgba":[1,1,1,1]},
                             {"id":"output1","type":"output","x":300,"y":70},
                             {"id":"float1","type":"float","x":40,"y":220,"v":0.5}],
                    "links":[{"from":"color1","to":"output1","toPort":"color"}]}
        shader.write_text(json.dumps(original), encoding="utf-8")
        broken = root / "broken.ryshader"
        broken.write_text("{invalid shader", encoding="utf-8")
        def act(name, arguments=None):
            failed, text, pictures = tool(name, arguments)
            assert not failed, text
            return pictures
        act("app_start", {"folder":str(root), "width":1440, "height":900})
        act("app_open", {"path":str(shader)})
        act("app_click", {"x":344,"y":229})  # float node in the sorted palette
        act("app_command", {"id":"Save"})
        added = json.loads(shader.read_text(encoding="utf-8"))
        assert len(added["nodes"]) == 4, added
        assert len({node["id"] for node in added["nodes"]}) == 4, added
        act("app_key", {"keys":"Ctrl+Z"})
        act("app_command", {"id":"Save"})
        assert json.loads(shader.read_text(encoding="utf-8")) == original
        act("app_key", {"keys":"Ctrl+Shift+Z" if sys.platform=="darwin" else "Ctrl+Y"})
        act("app_command", {"id":"Save"})
        assert len(json.loads(shader.read_text(encoding="utf-8"))["nodes"]) == 4
        act("app_key", {"keys":"Ctrl+Z"})
        act("app_command", {"id":"Save"})
        act("app_drag", {"x":797,"y":288,"x2":760,"y2":340})  # detach the output input
        act("app_command", {"id":"Save"})
        assert json.loads(shader.read_text(encoding="utf-8"))["links"] == []
        act("app_key", {"keys":"Ctrl+Z"})
        act("app_command", {"id":"Save"})
        assert json.loads(shader.read_text(encoding="utf-8")) == original
        act("app_click", {"x":600,"y":425})
        act("app_key", {"keys":"Delete"})
        act("app_command", {"id":"Save"})
        assert len(json.loads(shader.read_text(encoding="utf-8"))["nodes"]) == 2
        act("app_key", {"keys":"Ctrl+Z"})
        act("app_command", {"id":"Save"})
        act("app_open", {"path":str(broken)})
        act("app_command", {"id":"Save"})
        assert broken.read_text(encoding="utf-8") == "{invalid shader"
        act("app_command", {"id":"Close All Editors"})
        assert act("app_screenshot"), "RYTE must survive shader editor destruction"
        act("app_stop")
finally:
    if p.poll() is None:
        try:
            tool("app_stop")
        except (BrokenPipeError, KeyError, ValueError, OSError):
            pass
        p.stdin.close()
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait(timeout=5)
print("ok")
