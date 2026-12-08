#!/usr/bin/env python3
"""Rasterize pinned Apache-2.0 Material SVGs, offline, into native coverage masks."""
from pathlib import Path
from io import BytesIO
import cairosvg
from PIL import Image

root = Path(__file__).resolve().parents[1]
names = "cloud device-gamepad-2 search settings user logout switch-horizontal language wifi info-circle lock palette download check x chevron-right arrow-left play".split()
size = 48
ss = 4
rows = []
for name in names:
    source = root / "third_party/material-icons" / (name + ".svg")
    png = cairosvg.svg2png(bytestring=source.read_bytes(), output_width=size*ss, output_height=size*ss)
    alpha = Image.open(BytesIO(png)).convert("RGBA").getchannel("A").resize((size,size), Image.Resampling.LANCZOS)
    values = [(p*15+127)//255 for p in alpha.getdata()]
    assert 80 < sum(v>0 for v in values) < size*size*0.9, name
    rows.append("/* "+name+" */\n"+"\n".join('"'+''.join(format(v,'x') for v in values[i:i+size])+'"' for i in range(0,len(values),size)))
ids = ", ".join("PV_ICON_"+name.upper().replace("-","_") for name in names)
header = ("/* Generated from Google Material Icons (Apache-2.0); do not edit. */\n"
          "#ifndef PV_MATERIAL_MASKS_H\n#define PV_MATERIAL_MASKS_H\n#define PV_ICON_SIZE 48\n"
          "typedef enum { "+ids+", PV_ICON_COUNT } PvIcon;\n"
          "static const char pv_material_icon_mask[PV_ICON_COUNT][PV_ICON_SIZE*PV_ICON_SIZE+1]={\n"
          +",\n".join(rows)+"\n};\n#endif\n")
(root / "vita-client/src/app/material_masks.h").write_text(header)
