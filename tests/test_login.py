"""Logging in against small local servers: passwords with accents and errors
that say which server and which step failed."""
import base64
import contextlib
import importlib.util
import socket
import threading
import unittest
from pathlib import Path
from unittest import mock

spec = importlib.util.spec_from_file_location('mail_backend_login', Path(__file__).parents[1] / 'backend' / 'backend.py')
backend = importlib.util.module_from_spec(spec)
spec.loader.exec_module(backend)

USER, PASSWORD = 'ana@exemplo.org', 'maçã"\\é1'


def serve(handler):
    listener = socket.create_server(('127.0.0.1', 0))
    seen = []

    def run():
        with contextlib.suppress(OSError):
            conn, _ = listener.accept()
            with conn, conn.makefile('rwb', buffering=0) as f:
                handler(f, seen)
    threading.Thread(target=run, daemon=True).start()
    return listener, listener.getsockname()[1], seen


def imap(answer):
    def handler(f, seen):
        f.write(b'* OK ready\r\n')
        for line in f:
            tag, command = line.split(None, 1)
            seen.append(command.strip())
            name = command.split()[0].upper()
            if name == b'CAPABILITY':
                f.write(b'* CAPABILITY IMAP4rev1 STARTTLS AUTH=LOGIN\r\n' + tag + b' OK done\r\n')
            elif name == b'LOGIN':
                if answer is None:
                    return
                f.write(tag + b' ' + answer + b'\r\n')
            else:
                f.write(tag + b' OK done\r\n')
    return handler


def smtp(mechanisms, accept=True):
    def handler(f, seen):
        f.write(b'220 ready\r\n')
        for line in f:
            seen.append(line.strip())
            name = line.split()[0].upper()
            if name == b'EHLO':
                f.write(b'250-local\r\n250-STARTTLS\r\n250 AUTH ' + mechanisms + b'\r\n')
            elif name == b'AUTH' and b'LOGIN' in line:
                f.write(b'334 UGFzc3dvcmQ6\r\n')
                seen.append(f.readline().strip())
                f.write(b'235 ok\r\n' if accept else b'535 no\r\n')
            elif name == b'AUTH':
                f.write(b'235 ok\r\n' if accept else b'535 no\r\n')
            elif name == b'STARTTLS':
                f.write(b'220 go\r\n')
            else:
                f.write(b'250 ok\r\n')
    return handler


class LoginTest(unittest.TestCase):
    def setUp(self):
        # The TLS step itself is the library's; here it stays in the clear
        for target, name in ((backend.imaplib.IMAP4, 'starttls'), (backend.smtplib.SMTP, 'starttls')):
            patch = mock.patch.object(target, name, lambda *a, **k: None)
            patch.start()
            self.addCleanup(patch.stop)

    def connect(self, opener, handler):
        listener, port, seen = serve(handler)
        self.addCleanup(listener.close)
        a = dict(protocol='imap', username=USER, smtpUsername=USER, incomingHost='127.0.0.1', incomingPort=port,
                 incomingSecurity='starttls', smtpHost='127.0.0.1', smtpPort=port, smtpSecurity='starttls')
        with opener(a, PASSWORD, False):
            pass
        return seen

    def test_imap_password_with_accents(self):
        seen = self.connect(backend.incoming, imap(b'OK in'))
        login = next(x for x in seen if x.startswith(b'LOGIN'))
        self.assertTrue(login.endswith(' "maçã\\"\\\\é1"'.encode()), login)

    def test_smtp_password_with_accents(self):
        seen = self.connect(backend.outgoing, smtp(b'PLAIN LOGIN'))
        sent = next(x for x in seen if x.startswith(b'AUTH PLAIN'))
        self.assertEqual(base64.b64decode(sent.split()[2]).decode(), f'\0{USER}\0{PASSWORD}')
        seen = self.connect(backend.outgoing, smtp(b'LOGIN'))
        at = next(i for i, x in enumerate(seen) if x.startswith(b'AUTH LOGIN'))
        self.assertEqual(base64.b64decode(seen[at + 1]).decode(), PASSWORD)

    def test_errors_say_where(self):
        for opener, handler, refused, words in (
                (backend.incoming, imap(b'NO segredo-do-servidor'), True, ('recebimento', 'usuário ou a senha')),
                (backend.incoming, imap(None), False, ('recebimento', 'encerrou')),
                (backend.outgoing, smtp(b'PLAIN', accept=False), True, ('envio', 'usuário ou a senha'))):
            with self.assertRaises(backend.ConnectError) as caught:
                self.connect(opener, handler)
            text = str(caught.exception)
            self.assertEqual(caught.exception.refused, refused, text)
            for word in words:
                self.assertIn(word, text)
            self.assertNotIn('segredo', text)
            self.assertNotIn(PASSWORD, text)

    def test_closed_port(self):
        with socket.create_server(('127.0.0.1', 0)) as s:
            port = s.getsockname()[1]
        a = dict(protocol='imap', username=USER, incomingHost='127.0.0.1', incomingPort=port, incomingSecurity='starttls')
        with self.assertRaisesRegex(backend.ConnectError, f'127.0.0.1:{port}.*recusou a conexão'):
            with backend.incoming(a, PASSWORD, False):
                pass


if __name__ == '__main__':
    unittest.main()
