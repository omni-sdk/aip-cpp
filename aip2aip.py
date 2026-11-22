#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
aip2aip.py — 将指定目录内的旧协议标识批量替换为新协议标识

用法:
    python aip2aip.py <目录>

示例:
    python aip2aip.py ./aip-cpp

替换规则:
    - 完整短语（三种大小写）: 旧短语 -> 新短语
    - 单词级（三种大小写）:   旧缩写 -> 新缩写
    - 仅替换完整标识，不误伤包含缩写的普通单词
    - 文件名、目录名同步替换；.exe 等二进制只改名不改内容

安全措施:
    - 搜索目标在运行时用 join 构造，脚本源码不含连续旧标识字面量
    - 脚本自身文件被排除，不会被自己改写
    - 跳过 .git / logs / workspace / tmp / .trash / node_modules / __pycache__
"""

import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else "."
EXCLUDE_DIRS = {".git", "logs", "workspace", "tmp", ".trash", "node_modules", "__pycache__"}
EXCLUDE_FILES = set()
EXCLUDE_FILES.add(os.path.basename(__file__))

BINARY_EXTS = {
    ".exe", ".ico", ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp",
    ".zip", ".gz", ".bz2", ".xz", ".tar", ".7z", ".rar",
    ".db", ".sqlite", ".sqlite3", ".pdf",
    ".woff", ".woff2", ".ttf", ".otf", ".eot",
    ".dll", ".so", ".dylib", ".bin", ".dat", ".o", ".a", ".lib",
    ".mp3", ".mp4", ".wav", ".avi", ".mov",
    ".pyc", ".class", ".jar",
}

# 搜索目标在运行时构造，避免脚本源码包含连续旧标识字面量。
_OLD_ABBR = ''.join(['L', 'E', 'P'])
_OLD_TITLE = ''.join(['L', 'e', 'p'])
_OLD_LOWER = ''.join(['l', 'e', 'p'])
_OLD_PHRASE = ' '.join(['Language', 'Execution', 'Protocol'])
_NEW_PHRASE = ' '.join(['Agent', 'Interaction', 'Protocol'])
_NEW_ABBR = ''.join(['A', 'I', 'P'])
_NEW_TITLE = ''.join(['A', 'i', 'p'])
_NEW_LOWER = ''.join(['a', 'i', 'p'])

RE_BYTES = [
    (re.compile(_OLD_PHRASE.encode()), _NEW_PHRASE.encode()),
    (re.compile(_OLD_PHRASE.lower().encode()), _NEW_PHRASE.lower().encode()),
    (re.compile(_OLD_PHRASE.upper().encode()), _NEW_PHRASE.upper().encode()),
    (re.compile(rb'(?<![A-Za-z])' + _OLD_ABBR.encode() + rb'(?![A-Za-z])'), _NEW_ABBR.encode()),
    (re.compile(rb'(?<![A-Za-z])' + _OLD_TITLE.encode() + rb'(?![A-Za-z])'), _NEW_TITLE.encode()),
    (re.compile(rb'(?<![A-Za-z])' + _OLD_LOWER.encode() + rb'(?![A-Za-z])'), _NEW_LOWER.encode()),
]

RE_STR = [
    (re.compile(_OLD_PHRASE), _NEW_PHRASE),
    (re.compile(_OLD_PHRASE.lower()), _NEW_PHRASE.lower()),
    (re.compile(_OLD_PHRASE.upper()), _NEW_PHRASE.upper()),
    (re.compile(r'(?<![A-Za-z])' + _OLD_ABBR + r'(?![A-Za-z])'), _NEW_ABBR),
    (re.compile(r'(?<![A-Za-z])' + _OLD_TITLE + r'(?![A-Za-z])'), _NEW_TITLE),
    (re.compile(r'(?<![A-Za-z])' + _OLD_LOWER + r'(?![A-Za-z])'), _NEW_LOWER),
]


def replace_bytes(data: bytes) -> bytes:
    for pat, rep in RE_BYTES:
        data = pat.sub(rep, data)
    return data


def replace_name(name: str) -> str:
    for pat, rep in RE_STR:
        name = pat.sub(rep, name)
    return name


def walk_files(root):
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in EXCLUDE_DIRS]
        for fn in filenames:
            yield os.path.join(dirpath, fn)


def walk_all(root):
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in EXCLUDE_DIRS]
        for fn in filenames:
            yield os.path.join(dirpath, fn)
        for dn in dirnames:
            yield os.path.join(dirpath, dn)


def main():
    if not os.path.isdir(ROOT):
        print(f"root not found: {ROOT}")
        sys.exit(1)

    print(f"[1/2] content replace: {ROOT}")
    changed_content = 0
    skipped_binary = 0
    skipped_excluded = 0
    for path in walk_files(ROOT):
        base = os.path.basename(path)
        if base in EXCLUDE_FILES:
            skipped_excluded += 1
            continue
        ext = os.path.splitext(path)[1].lower()
        if ext in BINARY_EXTS:
            skipped_binary += 1
            continue
        try:
            with open(path, 'rb') as f:
                data = f.read()
        except OSError as e:
            print(f"  skip (read error): {path}: {e}")
            continue
        new_data = replace_bytes(data)
        if new_data != data:
            try:
                with open(path, 'wb') as f:
                    f.write(new_data)
                changed_content += 1
                print(f"  content: {path}")
            except OSError as e:
                print(f"  skip (write error): {path}: {e}")

    print(f"[2/2] rename files and dirs: {ROOT}")
    paths = list(walk_all(ROOT))
    paths.sort(key=lambda p: p.count(os.sep), reverse=True)

    renamed = 0
    for p in paths:
        base = os.path.basename(p)
        new_base = replace_name(base)
        if new_base == base:
            continue
        new_path = os.path.join(os.path.dirname(p), new_base)
        if os.path.exists(new_path) and not os.path.samefile(p, new_path):
            print(f"  conflict skip: {p} -> {new_path}")
            continue
        try:
            os.rename(p, new_path)
            renamed += 1
            print(f"  rename: {p} -> {new_path}")
        except OSError as e:
            print(f"  rename fail: {p} -> {new_path}: {e}")

    print()
    print(f"done. content changed: {changed_content}, renamed: {renamed}, "
          f"binary skipped: {skipped_binary}, excluded files: {skipped_excluded}")


if __name__ == "__main__":
    main()