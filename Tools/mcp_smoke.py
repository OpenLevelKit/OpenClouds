"""Exercise native UE 5.9 MCP on a new disposable CloudLab editor process."""
import atexit
import json
import socket
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

VERSION = json.loads(Path("Plugins/OpenClouds/OpenClouds.uplugin").read_text())["VersionName"]

if len(sys.argv) != 3 or Path(sys.argv[2]).resolve() != Path("CloudLab.uproject").resolve():
    raise SystemExit("Use Tools/test_mcp.ps1")
editor, project = sys.argv[1:]
with socket.socket() as sock:
    sock.bind(("127.0.0.1", 0))
    port = sock.getsockname()[1]

log = Path("build/mcp.log")
log.parent.mkdir(exist_ok=True)
with log.open("wb") as output:
    process = subprocess.Popen(
        [editor, project, "-NoP4", "-unattended", "-NoCrashDialog", "-RenderOffscreen", "-nosound",
         "-NoLiveCoding", "-ModelContextProtocolStartServer", "-stdout", "-FullStdOutLogOutput",
         f"-ModelContextProtocolPort={port}"],
        stdout=output, stderr=subprocess.STDOUT,
    )

@atexit.register
def cleanup():
    if process.poll() is None:
        process.terminate()
        process.wait(timeout=15)

deadline = time.monotonic() + 240
while time.monotonic() < deadline and process.poll() is None:
    trace = log.read_text(errors="replace")
    if f"Starting MCP server on port {port}" in trace and "Completed OnFilesLoaded.Broadcast" in trace:
        break
    time.sleep(0.2)
else:
    raise RuntimeError("Editor startup failed, see build/mcp.log")

endpoint = f"http://127.0.0.1:{port}/mcp"
headers = {"Content-Type":"application/json", "Accept":"application/json, text/event-stream"}
sequence = 0
def request(method,params):
    global sequence
    sequence += 1
    body = dict(jsonrpc="2.0",method=method,params=params)
    if not method.startswith("notifications/"):
        body["id"]=sequence
    req = urllib.request.Request(endpoint,json.dumps(body).encode(),headers)
    local = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    with local.open(req,timeout=90) as reply:
        if reply.headers.get("Mcp-Session-Id"):
            headers["Mcp-Session-Id"]=reply.headers["Mcp-Session-Id"]
        if "id" not in body: return
        raw = reply.read().decode()
        if raw.startswith("event:") or raw.startswith("data:"):
            raw = next(line[5:] for line in raw.splitlines() if line.startswith("data:"))
        data = json.loads(raw)
        if "error" in data: raise RuntimeError(data["error"])
        return data["result"]

init = request("initialize",dict(protocolVersion="2025-06-18",capabilities={},clientInfo=dict(name="CloudLab",version=VERSION)))
headers["MCP-Protocol-Version"]=init["protocolVersion"]
request("notifications/initialized",{})

# Only edit a session tied to the disposable child. Keep the same session for
# the entire run, including shutdown, regardless of how long the calls take.
session = headers["Mcp-Session-Id"]
for _ in range(50):
    if process.poll() is not None:
        raise RuntimeError("Disposable editor exited during MCP startup")
    if f"Session initialized: {session}" in log.read_text(errors="replace"):
        break
    time.sleep(.1)
else:
    raise RuntimeError("Cannot confirm the MCP session in the disposable editor log")

def call(name, **kwargs):
    if process.poll() is not None or headers.get("Mcp-Session-Id")!=session:
        raise RuntimeError("Lost the disposable editor session")
    for _ in range(25):
        reply = request("tools/call",dict(name=name,arguments=kwargs))
        # The server explicitly declined the call before executing it.
        if not (reply.get("isError") and "running a slow task" in str(reply) and
                "This call made no changes" in str(reply)):
            return reply
        time.sleep(.2)
    raise RuntimeError("Editor still busy")

