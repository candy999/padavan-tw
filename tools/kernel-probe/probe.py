#!/usr/bin/env python3
# 核心移植試編的輔助程式
#   apply   <core.patch> <核心目錄> <輸出目錄>   逐檔套 padavan 的改動，記錄每個檔案的結果
#   force   <newifi3 config> <核心目錄> <輸出目錄> padavan 才有的 Kconfig 符號 → probe_autoconf.h 與 make 變數
#   result  <核心目錄> <輸出目錄> <版本> <驅動目錄…> 讀編譯紀錄，寫 result.json
#   summary <out 目錄>                             各版本彙總成 Markdown 表
import sys, os, re, json, subprocess, collections, glob

def area(p):
    s = p.split('/')
    return '/'.join(s[:2]) if len(s) > 2 else s[0]

# ---------- apply ----------
def split_patch(path):
    data = open(path, 'rb').read().decode('latin-1')
    files, cur = [], None
    # 只認 LF 換行：splitlines() 會把 latin-1 的 0x85（UTF-8 中文字的一部分，例如「包」）當成換行，吃掉行尾
    for ln in re.split(r'(?<=\n)', data):
        if not ln: continue
        if ln.startswith('diff -ur'):
            if cur: files.append(cur)
            new = ln.split()[-1]
            cur = {'rel': new.split('/', 1)[1], 'lines': []}
        elif ln.startswith('Only in ') or ln.startswith('Binary files '):
            if cur: files.append(cur)
            cur = None
        elif cur is not None:
            cur['lines'].append(ln)
    if cur: files.append(cur)
    return files

def is_new(lines):
    for ln in lines:
        if ln.startswith('--- '):
            return '1970-01-01' in ln
        if ln.startswith('@@'):
            break
    return False

def new_content(lines):
    out, body = [], False
    for ln in lines:
        if ln.startswith('@@'):
            body = True; continue
        if not body: continue
        if ln.startswith('+'): out.append(ln[1:])
        elif ln.startswith('\\') and out and out[-1].endswith('\n'): out[-1] = out[-1][:-1]
    return ''.join(out)

def cmd_apply(patch, K, O, mode='full'):
    # mode=drivers：只放 padavan 新增的檔案（原廠驅動與它們的標頭），不改核心原有的檔案
    files = split_patch(patch)
    if mode == 'drivers':
        files = [f for f in files if is_new(f['lines']) or not any(l.startswith('@@') for l in f['lines'])]
    os.makedirs(os.path.join(O, 'rej'), exist_ok=True)
    res, created = [], []
    for f in files:
        rel, lines = f['rel'], f['lines']
        tgt = os.path.join(K, rel)
        hunks = sum(1 for l in lines if l.startswith('@@'))
        r = {'file': rel, 'hunks': hunks, 'failed': 0}
        if is_new(lines) or hunks == 0:
            if os.path.exists(tgt):
                r['status'] = 'exists'          # padavan 新增的檔案，新核心自己也有一份
            else:
                os.makedirs(os.path.dirname(tgt), exist_ok=True)
                c = new_content(lines)
                with open(tgt, 'w', encoding='latin-1', newline='') as fp: fp.write(c)
                if c.startswith('#!'): os.chmod(tgt, 0o755)
                r['status'] = 'created'; created.append(rel)
        elif not os.path.exists(tgt):
            r['status'] = 'missing'; r['failed'] = hunks   # 要改的檔案在新核心不見了（搬家或拿掉）
        else:
            rej = os.path.join(O, 'rej', rel.replace('/', '__') + '.rej')
            p = subprocess.run(['patch', '-p1', '-N', '-f', '--no-backup-if-mismatch', '-r', rej],
                               input=''.join(lines).encode('latin-1'), cwd=K, capture_output=True)
            out = (p.stdout + p.stderr).decode('latin-1')
            m = re.search(r'(\d+) out of (\d+) hunks? FAILED', out)
            if 'Reversed (or previously applied)' in out:
                r['status'] = 'reversed'        # 新核心已經有這個改動（多半是後來進主線或回補）
            elif m:
                r['failed'] = int(m.group(1))
                r['status'] = 'failed' if int(m.group(1)) == int(m.group(2)) else 'partial'
            elif p.returncode != 0:
                r['status'] = 'error'; r['failed'] = hunks; r['msg'] = out[-300:]
            else:
                r['status'] = 'fuzz' if ('with fuzz' in out or 'offset' in out) else 'ok'
        res.append(r)
    json.dump(res, open(os.path.join(O, 'core.json'), 'w'), ensure_ascii=False)
    open(os.path.join(O, 'created.txt'), 'w').write('\n'.join(created) + '\n')
    c = collections.Counter(r['status'] for r in res)
    print('核心改動逐檔結果：', dict(c), '失敗 hunk', sum(r['failed'] for r in res))

