"""Codex-O-Meter: local account quota to USB serial. Python 3.10+."""
import argparse
import json
import os
import queue
import shutil
import subprocess
import threading
import time
from pathlib import Path


def command(override=None):
    binary = override or (shutil.which('codex.cmd') if os.name == 'nt' else None) or shutil.which('codex')
    if not binary:
        raise RuntimeError('Codex CLI nao encontrado. Instale e execute codex login.')
    p = Path(binary)
    if os.name == 'nt' and p.suffix.lower() in ('.cmd', '.bat'):
        js = p.parent / 'node_modules' / '@openai' / 'codex' / 'bin' / 'codex.js'
        node = shutil.which('node.exe') or shutil.which('node')
        if js.is_file() and node:
            return [node, str(js), 'app-server']
        raise RuntimeError('Shim npm nao reconhecido. Use --codex com o caminho do codex.exe nativo.')
    return [str(p), 'app-server']


class Codex:
    def __init__(self, override=None):
        self.q = queue.Queue()
        self.proc = subprocess.Popen(command(override), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL, text=True, encoding='utf-8', errors='replace', bufsize=1,
            creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        threading.Thread(target=self.reader, daemon=True).start()
        try:
            self.request(0, 'initialize', {'clientInfo': {'name': 'codexmeter', 'title': 'Codex-O-Meter', 'version': '0.6.1'}})
            self.send({'method': 'initialized', 'params': {}})
        except BaseException:
            self.close()
            raise

    def reader(self):
        for line in self.proc.stdout:
            try:
                msg = json.loads(line)
                if isinstance(msg, dict):
                    self.q.put(msg)
            except ValueError:
                continue
        self.q.put(None)

    def send(self, msg):
        self.proc.stdin.write(json.dumps(msg) + '\n')
        self.proc.stdin.flush()

    def request(self, ident, method, params=None):
        msg = {'id': ident, 'method': method}
        if params is not None:
            msg['params'] = params
        self.send(msg)
        end = time.monotonic() + 30
        while True:
            try:
                reply = self.q.get(timeout=max(0, end - time.monotonic()))
            except queue.Empty:
                raise RuntimeError('Tempo limite de resposta do Codex') from None
            if reply is None:
                raise RuntimeError('Codex App Server encerrou')
            if reply.get('method') and 'id' in reply:
                self.send({'id': reply['id'], 'error': {'code': -32601, 'message': 'Method not supported'}})
                continue
            if reply.get('id') != ident:
                continue
            if 'error' in reply:
                raise RuntimeError('Consulta recusada pelo Codex; confira login e versao da CLI.')
            return reply['result']

    def close(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.proc.stdin.close()
        self.proc.stdout.close()


def normalize(result, now=None):
    now = time.time() if now is None else now
    buckets = result.get('rateLimitsByLimitId') or {}
    limits = buckets.get('codex') or result.get('rateLimits') or {}
    if limits.get('limitId') not in (None, 'codex'):
        raise RuntimeError('Limite principal do Codex nao encontrado')
    def window(x):
        if not isinstance(x, dict) or not isinstance(x.get('usedPercent'), (int, float)):
            return None
        reset = x.get('resetsAt')
        return {'remaining': round(max(0, min(100, 100-x['usedPercent'])), 1),
                'minutes': x.get('windowDurationMins'),
                'reset': max(0, int(reset-now)) if isinstance(reset, (int, float)) else None}
    primary, secondary = window(limits.get('primary')), window(limits.get('secondary'))
    if primary is None and secondary is None:
        raise RuntimeError('Nenhum limite disponivel; verifique a autenticacao ChatGPT.')
    return {'v': 1, 'status': 'ok', 'primary': primary, 'secondary': secondary, 'interval': 60}


def demo():
    return {'v': 1, 'status': 'demo', 'primary': {'remaining': 78, 'minutes': 300, 'reset': 9780},
            'secondary': {'remaining': 34, 'minutes': 10080, 'reset': 310860}, 'interval': 60}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--port', help='Porta COM, por exemplo COM5')
    ap.add_argument('--list', action='store_true', help='Lista portas seriais')
    ap.add_argument('--once', action='store_true', help='Consulta unica, sem ESP32')
    ap.add_argument('--demo', action='store_true', help='Valores ficticios, sem Codex')
    ap.add_argument('--codex', help='Caminho explicito do executavel Codex')
    ap.add_argument('--interval', type=int, default=60, help='Intervalo em segundos (minimo 15)')
    args = ap.parse_args()
    if args.interval < 15:
        ap.error('intervalo minimo: 15')
    if args.list:
        from serial.tools import list_ports
        for p in list_ports.comports():
            print(f'{p.device}: {p.description}')
        return
    if not args.once and not args.port:
        ap.error('informe --port COMx ou use --list / --once')
    if not args.once:
        import serial
    client, link = None, None
    ident = 0
    try:
        while True:
            try:
                if args.demo:
                    data = demo()
                else:
                    if client is None:
                        client = Codex(args.codex)
                    ident += 1
                    data = normalize(client.request(ident, 'account/rateLimits/read'))
                data['interval'] = args.interval
            except Exception as e:
                print('Codex:', e, flush=True)
                if client:
                    client.close()
                    client = None
                data = {'v': 1, 'status': 'error', 'interval': args.interval}
            if args.once:
                print(json.dumps(data, indent=2))
                return 0 if data['status'] != 'error' else 1
            try:
                if link is None:
                    link = serial.Serial(args.port, 115200, timeout=1, write_timeout=2)
                    link.dtr = False
                    link.rts = False
                    time.sleep(2)
                link.write((json.dumps(data, separators=(',', ':')) + '\n').encode('ascii'))
                print(time.strftime('%H:%M:%S'), args.port, data['status'], flush=True)
            except (serial.SerialException, OSError) as e:
                print('USB:', e, flush=True)
                if link:
                    link.close()
                link = None
            time.sleep(args.interval)
    except KeyboardInterrupt:
        pass
    finally:
        if link:
            link.close()
        if client:
            client.close()

if __name__ == '__main__':
    raise SystemExit(main())
