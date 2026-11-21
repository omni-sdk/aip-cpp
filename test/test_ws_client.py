#!/usr/bin/env python3
"""LEP-CPP WebSocket 端到端测试客户端。

覆盖：
  1. 握手（含 Sec-WebSocket-Protocol）
  2. 单条指令执行
  3. 多条指令执行
  4. 查询语法 cmd#id?
  5. 状态事件 status 广播
  6. /api/list 与 /api/send
"""
import json
import socket
import struct
import sys
import time
import base64
import os

HOST = "127.0.0.1"
PORT = int(os.environ.get("LEP_WS_PORT", "9700"))

PASS = 0
FAIL = 0


def check(cond, name, detail=""):
    global PASS, FAIL
    if cond:
        PASS += 1
        print(f"PASS  {name}")
    else:
        FAIL += 1
        print(f"FAIL  {name}  [{detail}]")


class WSClient:
    def __init__(self, host, port, conn_id="testclient01"):
        self.sock = socket.create_connection((host, port), timeout=10)
        key = base64.b64encode(os.urandom(16)).decode()
        req = (
            f"GET /ws HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n"
            f"Sec-WebSocket-Protocol: {conn_id}\r\n"
            f"\r\n"
        )
        self.sock.sendall(req.encode())

        resp = b""
        while b"\r\n\r\n" not in resp:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("handshake closed")
            resp += chunk
        head, self.buf = resp.split(b"\r\n\r\n", 1)
        self.handshake_head = head.decode(errors="replace")

    def send_text(self, text):
        payload = text.encode()
        mask = os.urandom(4)
        header = bytearray([0x81])
        n = len(payload)
        if n < 126:
            header.append(0x80 | n)
        elif n < 65536:
            header.append(0x80 | 126)
            header += struct.pack(">H", n)
        else:
            header.append(0x80 | 127)
            header += struct.pack(">Q", n)
        header += mask
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.sock.sendall(bytes(header) + masked)

    def _recv_exact(self, n):
        while len(self.buf) < n:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("connection closed")
            self.buf += chunk
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def recv_frame(self):
        b0, b1 = self._recv_exact(2)
        opcode = b0 & 0x0F
        masked = b1 & 0x80
        n = b1 & 0x7F
        if n == 126:
            n = struct.unpack(">H", self._recv_exact(2))[0]
        elif n == 127:
            n = struct.unpack(">Q", self._recv_exact(8))[0]
        mask = self._recv_exact(4) if masked else b""
        payload = self._recv_exact(n)
        if masked:
            payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        return opcode, payload.decode(errors="replace")

    def recv_exec_result(self, timeout=15):
        """读取直到收到 type=exec_result 的帧，返回其 text 字段。"""
        deadline = time.time() + timeout
        while time.time() < deadline:
            self.sock.settimeout(max(0.1, deadline - time.time()))
            op, data = self.recv_frame()
            if op != 0x1:
                continue
            try:
                obj = json.loads(data)
            except Exception:
                continue
            if obj.get("type") == "exec_result":
                return obj.get("text", "")
        raise TimeoutError("no exec_result")

    def close(self):
        try:
            self.sock.close()
        except Exception:
            pass


def http_post(path, body):
    s = socket.create_connection((HOST, PORT), timeout=10)
    payload = json.dumps(body).encode()
    req = (
        f"POST {path} HTTP/1.1\r\n"
        f"Host: {HOST}:{PORT}\r\n"
        f"Content-Type: application/json\r\n"
        f"Content-Length: {len(payload)}\r\n"
        f"Connection: close\r\n"
        f"\r\n"
    ).encode() + payload
    s.sendall(req)
    resp = b""
    while True:
        chunk = s.recv(4096)
        if not chunk:
            break
        resp += chunk
    s.close()
    head, _, body_bytes = resp.partition(b"\r\n\r\n")
    return head.decode(errors="replace"), body_bytes.decode(errors="replace")


def http_get(path):
    s = socket.create_connection((HOST, PORT), timeout=10)
    req = (
        f"GET {path} HTTP/1.1\r\n"
        f"Host: {HOST}:{PORT}\r\n"
        f"Connection: close\r\n"
        f"\r\n"
    ).encode()
    s.sendall(req)
    resp = b""
    while True:
        chunk = s.recv(4096)
        if not chunk:
            break
        resp += chunk
    s.close()
    head, _, body = resp.partition(b"\r\n\r\n")
    return head.decode(errors="replace"), body.decode(errors="replace")