def invoke(name, *, editor_app=False, **kwargs):
    toolset = "EditorToolset.EditorAppToolset" if editor_app else "OpenCloudsEditor.OpenCloudsToolset"
    reply = call("call_tool", toolset_name=toolset, tool_name=name, arguments=kwargs)
    if reply.get("isError"):
        raise RuntimeError(reply)
    return reply.get("structuredContent", {}).get("returnValue")


def check(value, label):
    if not value:
        raise RuntimeError(f"Failed {label}. Inspect the local disposable session.")


origin = dict(x=0, y=0, z=0)
storm = dict(preset="StormFront", stormSeconds=1800, cellRadiusKm=4.6, windMetresPerSecond=8)
before = invoke("ListClouds")
check(not before, "empty test map")
peak = invoke("PlanClouds", forecast=storm, seconds=990, offset=origin)
check(peak["weather"]["rainMmPerHour"] == 36, "peak rain")
check(invoke("PlanClouds", forecast=storm, seconds=200, offset=origin)["weather"]["rainMmPerHour"] == 0,
      "dry growth")
check(invoke("PlanClouds", forecast=storm, seconds=-1, offset=origin).get("error"), "negative seek")
marine = dict(preset="MarineLayer", liquid=dict(effectiveRadiusMicrons=9.2))
path = invoke("PlanCloudPath", forecast=marine, startCm=origin, endCm=dict(x=0,y=0,z=80000))
check(path["bValid"] and abs(path["opticalDepth"]-13.94021739)<1e-6, "measured marine layer")
fog = dict(preset="CoastalFog")
point = invoke("PlanClouds", forecast=fog, seconds=0, offset=dict(x=0,y=0,z=200))
distance = point["weather"]["liquidOpticalRangeMetres"]
check(336 < distance < 337, "fog optical range")
flux = point["weather"]
check(abs(sum(flux[k] for k in ("columnDirect", "columnDiffuse", "columnReflected"))-1)<1.e-6,
      "whole-column solar budget")
path = invoke("PlanCloudPath", forecast=fog, startCm=origin, endCm=dict(x=distance*100,y=0,z=0))
check(abs(path["directTransmission"]-0.05)<1e-6 and path["bSurfaceFog"], "MOR threshold")
track = dict(preset="CoastalFog", liquid=dict(fogRangesMetres=[100,200], fogSampleSeconds=60))
for t, metres in ((0,100),(60,200),(100,200),(30,400/3)):
    path = invoke("PlanCloudPath", forecast=track, seconds=t, startCm=origin, endCm=dict(x=metres*100,y=0,z=0))
    check(path["bValid"] and abs(path["directTransmission"]-0.05)<1e-6, "timed optical range")
bank = dict(preset="CoastalFog", headingDegrees=0, windMetresPerSecond=8,
            liquid=dict(fogBankRadiusMetres=120, fogBankCentreMetres=dict(x=-120,y=0), fogWindFraction=0.5))
def through(t):
    return invoke("PlanCloudPath", forecast=bank, startCm=origin, endCm=dict(x=0,y=0,z=12000),
                  seconds=t)["opticalDepth"]
check(through(0)==0 and abs(through(30)-0.64125)<1.e-6 and through(60)==0, "moving fog path")
# Match the airstrip HUD at +20:50. The eye is clear and the far beam is almost gone.
runway = dict(preset="CoastalFog", headingDegrees=0, windMetresPerSecond=8,
              liquid=dict(fogBankRadiusMetres=260, fogBankCentreMetres=dict(x=-880,y=0),
                          fogGramsPerCubicMetre=.095, fogWindFraction=.075))
eye = dict(x=-43000,y=0,z=2200)
local = invoke("PlanClouds", forecast=runway, seconds=1250, offset=eye)["weather"]
check(local["liquidExtinctionPerMetre"] == 0, "airstrip observer outside bank")
for metres, fraction in ((100,.9238558), (200,.3427428), (400,.0060710)):
    target = dict(eye, x=eye["x"]+100*metres)
    beam = invoke("PlanCloudPath", forecast=runway, seconds=1250, startCm=eye, endCm=target)
    check(beam["bValid"] and abs(beam["directTransmission"]-fraction) < 1.e-6, "airstrip beams")
