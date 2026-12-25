"""Generate the radial capacitor with formed leads for the 5.08 mm hybrid footprint."""

from pathlib import Path

import cadquery as cq

model = cq.Assembly(name="Radial_D5_P5_08")
metal = cq.Color(0.76, 0.79, 0.82)
sleeve = cq.Color(0.035, 0.16, 0.46)
stripe = cq.Color(0.86, 0.89, 0.94)


# Pad 1 is at negative X. The stripe marks the negative lead on pad 2.
def wrap(angle, start):
    return (
        cq.Workplane("XZ")
        .moveTo(2.05, 2)
        .lineTo(2.4, 2)
        .radiusArc((2.5, 2.1), -0.1)
        .lineTo(2.5, 2.5)
        .threePointArc((2.34, 2.78), (2.5, 3.06))
        .lineTo(2.5, 8.34)
        .radiusArc((2.34, 8.50), -0.16)
        .lineTo(2.05, 8.50)
        .close()
        .revolve(angle, (0, 0), (0, 1))
        .rotate((0, 0, 0), (0, 0, 1), start)
    )


model.add(wrap(308, 26), name="Sleeve", color=sleeve)
model.add(wrap(52, -26), name="Polarity", color=stripe)
core = cq.Workplane("XY", origin=(0, 0, 2)).circle(2.05).extrude(6.44)
for angle in (45, -45):
    groove = cq.Workplane("XY", origin=(0, 0, 8.42)).box(3.25, 0.08, 0.1)
    core = core.cut(groove.rotate((0, 0, 0), (0, 0, 1), angle))
model.add(core, name="Can", color=metal)

# The leads leave the seal on 2.50 mm centers and enter the board on 5.08 mm centers.
path = (
    cq.Workplane("XZ")
    .moveTo(2.54, -2.1)
    .lineTo(2.54, 0.4)
    .radiusArc((2.16, 0.78), -0.38)
    .lineTo(1.63, 0.78)
    .radiusArc((1.25, 1.16), 0.38)
    .lineTo(1.25, 2.0)
)
lead = cq.Workplane("XY", origin=(2.54, 0, -2.1)).circle(0.225).sweep(path)
model.add(lead, name="Negative", color=metal)
model.add(lead.mirror("YZ"), name="Positive", color=metal)
for i in range(3):
    mark = cq.Workplane("XY", origin=(2.495, 0, 4 + i * 1.7)).box(0.04, 0.15, 0.78)
    model.add(mark, name=f"Minus{i}", color=sleeve)

out = Path(__file__).resolve().parent / "SND2LPT.3dshapes"
out.mkdir(exist_ok=True)
path = out / "CP_Radial_D5.0mm_P5.08mm.step"
model.export(str(path), mode="fused")
part = cq.importers.importStep(str(path)).val()
if not part.isValid() or len(part.Solids()) != 1:
    raise ValueError("Invalid capacitor STEP model")
