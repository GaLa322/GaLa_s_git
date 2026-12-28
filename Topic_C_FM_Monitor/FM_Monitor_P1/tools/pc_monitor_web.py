#!/usr/bin/env python3
"""FM_Monitor P6/P7 本地网页监测端（只使用 Python 标准库）。

重要：这是运行在电脑上的“本地网页”，不是 ESP-01S 自己提供的网页。
电脑同时监听两个端口：
  - TCP 5000：等待 ESP-01S 连上来（沿用 pc_monitor.py 的协议）
  - HTTP 8080：浏览器打开的页面（默认只允许本机访问）

用法：
    python pc_monitor_web.py --open
然后浏览器打开 http://127.0.0.1:8080 （--open 会自动打开）。
不要再同时运行 pc_monitor.py，二者会争抢 5000 端口。
"""

import argparse
import json
import sys
import threading
import time
import webbrowser
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

from pc_monitor import Monitor


INDEX_HTML = r"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>FM Monitor · 本地监测网页</title>
<style>
:root { --navy:#12385c; --blue:#1f6fb2; --ink:#172a3a; --muted:#66788a; --line:#d9e4ee;
        --bg:#f2f6fa; --card:#ffffff; --ok:#0c7a53; --warn:#a45a00; --bad:#b42318; }
* { box-sizing: border-box; }
body { margin:0; font-family:"Microsoft YaHei","PingFang SC",system-ui,sans-serif; color:var(--ink); background:var(--bg); }
header { background:linear-gradient(120deg,#12385c,#1b5d8f); color:#fff; padding:26px 28px 22px; }
header .wrap { max-width:1180px; margin:0 auto; }
.kicker { font-size:12px; letter-spacing:2px; color:#a9d4f5; font-weight:700; }
h1 { margin:8px 0 6px; font-size:28px; }
header p { margin:0; color:#d6e9f8; font-size:14px; line-height:1.7; }
header .pill { display:inline-block; margin-top:12px; padding:4px 10px; border:1px solid #6fb1de; border-radius:999px; font-size:12px; color:#eaf6ff; }
main { max-width:1180px; margin:22px auto 40px; padding:0 18px; display:grid; grid-template-columns:minmax(0,1.55fr) minmax(300px,1fr); gap:18px; }
.card { background:var(--card); border:1px solid var(--line); border-radius:12px; padding:18px 20px; box-shadow:0 2px 8px rgba(18,56,92,.05); }
.card h2 { margin:0 0 12px; font-size:17px; color:var(--navy); }
.wide { grid-column:1 / -1; }
.state { display:flex; align-items:center; gap:10px; padding:10px 12px; border-radius:8px; background:#f7fafc; border:1px solid var(--line); font-size:14px; }
.dot { width:10px; height:10px; border-radius:50%; background:#a5b4c2; flex:0 0 auto; }
.dot.on { background:var(--ok); box-shadow:0 0 0 4px rgba(12,122,83,.15); }
.dot.err { background:var(--bad); }
.hint { color:var(--muted); font-size:13px; line-height:1.7; margin:10px 0 0; }
.btnrow { display:flex; flex-wrap:wrap; gap:10px; margin-top:14px; }
button { border:0; border-radius:8px; padding:10px 16px; font:inherit; font-size:14px; cursor:pointer; background:var(--blue); color:#fff; }
button:hover { filter:brightness(1.07); }
button.secondary { background:#e8f0f7; color:var(--navy); }
button.danger { background:#fff0ee; color:var(--bad); border:1px solid #f2c4be; }
button:disabled { opacity:.5; cursor:not-allowed; }
.rawrow { display:flex; gap:8px; margin-top:12px; }
input[type=text] { flex:1; min-width:0; padding:10px 12px; border:1px solid #c7d5e2; border-radius:8px; font:inherit; font-size:14px; }
.stats { display:grid; grid-template-columns:repeat(3,minmax(0,1fr)); gap:10px; margin-top:14px; }
.stat { background:#f7fafc; border:1px solid var(--line); border-radius:9px; padding:10px 12px; }
.stat .k { color:var(--muted); font-size:12px; }
.stat .v { font-size:18px; font-weight:700; margin-top:4px; word-break:break-word; }
.meta { color:var(--muted); font-size:13px; margin:0 0 10px; }
table { border-collapse:collapse; width:100%; font-size:14px; }
th { background:var(--navy); color:#fff; text-align:left; padding:9px 10px; font-weight:600; }
td { padding:8px 10px; border-bottom:1px solid var(--line); }
tr:nth-child(even) td { background:#f8fbfd; }
.log { height:460px; overflow:auto; background:#0e1d2b; border-radius:9px; padding:10px 12px; font-family:Consolas,"Courier New",monospace; font-size:12.5px; line-height:1.7; }
.log .row { white-space:pre-wrap; word-break:break-word; border-bottom:1px solid rgba(255,255,255,.06); padding:3px 0; }
.log .t { color:#7893aa; margin-right:6px; }
.k-device { color:#8fd3ff; } .k-sent { color:#9be6b7; } .k-tcp { color:#77e0d1; }
.k-esp { color:#ffd28a; } .k-summary { color:#d4b6ff; } .k-err { color:#ff9c94; } .k-info { color:#cfdae3; }
.loghead { display:flex; justify-content:space-between; align-items:center; gap:8px; margin-bottom:8px; }
.loghead h2 { margin:0; }
.smallbtn { padding:5px 10px; font-size:12px; background:#e8f0f7; color:var(--navy); }
details { margin-top:4px; }
summary { cursor:pointer; font-weight:700; color:var(--navy); }
details ol { padding-left:22px; line-height:1.9; font-size:13.5px; margin:10px 0 0; }
code { background:#eef3f8; padding:2px 6px; border-radius:4px; font-family:Consolas,"Courier New",monospace; color:#12385c; }
.toast { position:fixed; right:20px; bottom:20px; background:#172a3a; color:#fff; padding:10px 14px; border-radius:8px; font-size:13px; opacity:0; transition:opacity .2s; pointer-events:none; max-width:420px; }
.toast.show { opacity:.95; }
@media(max-width:850px){ main{grid-template-columns:1fr;} .wide{grid-column:auto;} .stats{grid-template-columns:repeat(2,1fr);} .log{height:320px;} }
</style>
</head>
<body>
<header><div class="wrap">
  <div class="kicker">FM MONITOR · LOCAL WEB CONSOLE</div>
  <h1>FM Monitor 本地监测网页</h1>
  <p>页面运行在<strong>电脑</strong>上，通过 ESP-01S 与 STM32 通信。它不是 ESP 自带网页，不需要联网下载任何东西。</p>
  <span class="pill">Python 标准库 · 本机地址 127.0.0.1:8080</span>
</div></header>
<main>
  <section class="card">
    <h2>ESP 连接与操作</h2>
    <div class="state"><span id="dot" class="dot"></span><span id="conn">等待 ESP-01S 连接…</span></div>
    <p class="hint">页面打开后保持此程序运行。ESP-01S 必须和电脑连在同一个 2.4 GHz 路由器/手机热点；设备上执行 <code>net connect</code> 后，这里会变为“已连接”。</p>
    <div class="btnrow">
      <button id="btnStatus">查询状态 status</button>
      <button id="btnScan">开始扫描 scan</button>
      <button id="btnReboot" class="danger">重启设备 reboot</button>
    </div>
    <div class="rawrow">
      <input id="rawText" type="text" maxlength="500" placeholder='高级：输入 JSON 或原始文本，例如 {"cmd":"status"}'>
      <button id="btnRaw" class="secondary">发送</button>
    </div>
    <div class="stats">
      <div class="stat"><div class="k">设备运行时间 uptime</div><div class="v" id="sUptime">—</div></div>
      <div class="stat"><div class="k">已存扫描日志 scan_logs</div><div class="v" id="sScanLogs">—</div></div>
      <div class="stat"><div class="k">已存事件日志 event_logs</div><div class="v" id="sEventLogs">—</div></div>
      <div class="stat"><div class="k">外置 Flash W25Q80</div><div class="v" id="sFlash">—</div></div>
      <div class="stat"><div class="k">自动重连 net_auto</div><div class="v" id="sAuto">—</div></div>
      <div class="stat"><div class="k">目标服务器 host:port</div><div class="v" id="sServer">—</div></div>
    </div>
  </section>

  <section class="card">
    <div class="loghead">
      <h2>实时日志</h2>
      <button class="smallbtn" id="btnClear">清空显示</button>
    </div>
    <div id="log" class="log" aria-live="polite"></div>
    <p class="hint">蓝色 = 设备发来的内容；绿色 = 网页发给设备；黄色 = ESP 的 AT 回显；红色 = 错误或未连接提示。</p>
  </section>

  <section class="card wide">
    <h2>最近一次扫描结果</h2>
    <p class="meta" id="scanMeta">还没有收到扫描报告。连接成功后点击“开始扫描”；完整扫描约 30 秒，期间先回 ack，结束后自动推送结果。</p>
    <div style="overflow-x:auto">
      <table id="scanTable" style="display:none">
        <thead><tr><th>频率 MHz</th><th>ADC（0–15，相对）</th><th>score</th><th>立体声</th><th>类型</th></tr></thead>
        <tbody></tbody>
      </table>
    </div>
  </section>

  <section class="card wide">
    <details>
      <summary>第一次怎么用（点开看 3 步）</summary>
      <ol>
        <li><strong>先让 ESP 连上 WiFi。</strong> 用 USB-TTL 打开串口助手连 STM32 的 USART2（PA2/PA3，115200 8N1）。在串口里逐条输入：<code>cfg ssid 你的WiFi名</code>、<code>cfg pass 你的WiFi密码</code>、<code>cfg server 这台电脑的IP 5000</code>、<code>cfg save</code>、<code>net connect</code>、<code>net status</code>。看到 <code>net: connected</code> 才算连上。WiFi 必须是 2.4 GHz。</li>
        <li><strong>在这台电脑启动本网页程序。</strong> 在工程目录执行 <code>python tools\pc_monitor_web.py --open</code>，它会自动打开浏览器；也可以手动访问 <code>http://127.0.0.1:8080</code>。防火墙询问时允许专用网络。</li>
        <li><strong>在网页上点按钮。</strong> 先点“查询状态 status”，再点“开始扫描 scan”，等约 30 秒看表格；右键可复制日志。第一次配置 WiFi 仍然要在串口里做，因为 ESP 还没连上电脑时，网页收不到它的消息。</li>
      </ol>
      <p class="hint">供电提醒：ESP-01S 只能接 3.3 V，TX/RX 交叉接 PA10/PA9，GND 共地。没有独立电源时可以短时从开发板 3.3 V 试，但 WiFi 发射瞬间电流大，若反复重启或 AT 无响应，应换独立 3.3 V/≥500 mA 电源（与开发板共地）。</p>
    </details>
  </section>
</main>
<div id="toast" class="toast"></div>
<script>
let since = 0, allLogs = [], first = true;
const $ = id => document.getElementById(id);
function toast(msg) { const t=$('toast'); t.textContent=msg; t.classList.add('show'); clearTimeout(t._h); t._h=setTimeout(()=>t.classList.remove('show'),2600); }
function esc(s) { return String(s); }
async function api(url, payload) {
  const opt = payload === undefined ? {} : {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(payload)};
  const r = await fetch(url, opt); const j = await r.json().catch(()=>({}));
  if (!r.ok || j.ok === false) throw new Error(j.error || ('HTTP '+r.status));
  return j;
}
function kindClass(kind) { return {device:'k-device', sent:'k-sent', tcp:'k-tcp', at:'k-esp', esp:'k-esp', summary:'k-summary', error:'k-err', cmd:'k-err', info:'k-info'}[kind] || 'k-info'; }
function renderLogs() {
  const box=$('log'); const stick = box.scrollTop + box.clientHeight >= box.scrollHeight - 8;
  box.innerHTML = '';
  for (const l of allLogs) {
    const d=document.createElement('div'); d.className='row '+kindClass(l.kind);
    const t=document.createElement('span'); t.className='t'; t.textContent=l.t; d.appendChild(t);
    d.appendChild(document.createTextNode(l.text)); box.appendChild(d);
  }
  if (stick) box.scrollTop = box.scrollHeight;
}
function setConn(on) { $('dot').className='dot'+(on?' on':''); $('conn').textContent=on?'ESP-01S 已连接，可以在网页上操作':'等待 ESP-01S 连接…（确认设备已 net connect）'; }
function renderStatus(s) {
  if (!s) return;
  $('sUptime').textContent=(s.uptime??'—')+' s';
  $('sScanLogs').textContent=s.scan_logs??'—';
  $('sEventLogs').textContent=s.event_logs??'—';
  $('sFlash').textContent=s.w25q80?'在线 (present)':'未检测到 (absent)';
  $('sAuto').textContent=s.net_auto?'on（掉线自动重连）':'off（手动）';
  $('sServer').textContent=(s.host??'—')+':'+(s.port??'—');
}
function renderScan(s) {
  if (!s) return;
  const peaks=s.peaks||[];
  $('scanMeta').textContent='ts='+s.ts+' s · points='+s.points+' · noise='+s.noise+' · 找到 '+peaks.length+' 个可疑项（新峰/已知异常）。ADC 为相对电平 0–15，不能当 dBm；ts 是设备运行秒数，不是日期。';
  const tb=$('scanTable').querySelector('tbody'); tb.innerHTML='';
  for (const p of peaks) {
    const tr=document.createElement('tr');
    for (const v of [((p.freq_10khz||0)/10).toFixed(1), p.adc, p.score, p.stereo?'是':'否', p.reason===1?'已知异常':'新峰']) { const td=document.createElement('td'); td.textContent=v; tr.appendChild(td); }
    tb.appendChild(tr);
  }
  if (!peaks.length) { const tr=document.createElement('tr'); const td=document.createElement('td'); td.colSpan=5; td.textContent='本轮没有可疑项（no suspicious peak）'; tr.appendChild(td); tb.appendChild(tr); }
  $('scanTable').style.display='table';
}
async function refresh() {
  try {
    const d=await api('/api/state?since='+since);
    since=d.seq;
    if (d.logs && d.logs.length) { allLogs=allLogs.concat(d.logs).slice(-400); renderLogs(); }
    setConn(d.connected);
    if (d.status) renderStatus(d.status);
    if (d.scan) renderScan(d.scan);
  } catch(e) { $('conn').textContent='与本地网页程序的连接断开了：'+e.message; $('dot').className='dot err'; }
}
async function send(cmd, label) {
  try { await api('/api/send', {cmd}); toast('已发送：'+label); }
  catch(e) { toast(e.message); }
}
$('btnStatus').onclick=()=>send('status','查询状态');
$('btnScan').onclick=()=>send('scan','开始扫描（约30秒后出结果）');
$('btnReboot').onclick=()=>{ if(confirm('确定重启 STM32 设备吗？')) send('reboot','重启设备'); };
$('btnRaw').onclick=()=>{ const text=$('rawText').value.trim(); if(!text){toast('请先输入内容');return;} api('/api/send',{cmd:'raw',text}).then(()=>toast('已发送原始文本')).catch(e=>toast(e.message)); };
$('btnClear').onclick=async()=>{ try{ await api('/api/clear',{}); allLogs=[]; renderLogs(); }catch(e){toast(e.message);} };
refresh(); setInterval(refresh, 700);
</script>
</body>
</html>
"""


class WebMonitor(Monitor):
    """在原有 TCP 监测器上增加线程安全的日志/状态缓存，供网页读取。"""

    def __init__(self, host: str, port: int) -> None:
        self._logs = deque(maxlen=500)
        self._seq = 0
        self._lock = threading.Lock()
        self._latest_status = None
        self._latest_scan = None
        super().__init__(host, port)
        # Monitor 内部统一通过 self._log(message) 输出；替换为实例方法后可同时缓存。
        self._log = self._capture

    def _capture(self, message: str) -> None:
        print(message, flush=True)
        kind = "info"
        text = message
        for prefix, k in (("[device] ", "device"), ("[sent] ", "sent"),
                          ("[summary] ", "summary"), ("[esp-at] ", "esp"), ("[at] ", "at"),
                          ("[tcp] ", "tcp"), ("[cmd] ", "error"), ("[info] ", "info")):
            if message.startswith(prefix):
                kind, text = k, message[len(prefix):]
                break
        if kind == "device":
            try:
                obj = json.loads(text)
                if isinstance(obj, dict):
                    with self._lock:
                        if obj.get("type") == "status":
                            self._latest_status = obj
                        elif obj.get("type") == "scan":
                            self._latest_scan = obj
            except (ValueError, TypeError):
                pass
        with self._lock:
            self._seq += 1
            self._logs.append({"id": self._seq, "t": time.strftime("%H:%M:%S"),
                               "kind": kind, "text": text})

    def connected(self) -> bool:
        with self.client_lock:
            return self.client is not None

    def snapshot(self, since: int) -> dict:
        with self._lock:
            logs = [x for x in self._logs if x["id"] > since]
            seq = self._seq
            status = self._latest_status
            scan = self._latest_scan
        return {"seq": seq, "logs": logs, "status": status, "scan": scan,
                "connected": self.connected()}

    def clear_logs(self) -> None:
        with self._lock:
            self._logs.clear()


class Handler(BaseHTTPRequestHandler):
    monitor = None  # 由 main 绑定
    server_version = "FMMonitorWeb/1.0"

    def log_message(self, fmt: str, *args) -> None:  # 保持终端整洁
        pass

    def _json(self, obj: dict, code: int = 200) -> None:
        data = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self) -> None:
        url = urlparse(self.path)
        if url.path in ("/", "/index.html"):
            data = INDEX_HTML.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        elif url.path == "/api/state":
            try:
                since = int(parse_qs(url.query).get("since", ["0"])[0])
            except ValueError:
                since = 0
            self._json(self.monitor.snapshot(max(0, since)))
        elif url.path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
        else:
            self._json({"error": "not found"}, 404)

    def do_POST(self) -> None:
        url = urlparse(self.path)
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            length = 0
        if length > 4096:
            self._json({"ok": False, "error": "request too large"}, 413)
            return
        try:
            body = json.loads(self.rfile.read(length).decode("utf-8")) if length else {}
        except (ValueError, UnicodeDecodeError):
            self._json({"ok": False, "error": "请求不是合法 JSON"}, 400)
            return
        if not isinstance(body, dict):
            self._json({"ok": False, "error": "请求格式不正确"}, 400)
            return
        if url.path == "/api/clear":
            self.monitor.clear_logs()
            self._json({"ok": True})
            return
        if url.path != "/api/send":
            self._json({"ok": False, "error": "not found"}, 404)
            return
        cmd = body.get("cmd")
        if cmd in ("status", "scan", "reboot"):
            payload = json.dumps({"cmd": cmd}, separators=(",", ":"))
        elif cmd == "raw":
            payload = str(body.get("text", "")).strip()
            if not payload:
                self._json({"ok": False, "error": "原始内容为空"}, 400)
                return
            if any(ch in payload for ch in ("\r", "\n")):
                self._json({"ok": False, "error": "一次只能发送一行"}, 400)
                return
            if len(payload.encode("utf-8")) > 512:
                self._json({"ok": False, "error": "一行最多 512 字节"}, 400)
                return
        else:
            self._json({"ok": False, "error": "未知操作"}, 400)
            return
        if not self.monitor.connected():
            self._json({"ok": False, "error": "ESP-01S 尚未连接：先在串口执行 net status 检查，确认显示 connected"}, 409)
            return
        self.monitor.send_text(payload)
        self._json({"ok": True, "sent": payload})


class WebHTTPServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main() -> int:
    parser = argparse.ArgumentParser(description="FM_Monitor 本地网页监测端（TCP 5000 + HTTP 8080）")
    parser.add_argument("--host", default="0.0.0.0", help="ESP 连接监听地址（默认所有网卡）")
    parser.add_argument("--port", type=int, default=5000, help="ESP 连接的 TCP 端口（默认 5000）")
    parser.add_argument("--web-host", default="127.0.0.1", help="网页 HTTP 监听地址（默认仅本机 127.0.0.1）")
    parser.add_argument("--web-port", type=int, default=8080, help="网页 HTTP 端口（默认 8080）")
    parser.add_argument("--open", action="store_true", help="启动后自动打开默认浏览器")
    args = parser.parse_args()

    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except (AttributeError, ValueError):
        pass

    try:
        monitor = WebMonitor(args.host, args.port)
    except OSError as exc:
        print(f"cannot listen for ESP on {args.host}:{args.port}: {exc}", file=sys.stderr)
        return 1

    Handler.monitor = monitor
    try:
        httpd = WebHTTPServer((args.web_host, args.web_port), Handler)
    except OSError as exc:
        monitor.close()
        print(f"cannot start web page on {args.web_host}:{args.web_port}: {exc}", file=sys.stderr)
        return 1

    worker = threading.Thread(target=monitor.serve, name="tcp-server", daemon=True)
    worker.start()
    url = f"http://127.0.0.1:{args.web_port}" if args.web_host in ("127.0.0.1", "0.0.0.0") else f"http://{args.web_host}:{args.web_port}"
    print(f"[web] open in browser: {url}", flush=True)
    print(f"[web] waiting for ESP-01S on TCP {args.host}:{args.port}; Ctrl+C to stop", flush=True)
    if args.open:
        threading.Timer(0.5, lambda: webbrowser.open(url)).start()
    try:
        httpd.serve_forever(poll_interval=0.25)
    except KeyboardInterrupt:
        pass
    finally:
        monitor.close()
        httpd.server_close()
        print("stopped", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
