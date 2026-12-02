#!/usr/bin/env python3
"""按 Cocos 的 BMFont 排版规则模拟单行文字，检查生成的 fnt/png 在屏幕上的实际效果。

Cocos 排版规则（Creator 3.8 text-processing.ts:843/868，cocos2d-x CCLabelTextFormatter.cpp:217/113）：
  横向：字的绘制位置 = 光标 + xoffset，光标前进 = xadvance + Label.spacingX
  纵向：字的顶部 = 行顶 + yoffset，换行时光标下移 lineHeight
  假设 Label 字号等于 info size（缩放为 1）。Cocos 不读 info 里的 padding/spacing，只支持 1 个 page。

只统计「可见像素」：alpha > 阈值（默认 200，忽略淡的发光/阴影），可用 --color 进一步只统计接近某个颜色的像素
（例如白色文字加彩色描边时，用 --color FFFFFF 只看字形本体）。

输出每个字：
  pen        光标位置
  ink        可见像素的横向范围（屏幕坐标），以及和前一个字的可见间隔
  rel        可见像素相对光标的横向范围
  top/bottom 可见像素顶部相对行顶、底部相对基线（base）的位置

用法：
  cocos_layout_sim.py a.fnt "文本" [--alpha 200] [--color FFFFFF --tol 60] [--spacing-x 0]
  cocos_layout_sim.py a.fnt "文本" --compare b.fnt [--max-diff 1]
      比较两份 fnt 中每个字的光标与可见位置，差值超过 --max-diff 时返回非 0。
      缺字、可见字形消失、空结果、字符或长度不符以及 base/lineHeight 不同均失败。
"""
import argparse
import os
import re
import struct
import sys
import zlib


def read_png(path):
    with open(path, 'rb') as source:
        data = source.read()
    pos, idat, w, h = 8, b'', 0, 0
    while pos < len(data):
        ln, typ = struct.unpack('>I4s', data[pos:pos + 8])
        chunk = data[pos + 8:pos + 8 + ln]
        if typ == b'IHDR':
            w, h, bd, ct = struct.unpack('>IIBB', chunk[:10])
            assert bd == 8 and ct == 6, f'only 8-bit RGBA png is supported (bit depth={bd}, color type={ct})'
            assert chunk[12] == 0, 'interlaced png is not supported'
        elif typ == b'IDAT':
            idat += chunk
        pos += 12 + ln
    raw = zlib.decompress(idat)
    bpp, stride = 4, w * 4
    rows, prev = [], bytearray(stride)
    i = 0
    for _ in range(h):
        f = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        rows.append(line)
        prev = line
    return w, h, rows


def parse_fnt(path):
    info, common, pages, chars = {}, {}, [], {}
    declared_count = None
    with open(path, encoding='utf-8') as source:
        for line in source:
            tag = line.split(' ', 1)[0]
            kv = dict(re.findall(r'(\w+)=("[^"]*"|\S+)', line))
            if tag == 'info':
                info = kv
            elif tag == 'common':
                common = {k: int(v) for k, v in kv.items()}
            elif tag == 'page':
                if int(kv['id']) != len(pages):
                    raise ValueError('page ids must be contiguous and start at 0')
                pages.append(kv['file'].strip('"'))
            elif tag == 'chars':
                if declared_count is not None:
                    raise ValueError('expected a single global chars count')
                declared_count = int(kv['count'])
            elif tag == 'char':
                cid = int(kv['id'])
                if cid in chars:
                    raise ValueError(f'duplicate char id={cid}')
                chars[cid] = {k: int(kv[k]) for k in ('x', 'y', 'width', 'height', 'xoffset', 'yoffset', 'xadvance', 'page')}
    if not pages or not chars:
        raise ValueError('fnt has no pages or glyphs')
    if common.get('pages') != len(pages) or declared_count != len(chars):
        raise ValueError('declared pages/chars count does not match the actual records')
    for cid, c in chars.items():
        if not 0 <= c['page'] < len(pages):
            raise ValueError(f'char {cid}: invalid page {c["page"]}')
        if min(c[k] for k in ('x', 'y', 'width', 'height')) < 0:
            raise ValueError(f'char {cid}: negative atlas rectangle')
    if len(pages) > 1:
        print(f'warning: {len(pages)} pages, Cocos only supports a single page', file=sys.stderr)
    return info, common, pages, chars


def visible(px, args):
    if px[3] <= args.alpha:
        return False
    if args.color is None:
        return True
    return all(abs(px[i] - args.color[i]) <= args.tol for i in range(3))


def ink_box(rows, c, args):
    """返回字在格子内可见像素的范围 (left, top, right, bottom)，right/bottom 不包含；没有可见像素时返回 None"""
    xs, ys = [], []
    for y in range(c['y'], c['y'] + c['height']):
        row = rows[y]
        for x in range(c['x'], c['x'] + c['width']):
            if visible(row[x * 4:x * 4 + 4], args):
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return min(xs) - c['x'], min(ys) - c['y'], max(xs) - c['x'] + 1, max(ys) - c['y'] + 1


