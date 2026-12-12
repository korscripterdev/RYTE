# The AI's own RYTE through ryte-mcp, the way Claude Code uses it: start a hidden RYTE, press keys,
# type, get pictures back, stop. Usage: agent_screen.py <ryte-mcp> <folder to open>
import base64, json, subprocess, sys

mcp, folder = sys.argv[1], sys.argv[2]
p = subprocess.Popen([mcp, "--root", folder], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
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
p.stdin.close()
p.wait(timeout=20)
print("ok")