# ---------- force ----------
def parse_cfg(p):
    d = {}
    for ln in open(p, encoding='latin-1'):
        m = re.match(r'^CONFIG_([A-Za-z0-9_]+)=(.*)$', ln.strip())
        if m: d[m.group(1)] = m.group(2)
    return d

def cmd_force(cfg, K, O):
    want = parse_cfg(cfg)
    have = parse_cfg(os.path.join(K, '.config')) if os.path.exists(os.path.join(K, '.config')) else {}
    van = set(open(os.path.join(O, 'vanilla-syms.txt')).read().split())
    forced, known_off = {}, []
    for s, v in want.items():
        if s in have: continue
        if s in van: known_off.append(s); continue
        forced[s] = v
    h = ['/* 核心移植試編：padavan 才有的 Kconfig 符號（新核心的 olddefconfig 留不住），只給原廠驅動用 */']
    for s, v in sorted(forced.items()):
        if v == 'y': h.append(f'#define CONFIG_{s} 1')
        elif v == 'm': h.append(f'#define CONFIG_{s}_MODULE 1')
        else: h.append(f'#define CONFIG_{s} {v}')
    open(os.path.join(K, 'probe_autoconf.h'), 'w').write('\n'.join(h) + '\n')
    open(os.path.join(O, 'force-vars.txt'), 'w').write(''.join(f'CONFIG_{s}={v}\n' for s, v in sorted(forced.items())))
    open(os.path.join(O, 'known-off.txt'), 'w').write('\n'.join(sorted(known_off)) + '\n')
    print(f'補上 padavan 才有的符號 {len(forced)} 個；新核心認得但關掉的 {len(known_off)} 個（不補）')

# ---------- result ----------
ERR = re.compile(r'^(\S+?):(\d+):(?:\d+:)? (fatal error|error): (.*)$')
WARN = re.compile(r'^(\S+?):(\d+):(?:\d+:)? warning: (.*(?:implicit declaration|incompatible pointer|incompatible-pointer|makes pointer from integer|makes integer from pointer|int-conversion|discards .* qualifier).*)$')
CC = re.compile(r'^\s+CC(?: \[M\])?\s+(\S+\.o)\s*$')
FAILO = re.compile(r'\*\*\* \[(?:[^\]]*?: )?(\S+\.o)\] Error')
VENDOR = ('drivers/net/ethernet/raeth', 'net/nat/', 'drivers/net/wireless/mediatek/mt76x2', 'drivers/net/wireless/mediatek/mt76x3')

def clean(msg):
    return re.sub(r'\s*\[-W[^\]]*\]\s*$', '', msg).strip()

def parse_build(path, K):
    errs, warns, cc, fail = {}, {}, set(), set()
    if not os.path.exists(path): return None
    for ln in open(path, encoding='utf-8', errors='replace'):
        ln = ln.rstrip('\n')
        m = ERR.match(ln)
        if m:
            f = os.path.normpath(m.group(1).replace(K + '/', ''))
            errs[(f, m.group(2), clean(m.group(4)))] = m.group(3)
            continue
        m = WARN.match(ln)
        if m:
            f = os.path.normpath(m.group(1).replace(K + '/', ''))
            warns[(f, m.group(2), clean(m.group(3)))] = 1
            continue
        m = CC.match(ln)
        if m: cc.add(os.path.normpath(m.group(1)))
        m = FAILO.search(ln)
        if m: fail.add(os.path.normpath(m.group(1)))
    def side(f): return 'driver' if f.startswith(VENDOR) else 'core'
    msgs = collections.Counter(re.sub(r'‘[^’]*’|\'[^\']*\'', lambda x: x.group(0), k[2]) for k in errs)
    return {
        'errors': len(errs),
        'fatal': sum(1 for v in errs.values() if v == 'fatal error'),
        'errors_in_driver': sum(1 for k in errs if side(k[0]) == 'driver'),
        'errors_in_core': sum(1 for k in errs if side(k[0]) == 'core'),
        'api_warnings': len(warns),
        'objects_compiled': len(cc), 'objects_failed': len(fail),
        'missing_headers': sorted({re.sub(r':.*', '', k[2]) for k, v in errs.items() if v == 'fatal error'})[:30],
        'top_errors': msgs.most_common(30),
        'top_warnings': collections.Counter(k[2] for k in warns).most_common(15),
        'error_files': collections.Counter(k[0] for k in errs).most_common(20),
    }

