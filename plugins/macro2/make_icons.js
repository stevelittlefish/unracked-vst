#!/usr/bin/env node
// Turn the Macro 2 model icons in docs/mockups/macro2_icons.html (the
// design page, the source of truth) into NanoVG path data:
// plugins/macro2/macro2_icons.h.
//
//   node plugins/macro2/make_icons.js
//
// A dev tool, not part of the build: run it after changing the page and
// commit the header. Paths are on the page's 24-unit grid (disc of
// radius 10 at 12,12); every SVG command becomes a move, line, cubic
// Bezier or close.

"use strict";
const fs = require("fs");
const path = require("path");
const vm = require("vm");

const root = path.resolve(__dirname, "../..");
const page = path.join(root, "docs/mockups/macro2_icons.html");
const out = path.join(__dirname, "macro2_icons.h");

// --- Run the page's script with a stub DOM, keep its icon table. ---------

const html = fs.readFileSync(page, "utf8");
const script = html.split("<script>")[1].split("</script>")[0];
const el = () => ({ style: { setProperty() {} }, addEventListener() {}, innerHTML: "", value: "2", textContent: "" });
const ctx = { document: { getElementById: el }, localStorage: { getItem() { return null; }, setItem() {} }, Math };
vm.createContext(ctx);
vm.runInContext(script + "\n;globalThis.__icons = { P, currentPath };", ctx);
const { P, currentPath } = ctx.__icons;

// --- SVG path data to absolute moves, lines, cubics and closes. ----------

function tokenize(d) {
  const re = /([MmLlHhVvCcSsQqTtAaZz])|(-?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)/g;
  const t = [];
  let m;
  while ((m = re.exec(d))) t.push(m[1] ? m[1] : parseFloat(m[2]));
  return t;
}

// One SVG arc as cubics (SVG spec F.6 endpoint to centre conversion).
function arcToCubics(x1, y1, rx, ry, phiDeg, fa, fs, x2, y2) {
  if (x1 === x2 && y1 === y2) return [];
  if (rx === 0 || ry === 0) return [["L", x2, y2]];
  rx = Math.abs(rx); ry = Math.abs(ry);
  const phi = phiDeg * Math.PI / 180, cp = Math.cos(phi), sp = Math.sin(phi);
  const dx = (x1 - x2) / 2, dy = (y1 - y2) / 2;
  const x1p = cp * dx + sp * dy, y1p = -sp * dx + cp * dy;
  const lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
  if (lam > 1) { rx *= Math.sqrt(lam); ry *= Math.sqrt(lam); }
  let num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p;
  num = Math.max(0, num);
  let coef = Math.sqrt(num / (rx * rx * y1p * y1p + ry * ry * x1p * x1p));
  if (fa === fs) coef = -coef;
  const cxp = coef * rx * y1p / ry, cyp = -coef * ry * x1p / rx;
  const cx = cp * cxp - sp * cyp + (x1 + x2) / 2, cy = sp * cxp + cp * cyp + (y1 + y2) / 2;
  const ang = (ux, uy, vx, vy) => Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
  const th1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry);
  let dth = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
  if (!fs && dth > 0) dth -= 2 * Math.PI;
  if (fs && dth < 0) dth += 2 * Math.PI;
  const n = Math.ceil(Math.abs(dth) / (Math.PI / 2) - 1e-9);
  const seg = dth / n, k = 4 / 3 * Math.tan(seg / 4);
  const pt = (a) => [cx + rx * Math.cos(a) * cp - ry * Math.sin(a) * sp, cy + rx * Math.cos(a) * sp + ry * Math.sin(a) * cp];
  const der = (a) => [-rx * Math.sin(a) * cp - ry * Math.cos(a) * sp, -rx * Math.sin(a) * sp + ry * Math.cos(a) * cp];
  const res = [];
  for (let i = 0; i < n; i++) {
    const a0 = th1 + i * seg, a1 = a0 + seg;
    const p0 = pt(a0), p1 = pt(a1), d0 = der(a0), d1 = der(a1);
    res.push(["C", p0[0] + k * d0[0], p0[1] + k * d0[1], p1[0] - k * d1[0], p1[1] - k * d1[1], p1[0], p1[1]]);
  }
  // Land exactly on the endpoint.
  const last = res[res.length - 1];
  last[5] = x2; last[6] = y2;
  return res;
}

