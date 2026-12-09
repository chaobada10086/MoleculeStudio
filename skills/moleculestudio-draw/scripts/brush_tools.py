"""Brush workspace MCP operations. Desktop and MCP share the same renderer and presets."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

STRING = {"type": "string"}
SETTINGS = {"type": "object", "additionalProperties": False, "properties": {
    key: {"type": "number", "minimum": lo, "maximum": hi} for key, lo, hi in (
        ("size", 1, 256), ("opacity", 0, 1), ("flow", 0, 1), ("hardness", 0, 1),
        ("spacing", .04, 2), ("angle", -180, 180), ("roundness", .08, 1),
        ("angleJitter", 0, 1), ("dynamics", 0, 1), ("scatter", 0, 1), ("transfer", 0, 1), ("texture", 0, 1))}}
SETTINGS["properties"].update(grain={"enum":["paper","canvas","bristle"]}, shape={"enum": ["round", "flat", "square"]},
    color={"type":"string","pattern":"^#[0-9A-Fa-f]{6}$"}, end={"type":"string","pattern":"^#[0-9A-Fa-f]{6}$"},
    gradient={"type":"boolean"}, follow={"type":"boolean"})
POINT = {"type":"array","items":{"type":"number"},"minItems":2,"maxItems":3}
MARK = {"type":"object","required":["points"],"additionalProperties":False,"properties":{
    "mode":{"enum":["stroke","gradient"]},"brush":SETTINGS,"preset":STRING,"seed":{"type":"integer"},
    "points":{"type":"array","items":POINT,"minItems":1,"maxItems":50000,"description":"Pixel coordinates [x,y] or [x,y,pressure 0..1]. For a gradient, the closed selection polygon."},
    "axis":{"type":"array","minItems":4,"maxItems":4,"items":{"type":"number"},"description":"Gradient drag endpoints [x0,y0,x1,y1]."}}}
def entries(tool):
    return [tool("paint_brush","Paint ordered strokes or fill a lasso selection with a directional gradient. Render a new image, or append marks to an editable CDXML or .msbrush source. Output PNG, CDXML or editable .msbrush.",{
        "brush_index":{"type":"integer","minimum":0,"description":"Zero-based painting index in source CDXML."},"source":STRING,"output":STRING,"overwrite":{"type":"boolean"},
        "width":{"type":"integer","minimum":1,"maximum":4096},"height":{"type":"integer","minimum":1,"maximum":4096},
        "background":STRING,"marks":{"type":"array","items":MARK,"maxItems":60000}},["output"]),
        tool("brush_presets","List brush presets shared with the graphics ribbon.",{}),
        tool("save_brush_preset","Save a named brush preset for the desktop and MCP.",{"name":STRING,"brush":SETTINGS},["name","brush"])]

def call(name, args, app):
    engine = Path(app)/"BrushWorkspace.exe"
    def run(*params):
        proc = subprocess.run([str(engine),*map(str,params)],capture_output=True,timeout=300)
        if proc.returncode:
            raise ValueError(proc.stderr.decode("utf8","replace").strip() or "Brush renderer failed")
    with tempfile.TemporaryDirectory() as folder:
        temp=Path(folder)
        if name=="save_brush_preset":
            path=temp/"preset.json"
            path.write_text(json.dumps(args["brush"]),encoding="utf8")
            run("--save-preset",args["name"],path)
            return {"saved":args["name"]}
        preset_file=temp/"presets.json"
        run("--presets",preset_file)
        presets=json.loads(preset_file.read_text(encoding="utf-8-sig"))
        if name=="brush_presets":
            return presets
        dest=Path(args["output"])
        ext=dest.suffix.lower()
        if not dest.is_absolute() or ext not in (".png",".msbrush",".cdxml"):
            raise ValueError("Absolute .png, .msbrush or .cdxml destination required")
        if dest.exists() and not args.get("overwrite"):
            raise FileExistsError(str(dest))
        template=[]
        if "source" in args:
            src=Path(args["source"])
            if not src.is_absolute() or src.suffix.lower() not in (".msbrush",".cdxml"):
                raise ValueError("Expected an absolute CDXML or .msbrush source")
            if src.suffix.lower()==".cdxml":
                index=str(args.get("brush_index",0))
                template=[src,index]
                extracted=temp/"extracted.json"
                run("--extract",src,extracted,index)
                src=extracted
            project=json.loads(src.read_text(encoding="utf-8-sig"))
        else:
            project={"width":900,"height":650,"background":"transparent","marks":[]}
        for key in ("width","height","background"):
            if key in args:
                project[key]=args[key]
        for original in args.get("marks",[]):
            mark=dict(original)
            if "preset" in mark:
                mark["brush"]={**presets[mark.pop("preset")],**mark.get("brush",{})}
            project["marks"].append(mark)
        spec=temp/"project.msbrush"
        spec.write_text(json.dumps(project,separators=(",",":")),encoding="utf8")
        with tempfile.NamedTemporaryFile(dir=dest.parent,suffix=ext,delete=False) as f:
            stage=Path(f.name)
        try:
            if ext==".msbrush":
                run("--render",spec,temp/"validate.png")
                stage.write_bytes(spec.read_bytes())
            else:
                run("--render",spec,stage,*(template if ext==".cdxml" else []))
            if args.get("overwrite"):
                os.replace(stage,dest)
            else:
                os.rename(stage,dest)
        finally:
            stage.unlink(missing_ok=True)
        return {"path":str(dest),"width":project["width"],"height":project["height"],"marks":len(project["marks"])}