# A broken deck has sun and shade at one time and carries them with the wind.
broken = dict(preset="Stratocumulus", headingDegrees=0, windMetresPerSecond=8, startHour=15.5, broken=dict(bEnabled=True))
def beam(x, t=0):
    w = invoke("PlanClouds", forecast=broken, seconds=t, offset=dict(x=x,y=0,z=0))["weather"]
    check(w["bBrokenDeck"] and 0 <= w["cloudSunTransmission"] <= 1, "broken deck sample")
    return w["cloudSunTransmission"]
row = [beam(x*30000) for x in range(40)]
check(max(row) > .95 and min(row) < .05, "gaps and shade")
check(all(abs(beam(x*30000+48000, 60)-row[x]) < 1.e-6 for x in (0, 7, 19)), "light moves with the wind")
clear = invoke("PlanClouds", forecast=dict(preset="Stratocumulus", startHour=15.5), seconds=0, offset=origin)["weather"]
check(not clear["bBrokenDeck"] and clear["cloudSunTransmission"] == 1, "no broken deck by default")
invalid = dict(preset="MarineLayer", liquid=dict(effectiveRadiusMicrons=0))
bad = call("call_tool", toolset_name="OpenCloudsEditor.OpenCloudsToolset", tool_name="PlanCloudPath",
           arguments=dict(forecast=invalid, startCm=origin, endCm=origin))
check(bad.get("isError") and "EffectiveRadiusMicrons" in str(bad), "schema rejects bad radius")
overfull = dict(preset="MarineLayer", liquid=dict(depthMetres=60, pathGramsPerSquareMetre=340))
check(not invoke("PlanCloudPath", forecast=overfull, startCm=origin, endCm=origin)["bValid"], "too much water")
check(invoke("ListClouds") == before, "planning does not create a sky")
preview = invoke("PreviewClouds", forecast=storm, seconds=990)
check(preview["id"] and preview["bPreview"], "transient sky created")
key = preview["id"]
check(preview["bVolume"] and not preview["bEarthLighting"], "default lighting")
check(invoke("SetCloudLighting", id=key+"-missing", enabled=True).get("error"), "unknown sky")
sun = invoke("SetCloudLighting", id=key, enabled=True)
check(sun["bEarthLighting"] and sun["seconds"] == 990 and sun["weather"] == preview["weather"],
      "native lighting preserves forecast")
check(invoke("ListClouds")[0]["bEarthLighting"], "read active lighting")
check(not invoke("SetCloudLighting", id=key, enabled=False)["bEarthLighting"], "restore lighting")
shelter = invoke("SampleClouds", id=key, seconds=990, position=origin, exposure=0)
check(shelter["weather"]["rainMmPerHour"] == 0, "sheltered point")
outside = invoke("SampleClouds", id=key, seconds=990, position=dict(x=0,y=700000,z=0))
check(outside["weather"]["rainMmPerHour"] == 0, "outside cell")
check(invoke("ApplyClouds", id=key, forecast=storm, seconds=-1).get("error"), "refuse invalid update")
check(invoke("ListClouds")[0]["seconds"] == 990, "previous clock preserved")
next_sky = invoke("ApplyClouds", id=key, forecast=dict(preset="Nimbostratus"), seconds=85)
check(next_sky["weather"]["rainMmPerHour"] == 7 and next_sky["seconds"] == 85, "replace forecast")
check(not invoke("DiscardClouds", id=key+"-missing"), "wrong ID")
check(invoke("DiscardClouds", id=key), "remove only tool preview")
check(invoke("ListClouds") == before, "scene restored")
invoke("ExitEditor", editor_app=True, bDiscardUnsavedChanges=True)
if process.wait(timeout=90):
    raise RuntimeError("Editor exited with errors, see build/mcp.log")
print("Verified eight native Unreal MCP tools, lighting, weather samples, validation and preview cleanup.")
