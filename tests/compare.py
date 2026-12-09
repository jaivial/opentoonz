#!/usr/bin/env python3
"""Compare a rendered image with a reference: luminance MAE and edge F1.

usage: compare.py rendered.png reference.png [--tol 2] [--json out.json]
             [--max-mae 15] [--min-f1 0.85]
Both images are composited on white and converted to luminance. Edges are
Canny edges; an edge pixel matches if the other image has an edge within
--tol pixels. Exit code 1 if thresholds are given and not met.
"""
import argparse, json, sys
import cv2
import numpy as np


def load(path, size=None):
    im = cv2.imread(path, cv2.IMREAD_UNCHANGED)
    if im is None:
        sys.exit(f"can't read {path}")
    if im.ndim == 2:
        im = cv2.cvtColor(im, cv2.COLOR_GRAY2BGR)
    if im.shape[2] == 4:
        a = im[:, :, 3:4].astype(np.float32) / 255
        im = (im[:, :, :3] * a + 255 * (1 - a)).astype(np.uint8)
    if size and (im.shape[1], im.shape[0]) != size:
        im = cv2.resize(im, size, interpolation=cv2.INTER_AREA)
    return cv2.cvtColor(im, cv2.COLOR_BGR2GRAY)


def edges(g):
    return cv2.Canny(cv2.GaussianBlur(g, (3, 3), 0), 50, 150) > 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rendered")
    ap.add_argument("reference")
    ap.add_argument("--tol", type=int, default=2)
    ap.add_argument("--json")
    ap.add_argument("--max-mae", type=float)
    ap.add_argument("--min-f1", type=float)
    a = ap.parse_args()
    ref = load(a.reference)
    ren = load(a.rendered, (ref.shape[1], ref.shape[0]))
    mae = float(np.abs(ren.astype(np.float32) - ref.astype(np.float32)).mean())
    er, ef = edges(ren), edges(ref)
    k = np.ones((2 * a.tol + 1, 2 * a.tol + 1), np.uint8)
    near_ref = cv2.dilate(ef.astype(np.uint8), k) > 0
    near_ren = cv2.dilate(er.astype(np.uint8), k) > 0
    prec = float((er & near_ref).sum() / max(er.sum(), 1))
    rec = float((ef & near_ren).sum() / max(ef.sum(), 1))
    f1 = 2 * prec * rec / max(prec + rec, 1e-9)
    res = {"mae": round(mae, 3), "edge_precision": round(prec, 4),
           "edge_recall": round(rec, 4), "edge_f1": round(f1, 4),
           "size": [int(ref.shape[1]), int(ref.shape[0])]}
    print(json.dumps(res))
    if a.json:
        json.dump(res, open(a.json, "w"), indent=1)
    ok = (a.max_mae is None or mae <= a.max_mae) and (a.min_f1 is None or f1 >= a.min_f1)
    sys.exit(0 if ok else 1)


main()
