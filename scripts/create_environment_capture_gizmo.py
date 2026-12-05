#!/usr/bin/env python3
"""Generate the panoramic capture gizmo using the untextured BG2 gizmo format."""

from pathlib import Path

from create_sun_light_gizmo import Mesh, write_meshes


def main():
    mesh = Mesh("EnvironmentCapture")

    # Open great circles keep the center of the probe visible from every axis.
    mesh.ring(0.57, 0.045, segments=32, sides=6)
    meridian = Mesh("Meridian")
    meridian.ring(0.57, 0.045, segments=32, sides=6)
    for i in range(0, len(meridian.positions), 9):
        vertices = [meridian.positions[j:j + 3] for j in range(i, i + 9, 3)]
        mesh.triangle(*[(x, -z, y) for x, y, z in vertices])

    # Two opposed lens barrels and four cropped viewfinder corners.
    for sign in (-1, 1):
        mesh.tube((0, 0, sign * 0.48), (0, 0, sign * 0.74), 0.14, 0.23, segments=16)
    for x in (-1, 1):
        for y in (-1, 1):
            corner = (x * 0.86, y * 0.86, 0)
            mesh.tube(corner, (x * 0.51, y * 0.86, 0), 0.058, segments=8)
            mesh.tube(corner, (x * 0.86, y * 0.51, 0), 0.058, segments=8)

    destination = Path(__file__).resolve().parents[1] / "assets" / "environment-capture-gizmo.bg2"
    write_meshes(destination, (mesh,))


if __name__ == "__main__":
    main()