def cmd_result(K, O, V, drv):
    r = {'version': V}
    for n, f in (('gcc', 'gcc.txt'), ('stage_failed', 'stage-failed.txt'), ('config_fallback', 'config-fallback.txt'), ('prepare_rc', 'prepare.rc')):
        p = os.path.join(O, f)
        r[n] = open(p).read().strip() if os.path.exists(p) else None
    p = os.path.join(O, 'prepare.log')
    if os.path.exists(p):
        r['prepare_tail'] = open(p, errors='replace').read()[-2500:] if r['prepare_rc'] not in (None, '0') else ''
    p = os.path.join(O, 'core.json')
    if os.path.exists(p):
        core = json.load(open(p))
        r['core'] = dict(collections.Counter(x['status'] for x in core))
        r['core_failed_hunks'] = sum(x['failed'] for x in core)
        r['core_total_hunks'] = sum(x['hunks'] for x in core if x['status'] != 'created')
        bad = [x for x in core if x['status'] in ('partial', 'failed', 'missing', 'exists', 'error')]
        r['core_bad_by_area'] = collections.Counter(area(x['file']) for x in bad).most_common(25)
        r['core_failed_hunks_by_area'] = sorted(((a, sum(x['failed'] for x in bad if area(x['file']) == a)) for a in {area(x['file']) for x in bad}), key=lambda t: -t[1])[:25]
        r['core_bad_files'] = sorted(({'file': x['file'], 'status': x['status'], 'failed': x['failed'], 'hunks': x['hunks']} for x in bad), key=lambda x: -x['failed'])[:150]
    for n, f in (('forced', 'force-vars.txt'), ('known_off', 'known-off.txt')):
        p = os.path.join(O, f)
        r[n] = len([l for l in open(p) if l.strip()]) if os.path.exists(p) else None
    r['drivers'] = {}
    for d in drv.split():
        n = d.replace('/', '_')
        b = parse_build(os.path.join(O, f'build-{n}.log'), K)
        rc = os.path.join(O, f'build-{n}.rc')
        if b is not None: b['rc'] = open(rc).read().strip() if os.path.exists(rc) else None
        r['drivers'][d.split('/')[-1]] = b
    json.dump(r, open(os.path.join(O, 'result.json'), 'w'), ensure_ascii=False, indent=1)

# ---------- summary ----------
def vkey(v): return [int(x) for x in v.split('.')]

def cmd_summary(out):
    rows = []
    for p in glob.glob(os.path.join(out, 'probe-*', 'result.json')):
        rows.append(json.load(open(p)))
    rows.sort(key=lambda r: vkey(r['version']))
    names = ['raeth', 'foe_hook', 'hw_nat', 'mt76x2_ap', 'mt76x3_ap']
    pf = os.path.join(out, 'prep', 'files.txt')
    print('# 核心移植試編彙總\n')
    if os.path.exists(pf): print(f'padavan 對 vanilla 4.4.198 改動（含新增）的檔案：{open(pf).read().strip()} 個\n')
    print('核心改動欄：套上／偏移／部分失敗／全失敗／已內含／目標不見／新檔撞名；驅動欄：錯誤數（驅動內／核心標頭）、失敗物件／編譯物件\n')
    print('| 版本 | 準備 | 核心改動 | 失敗 hunk | ' + ' | '.join(names) + ' | 驅動錯誤合計 |')
    print('|' + '---|' * (5 + len(names)))
    for r in rows:
        c = r.get('core') or {}
        core = '／'.join(str(c.get(k, 0)) for k in ('ok', 'fuzz', 'partial', 'failed', 'reversed', 'missing', 'exists'))
        cells, tot = [], 0
        for n in names:
            b = (r.get('drivers') or {}).get(n)
            if not b: cells.append('—'); continue
            tot += b['errors']
            cells.append(f"{b['errors']}（{b['errors_in_driver']}／{b['errors_in_core']}）{b['objects_failed']}/{b['objects_compiled']}")
        prep = '好' if r.get('prepare_rc') == '0' else f"失敗({r.get('prepare_rc')})"
        if r.get('stage_failed'): prep = '停在 ' + r['stage_failed']
        print(f"| {r['version']} | {prep} | {core} | {r.get('core_failed_hunks', '—')}/{r.get('core_total_hunks', '—')} | " + ' | '.join(cells) + f' | {tot} |')
    if rows: print(f"\n編譯器：{rows[0].get('gcc')}")

if __name__ == '__main__':
    a = sys.argv[1:]
    {'apply': lambda: cmd_apply(*a[1:5]), 'force': lambda: cmd_force(*a[1:4]),
     'result': lambda: cmd_result(a[1], a[2], a[3], a[4] if len(a) > 4 else ''), 'summary': lambda: cmd_summary(a[1])}[a[0]]()
