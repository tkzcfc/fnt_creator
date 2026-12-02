#!/usr/bin/env python3
"""检查 fnt 图集中每个字的效果有没有被截断，以及有没有画到格子外面。

  edge     每个字的格子最外一圈像素的 alpha 必须全部 <= --max-alpha（默认 0）。
           不满足说明描边/阴影/发光超出了格子，在 Cocos 里会被截断。
  outside  所有格子以外的像素 alpha 必须全部 <= --max-alpha。
           不满足说明有内容画到了格子之间的间隔或图集留白里（例如发光渗到相邻的格子）。

宽或高为 0 的格子（如空格）跳过 edge 检查。要求背景透明；没有可检查字格的结果不能通过。

用法：
  check_glyph_edges.py a.fnt [b.fnt ...] [--max-alpha 0] [--verbose]
全部通过时返回 0，否则返回 1。
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cocos_layout_sim import parse_fnt, read_png  # noqa: E402


def edge_pixels(c):
    """格子最外一圈像素的坐标，按边分组"""
    x0, y0, x1, y1 = c['x'], c['y'], c['x'] + c['width'] - 1, c['y'] + c['height'] - 1
    yield 'top', [(x, y0) for x in range(x0, x1 + 1)]
    yield 'bottom', [(x, y1) for x in range(x0, x1 + 1)]
    yield 'left', [(x0, y) for y in range(y0, y1 + 1)]
    yield 'right', [(x1, y) for y in range(y0, y1 + 1)]


def check_fnt(path, max_alpha, verbose):
    _, _, pages, chars = parse_fnt(path)
    images = [read_png(os.path.join(os.path.dirname(path), p)) for p in pages]
    alpha = lambda rows, x, y: rows[y][x * 4 + 3]

    edge_fail = []
    covered = [[bytearray(w) for _ in range(h)] for w, h, _ in images]
    for cid, c in chars.items():
        w, h, rows = images[c['page']]
        if c['x'] < 0 or c['y'] < 0 or c['x'] + c['width'] > w or c['y'] + c['height'] > h:
            edge_fail.append((cid, 'cell is outside the atlas', 0))
            continue
        for y in range(c['y'], c['y'] + c['height']):
            covered[c['page']][y][c['x']:c['x'] + c['width']] = b'\x01' * c['width']
        if c['width'] == 0 or c['height'] == 0:
            continue
        sides, worst = [], 0
        for side, pts in edge_pixels(c):
            values = [alpha(rows, x, y) for x, y in pts]
            bad = [v for v in values if v > max_alpha]
            if bad:
                sides.append(f'{side}:{len(bad)}px')
                worst = max(worst, max(bad))
        if sides:
            edge_fail.append((cid, ' '.join(sides), worst))

    outside_count, outside_max = 0, 0
    for page, (w, h, rows) in enumerate(images):
        for y in range(h):
            row, cov = rows[y], covered[page][y]
            for x in range(w):
                if not cov[x]:
                    a = row[x * 4 + 3]
                    if a > max_alpha:
                        outside_count += 1
                        outside_max = max(outside_max, a)

    checked = sum(1 for c in chars.values() if c['width'] > 0 and c['height'] > 0)
    ok = checked > 0 and not edge_fail and outside_count == 0
    print(f'{path}: {"OK" if ok else "FAIL"}  edge: {len(edge_fail)}/{checked} chars fail  '
          f'outside: {outside_count}px (max alpha {outside_max})')
    for cid, desc, worst in edge_fail[:None if verbose else 10]:
        print(f'  char {cid} {chr(cid)!r}: {desc} (max alpha {worst})')
    if not verbose and len(edge_fail) > 10:
        print(f'  ... {len(edge_fail) - 10} more, use --verbose to list all')
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('fnt', nargs='+')
    ap.add_argument('--max-alpha', type=int, default=0, help='允许的最大 alpha（默认 0）')
    ap.add_argument('--verbose', action='store_true', help='列出所有失败的字')
    args = ap.parse_args()
    results = [check_fnt(p, args.max_alpha, args.verbose) for p in args.fnt]
    return 0 if all(results) else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, KeyError, IndexError, OSError) as e:
        print(f'FAIL: {e}', file=sys.stderr)
        sys.exit(1)
