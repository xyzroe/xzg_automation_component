"""Architecture diagram, drawn with open-diagram (https://github.com/lukendeasy/open-diagram).
Regenerate: pip install open-diagram (Python >= 3.10); python3 docs/diagrams/architecture.py
Writes architecture.svg next to this script (no browser needed)."""
import os
from open_diagram import Diagram, Panel, Tiles, Theme

# Phone-friendly: narrow vertical layout, large text, opaque white background.
T = Theme(title=24, subtitle=16, panel_title=19, panel_sub=15, tile=17, tile_sub=15, body=15, small=15, legend=15, min_text=14)
def P(title, items, sub=None):
    return Panel(title, Tiles(items, cols=1), sub=sub)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "architecture")

d = Diagram("xzg_automation_component", subtitle="A JSON rule file, compiled into one heap block", theme=T, legend=False, routing="orthogonal")
(app,), (trig,), (cond,), (do, els), (port,) = d.rows([
    [P("Your application", ["Feeds events in"])],
    [P("Trigger", ["Starts a rule"])],
    [P("Conditions", ["Choose do or else"])],
    [P("do", ["Actions in order", "wait steps"]), P("else", ["Actions in order", "wait steps"])],
    [P("Platform", ["Function table au_port_t"], sub="supplied by the application")],
], col_gap=36, gap=52)
d.link(app, trig, label="event"); d.link(trig, cond)
d.link(cond, do); d.link(cond, els)
d.link(do, port); d.link(els, port)
d.save(OUT, png=False)