def main():
    print(f"LEP-CPP WebSocket 测试  {HOST}:{PORT}\n")

    # ---------- 1. 握手 ----------
    c = WSClient(HOST, PORT, "clientA")
    check("101" in c.handshake_head, "WS-1 握手返回 101", c.handshake_head.split("\r\n")[0])
    check("Sec-WebSocket-Accept" in c.handshake_head, "WS-2 返回 Sec-WebSocket-Accept")
    check("Sec-WebSocket-Protocol: clientA" in c.handshake_head,
          "WS-3 回显子协议 ID")

    # ---------- 2. 单条指令 ----------
    c.send_text("uname#wu01:")
    txt = c.recv_exec_result()
    check("code:20" in txt and "os:" in txt, "WS-4 单条指令执行", txt[:120])

    # ---------- 3. 多条指令 ----------
    c.send_text("version#wu02:\nuname#wu03:")
    txt = c.recv_exec_result()
    check(txt.count("code:20") == 2, "WS-5 多条指令执行", txt[:200])

    # ---------- 4. 查询语法 ----------
    c.send_text("read#wu04?")
    txt = c.recv_exec_result()
    check("读取文件" in txt, "WS-6 查询语法返回 meta", txt[:80])

    # ---------- 5. 状态广播 ----------
    c2 = WSClient(HOST, PORT, "clientB")
    c.send_text("make#wu05:./ws_status_test.txt")
    got_status = False
    deadline = time.time() + 10
    while time.time() < deadline and not got_status:
        c2.sock.settimeout(max(0.1, deadline - time.time()))
        try:
            op, data = c2.recv_frame()
        except Exception:
            break
        if op != 0x1:
            continue
        try:
            obj = json.loads(data)
        except Exception:
            continue
        if obj.get("type") == "status" and obj.get("id") == "wu05":
            got_status = True
    check(got_status, "WS-7 状态事件广播到其他连接")
    c.recv_exec_result()
    c2.close()

    # ---------- 6. 预检失败返回错误 ----------
    c.send_text("notexist#wu06:")
    txt = c.recv_exec_result()
    check("code:41" in txt, "WS-8 未注册指令返回 41", txt[:80])

    # ---------- 7. 空输入静默 ----------
    c.send_text("这是普通文本，不是指令")
    try:
        c.sock.settimeout(2)
        op, data = c.recv_frame()
        check(False, "WS-9 非指令文本不返回结果", data[:80])
    except socket.timeout:
        check(True, "WS-9 非指令文本不返回结果")
    except Exception as e:
        check(True, "WS-9 非指令文本不返回结果")

    c.close()

    # ---------- 8. /api/list ----------
    head, body = http_get("/api/list")
    check("200" in head, "API-1 /api/list 返回 200", head.split("\r\n")[0])
    try:
        obj = json.loads(body)
        check(obj.get("code") == "20", "API-2 /api/list code=20", body[:120])
    except Exception:
        check(False, "API-2 /api/list code=20", body[:120])

    # ---------- 9. /api/execute ----------
    head, body = http_post("/api/execute", {"content": "uname#api01:"})
    ok = False
    try:
        obj = json.loads(body)
        ok = "code:20" in obj.get("content", "")
    except Exception:
        pass
    check("200" in head and ok, "API-3 /api/execute 执行成功", body[:160])

    # ---------- 10. /api/execute 无效内容 ----------
    head, body = http_post("/api/execute", {"content": ""})
    try:
        obj = json.loads(body)
        check(obj.get("content") == "content is empty",
              "API-4 /api/execute 空内容提示", body[:120])
    except Exception:
        check(False, "API-4 /api/execute 空内容提示", body[:120])

    # ---------- 11. /api/send ----------
    c3 = WSClient(HOST, PORT, "clientC")

    # 等待 clientC 在服务端注册完成，避免与握手线程竞态
    registered = False
    deadline = time.time() + 5
    while time.time() < deadline and not registered:
        _, list_body = http_get("/api/list")
        try:
            obj = json.loads(list_body)
            if "clientC" in obj.get("data", []):
                registered = True
                break
        except Exception:
            pass
        time.sleep(0.05)
    check(registered, "API-5 clientC 已注册到 /api/list")

    head, body = http_post("/api/send", {"target": "clientC", "text": "hello_from_api"})
    check("200" in head, "API-6 /api/send 返回 200", head.split("\r\n")[0])

    # 跳过可能先到达的 status 广播帧，等待目标消息
    delivered = False
    deadline = time.time() + 8
    while time.time() < deadline and not delivered:
        c3.sock.settimeout(max(0.1, deadline - time.time()))
        try:
            op, data = c3.recv_frame()
        except Exception:
            break
        if op != 0x1:
            continue
        try:
            obj = json.loads(data)
        except Exception:
            continue
        if obj.get("type") == "status":
            continue
        if obj.get("text") == "hello_from_api":
            delivered = True
    check(delivered, "API-7 /api/send 消息送达")
    c3.close()

    # ---------- 12. /api/send 目标不存在 ----------
    head, body = http_post("/api/send", {"target": "no_such_target", "text": "x"})
    try:
        obj = json.loads(body)
        check(obj.get("code") == "42", "API-8 /api/send 目标不存在返回 42", body[:120])
    except Exception:
        check(False, "API-8 /api/send 目标不存在返回 42", body[:120])

    print(f"\n========================================")
    print(f"总计: {PASS + FAIL}  通过: {PASS}  失败: {FAIL}")
    if PASS + FAIL > 0:
        print(f"通过率: {PASS * 100 // (PASS + FAIL)}%")
    print(f"========================================")
    return 0 if FAIL == 0 else 1


if __name__ == "__main__":
    sys.exit(main())