function parse(d) {
  const t = tokenize(d), ops = [];
  let i = 0, cmd = null, x = 0, y = 0, sx = 0, sy = 0, lc = null, lq = null;
  const num = () => t[i++];
  while (i < t.length) {
    if (typeof t[i] === "string") cmd = t[i++];
    const rel = cmd === cmd.toLowerCase() && cmd !== "z" && cmd !== "Z";
    const ox = rel ? x : 0, oy = rel ? y : 0;
    const C = cmd.toUpperCase();
    let nlc = null, nlq = null;
    switch (C) {
      case "M":
        x = ox + num(); y = oy + num(); sx = x; sy = y;
        ops.push(["M", x, y]);
        cmd = rel ? "l" : "L";      // following pairs are lines
        break;
      case "L": x = ox + num(); y = oy + num(); ops.push(["L", x, y]); break;
      case "H": x = (rel ? x : 0) + num(); ops.push(["L", x, y]); break;
      case "V": y = (rel ? y : 0) + num(); ops.push(["L", x, y]); break;
      case "C": {
        const c1x = ox + num(), c1y = oy + num(), c2x = ox + num(), c2y = oy + num();
        x = ox + num(); y = oy + num();
        ops.push(["C", c1x, c1y, c2x, c2y, x, y]); nlc = [c2x, c2y];
        break;
      }
      case "S": {
        const c1x = lc ? 2 * x - lc[0] : x, c1y = lc ? 2 * y - lc[1] : y;
        const c2x = ox + num(), c2y = oy + num();
        x = ox + num(); y = oy + num();
        ops.push(["C", c1x, c1y, c2x, c2y, x, y]); nlc = [c2x, c2y];
        break;
      }
      case "Q": case "T": {
        let qx, qy;
        if (C === "Q") { qx = ox + num(); qy = oy + num(); }
        else { qx = lq ? 2 * x - lq[0] : x; qy = lq ? 2 * y - lq[1] : y; }
        const ex = ox + num(), ey = oy + num();
        ops.push(["C", x + 2 / 3 * (qx - x), y + 2 / 3 * (qy - y), ex + 2 / 3 * (qx - ex), ey + 2 / 3 * (qy - ey), ex, ey]);
        x = ex; y = ey; nlq = [qx, qy];
        break;
      }
      case "A": {
        const rx = num(), ry = num(), rot = num(), fa = num(), fs = num();
        const ex = ox + num(), ey = oy + num();
        for (const c of arcToCubics(x, y, rx, ry, rot, fa, fs, ex, ey)) ops.push(c);
        x = ex; y = ey;
        break;
      }
      case "Z": ops.push(["Z"]); x = sx; y = sy; break;
      default: throw new Error("unsupported path command " + cmd);
    }
    lc = nlc; lq = nlq;
  }
  return ops;
}

// --- Layers per model, in the page's drawing order. ---------------------

const PAINT = { soft: "M2_ICON_SOFT", faint: "M2_ICON_FAINT", stroke: "M2_ICON_STROKE", fill: "M2_ICON_FILL" };
const layers = [];
for (let m = 8; m < 24; m++) {
  const p = P[m];
  if (!p) throw new Error("no icon for model " + m);
  if (p.keep) { layers.push({ m, paint: "stroke", w: 0.98, d: currentPath(m) }); continue; }
  const w = p.w || 1.0;
  for (const d of p.soft || []) layers.push({ m, paint: "soft", w: 0, d });
  if (p.faint) layers.push({ m, paint: "faint", w, d: p.faint });
  layers.push({ m, paint: "stroke", w, d: p.d });
  for (const d of p.fills || []) layers.push({ m, paint: "fill", w: 0, d });
}

// --- Emit. ---------------------------------------------------------------

const f = (v) => {
  let s = (Math.round(v * 1000) / 1000).toFixed(3).replace(/\.?0+$/, "");
  if (s === "-0") s = "0";
  return s + (s.includes(".") ? "f" : ".0f");
};
const OPC = { M: "M2_OP_MOVE", L: "M2_OP_LINE", C: "M2_OP_BEZIER", Z: "M2_OP_CLOSE" };
const data = [], entries = [];
let nfloats = 0;
for (const L of layers) {
  const start = nfloats;
  data.push(`    // model ${L.m}, ${L.paint}`);
  for (const o of parse(L.d)) {
    data.push("    " + [OPC[o[0]], ...o.slice(1).map(f)].join(", ") + ",");
    nfloats += o.length;
  }
  entries.push(`    { ${L.m}, ${PAINT[L.paint]}, ${f(L.w)}, ${start}, ${nfloats} },`);
}

const hdr = `// Macro 2's printed model icons, as NanoVG path data.
// GENERATED by plugins/macro2/make_icons.js from
// docs/mockups/macro2_icons.html: edit the page, rerun the script.
//
// Coordinates are on a 24-unit grid, the disc of radius 10 at (12, 12).
// m2_icon_ops is a stream of opcodes, each followed by its points:
// MOVE x y, LINE x y, BEZIER c1x c1y c2x c2y x y, CLOSE.

#pragma once

enum m2_icon_op { M2_OP_MOVE, M2_OP_LINE, M2_OP_BEZIER, M2_OP_CLOSE };

enum m2_icon_paint {
    M2_ICON_STROKE,     // white line, at the layer's width
    M2_ICON_FAINT,      // white line at half opacity
    M2_ICON_FILL,       // solid white
    M2_ICON_SOFT,       // white at 40% opacity
};

struct m2_icon_layer {
    int model;
    m2_icon_paint paint;
    float width;        // stroke width in grid units
    int start, end;     // range in m2_icon_ops
};

static const float m2_icon_ops[] = {
${data.join("\n")}
};

static const m2_icon_layer m2_icon_layers[] = {
${entries.join("\n")}
};

static const int M2_ICON_LAYER_COUNT = (int)(sizeof(m2_icon_layers) / sizeof(m2_icon_layers[0]));
`;
fs.writeFileSync(out, hdr);
console.log(`wrote ${path.relative(root, out)}: ${layers.length} layers, ${nfloats} floats`);
