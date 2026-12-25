# -*- coding: utf-8 -*-
"""R9 i18n 对账：重新提取静态可见 UI 文案，与 apps/desktop/app/i18n_catalog.cpp 比对。

用法：
  python tools/i18n_check.py            # 只报告缺失（退出码 = 缺失数）
  python tools/i18n_check.py --dump     # 把缺失中文串打到 stdout，供翻译补录

提取判据与生成时一致：setter/ctor 上下文里第一个含 CJK 字面量，不含 % 占位符，长度<=40。
"""
import io, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "apps", "desktop"))
CATALOG = os.path.join(ROOT, "app", "i18n_catalog.cpp")
DIRS = ["app", "ui_common", "logbook"]
CJK = re.compile(r"[\u4e00-\u9fff]")
STRLIT = re.compile(r'"((?:[^"\\\n]|\\.)*)"')

def strip_comments(src):
    out, i, n = [], 0, len(src)
    while i < n:
        c = src[i]
        if c == "/" and i + 1 < n and src[i+1] == "/":
            j = src.find("\n", i); i = n if j < 0 else j
            out.append(" " * (j - i))
        elif c == "/" and i + 1 < n and src[i+1] == "*":
            j = src.find("*/", i + 2); j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in src[i:j])); i = j
        elif c == '"':
            j = i + 1
            while j < n:
                if src[j] == "\\": j += 2; continue
                if src[j] == '"': j += 1; break
                if src[j] == "\n": break
                j += 1
            out.append(src[i:j]); i = j
        else:
            out.append(c); i += 1
    return "".join(out)

def unesc(s):
    out, i = [], 0
    mp = {"n": "\n", "t": "\t", "r": "\r", '"': '"', "'": "'", "\\": "\\"}
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s) and s[i+1] in mp:
            out.append(mp[s[i+1]]); i += 2
        else:
            out.append(s[i]); i += 1
    return "".join(out)

def extract():
    found = {}
    # 语言开关自身的文案：恒为「目标语言名」，故意不进字典（见 i18n.h 注释）。
    exclude = {"中文", "语言 / Language"}
    for d in DIRS:
        for base, _, files in os.walk(os.path.join(ROOT, d)):
            if "build" in base: continue
            for fn in files:
                if not fn.endswith((".cpp", ".h")): continue
                if fn == "i18n_catalog.cpp": continue  # 目录自身不算 UI 现场
                p = os.path.join(base, fn)
                st = strip_comments(open(p, encoding="utf-8-sig", errors="replace").read())
                for m in re.finditer(
                        r"(setWindowTitle|setToolTip|setStatusTip|setWhatsThis|setAccessibleName|"
                        r"setPlaceholderText|setTabText|setTitle|setLabelText|setButtonText|"
                        r"setText|setHtml|setPlainText|setInfoText|setInformativeText|setLabel|"
                        r"addTab|addButton|addItem|addAction|makeBigButton|add_group|"
                        r"QMessageBox::(?:information|warning|question|critical)|"
                        r"QInputDialog::get(?:Text|Int|Double|Item)|"
                        r"new\s+(?:QLabel|QPushButton|QToolButton|QCheckBox|QRadioButton|QGroupBox|QCommandLinkButton|QAction|QMenu))\s*\(",
                        st):
                    tail = st[m.end():m.end()+160]
                    # 合并相邻字面量拼接（"a"\n"b" → ab），取运行时完整串
                    merged = None
                    for sm in STRLIT.finditer(tail):
                        if not CJK.search(sm.group(1)): continue
                        s = sm.group(1)
                        end = sm.end()
                        while True:
                            gap = re.match(r"\s+", tail[end:])
                            if not gap: break
                            nxt = STRLIT.match(tail, end + gap.end())
                            if not nxt: break
                            s += nxt.group(1)
                            end = nxt.end()
                        merged = (s, sm.start())
                        break
                    if not merged: continue
                    s = unesc(merged[0])
                    # R9 v2：带 %1 占位符的动态模板也进对账（调用点已包 I18n::t）
                    if 1 <= len(s) <= 120 and s not in exclude:
                        found.setdefault(s, f"{d}/{fn}:{st[:m.start()].count(chr(10))+1}")
    return found

def catalog_keys():
    src = open(CATALOG, encoding="utf-8").read()
    keys = set()
    for m in re.finditer(r'\{"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\}', src):
        keys.add(unesc(m.group(1)))
    return keys

def main():
    dump = "--dump" in sys.argv
    found = extract()
    keys = catalog_keys()
    missing = {k: v for k, v in found.items() if k not in keys}
    print(f"chrome strings: {len(found)}, catalog entries: {len(keys)}, missing: {len(missing)}")
    for k, loc in sorted(missing.items(), key=lambda kv: kv[1]):
        if dump:
            print(repr(k))
        else:
            print(f"MISS {loc}: {k!r}")
    return len(missing)

if __name__ == "__main__":
    sys.exit(main())