def simulate(fnt_path, text, args):
    _, common, pages, chars = parse_fnt(fnt_path)
    page_rows = [read_png(os.path.join(os.path.dirname(fnt_path), p))[2] for p in pages]
    base = common['base']
    for cid, c in chars.items():
        rows = page_rows[c['page']]
        if c['y'] + c['height'] > len(rows) or c['x'] + c['width'] > len(rows[0]) // 4:
            raise ValueError(f'char {cid}: cell is outside the atlas')
    pen, result = 0, []
    for ch in text:
        c = chars.get(ord(ch))
        if c is None:
            raise ValueError(f'char {ch!r} ({ord(ch)}) not in fnt')
        ink = ink_box(page_rows[c['page']], c, args)
        if ink is None and not ch.isspace():
            raise ValueError(f'char {ch!r} ({ord(ch)}) has no visible pixels under the selected alpha/color filter')
        item = {'ch': ch, 'pen': pen, 'ink': None}
        if ink:
            l, t, r, b = ink
            item['ink'] = {
                'left': pen + c['xoffset'] + l, 'right': pen + c['xoffset'] + r,     # 屏幕横坐标
                'rel_left': c['xoffset'] + l, 'rel_right': c['xoffset'] + r,         # 相对光标
                'top': c['yoffset'] + t, 'bottom': c['yoffset'] + b - base,          # 顶部相对行顶，底部相对基线
            }
        result.append(item)
        pen += c['xadvance'] + args.spacing_x
    return common, result


def print_layout(path, common, result):
    print(f'{path}: lineHeight={common["lineHeight"]} base={common["base"]}')
    prev_right = None
    for item in result:
        ink = item['ink']
        if ink is None:
            print(f'{item["ch"]} pen={item["pen"]:4} (no visible pixels)')
            continue
        gap = '' if prev_right is None else ink['left'] - prev_right
        print(f'{item["ch"]} pen={item["pen"]:4} ink=[{ink["left"]:4},{ink["right"]:4}) gap={gap!s:>4}  '
              f'rel=[{ink["rel_left"]:4},{ink["rel_right"]:4})  top={ink["top"]:4} bottom={ink["bottom"]:4}')
        prev_right = ink['right']


def compare(a, b, max_diff):
    if not a or len(a) != len(b):
        print(f'FAIL: result lengths differ or are empty ({len(a)} vs {len(b)})')
        return False
    keys = ('rel_left', 'rel_right', 'top', 'bottom')
    worst, visible_count, ok = 0, 0, True
    print(f'{"":2} ' + ' '.join(f'{k:>10}' for k in ('pen', *keys)) + '   (B - A)')
    for index in range(len(a)):
        ia, ib = a[index], b[index]
        if ia['ch'] != ib['ch']:
            print(f'FAIL: character mismatch at {index}: {ia["ch"]!r} vs {ib["ch"]!r}')
            ok = False
            continue
        pen_diff = ib['pen'] - ia['pen']
        worst = max(worst, abs(pen_diff))
        if ia['ink'] is None or ib['ink'] is None:
            if ia['ink'] != ib['ink'] or not ia['ch'].isspace():
                print(f'FAIL: missing visible glyph at {index}: {ia["ch"]!r}')
                ok = False
            continue
        visible_count += 1
        diffs = [ib['ink'][k] - ia['ink'][k] for k in keys]
        worst = max(worst, *(abs(d) for d in diffs))
        print(f'{ia["ch"]} ' + ' '.join(f'{d:>10}' for d in (pen_diff, *diffs)))
    ok = ok and visible_count > 0 and worst <= max_diff
    print(f'compared {visible_count} visible glyphs; max |diff| = {worst}px (limit {max_diff}px): {"OK" if ok else "FAIL"}')
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('fnt')
    ap.add_argument('text')
    ap.add_argument('--alpha', type=int, default=200, help='只统计 alpha 大于该值的像素（默认 200）')
    ap.add_argument('--color', help='只统计接近该颜色的像素，例如 FFFFFF')
    ap.add_argument('--tol', type=int, default=55, help='--color 的每通道容差（默认 55）')
    ap.add_argument('--spacing-x', type=int, default=0, help='Label.spacingX（默认 0）')
    ap.add_argument('--compare', metavar='FNT', help='与另一份 fnt 比较每个字相对光标/行顶的可见位置')
    ap.add_argument('--max-diff', type=int, default=1, help='--compare 允许的最大差值（默认 1px）')
    args = ap.parse_args()
    if args.color:
        args.color = [int(args.color[i:i + 2], 16) for i in (0, 2, 4)]

    common, result = simulate(args.fnt, args.text, args)
    print_layout(args.fnt, common, result)
    if args.compare:
        common_b, result_b = simulate(args.compare, args.text, args)
        print()
        print_layout(args.compare, common_b, result_b)
        print(f'\ncompare: A={args.fnt}  B={args.compare}')
        metrics_ok = all(common[k] == common_b[k] for k in ('base', 'lineHeight'))
        if not metrics_ok:
            print('FAIL: base/lineHeight differ')
        positions_ok = compare(result, result_b, args.max_diff)
        return 0 if metrics_ok and positions_ok else 1
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (ValueError, KeyError, IndexError, OSError, zlib.error, struct.error) as e:
        print(f'FAIL: {e}', file=sys.stderr)
        sys.exit(1)
