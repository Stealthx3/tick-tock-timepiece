// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A line round the clock's own outline, whatever its face: the disc, or the
// wide digital face's capsule, lying or standing. It starts at the middle of
// the top and goes clockwise; `progress` is how far, by length, so it runs at
// one speed over the straight sides and the round ends.

import QtQuick
import QtQuick.Shapes

Shape {
    id: ring
    /// The clock as drawn now, in the parent's coordinates.
    property rect outline
    /// How far outside it the line's middle runs.
    property real gap: 3
    property real progress: 1
    property real lineWidth: 3
    property color color: "white"

    readonly property real radius: Math.min(outline.width, outline.height) / 2 + gap
    /// Half the straight sides' lengths, across and down; 0 for a disc.
    readonly property real hx: Math.max(0, outline.width - outline.height) / 2
    readonly property real hy: Math.max(0, outline.height - outline.width) / 2
    readonly property real length: 2 * Math.PI * radius + 4 * (hx + hy)

    x: outline.x + outline.width / 2 - width / 2
    y: outline.y + outline.height / 2 - height / 2
    width: 2 * (radius + hx) + lineWidth + 1
    height: 2 * (radius + hy) + lineWidth + 1
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        id: path
        readonly property real cx: ring.width / 2
        readonly property real cy: ring.height / 2
        readonly property real l: cx - ring.hx - ring.radius
        readonly property real r: cx + ring.hx + ring.radius
        readonly property real t: cy - ring.hy - ring.radius
        readonly property real b: cy + ring.hy + ring.radius
        strokeColor: ring.color
        strokeWidth: ring.lineWidth
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        strokeStyle: ring.progress < 1 ? ShapePath.DashLine : ShapePath.SolidLine
        // In line widths. One dash, then a gap longer than what is left.
        dashPattern: [Math.max(0.01, ring.length * ring.progress / ring.lineWidth), 2 * ring.length / ring.lineWidth]
        startX: path.cx; startY: path.t
        PathLine { x: path.cx + ring.hx; y: path.t }
        PathArc { x: path.r; y: path.cy - ring.hy; radiusX: ring.radius; radiusY: ring.radius }
        PathLine { x: path.r; y: path.cy + ring.hy }
        PathArc { x: path.cx + ring.hx; y: path.b; radiusX: ring.radius; radiusY: ring.radius }
        PathLine { x: path.cx - ring.hx; y: path.b }
        PathArc { x: path.l; y: path.cy + ring.hy; radiusX: ring.radius; radiusY: ring.radius }
        PathLine { x: path.l; y: path.cy - ring.hy }
        PathArc { x: path.cx - ring.hx; y: path.t; radiusX: ring.radius; radiusY: ring.radius }
        PathLine { x: path.cx; y: path.t }
    }
}
