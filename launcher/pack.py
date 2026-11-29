#!/usr/bin/env python3
"""pack.py LAUNCHER BROWSER OUT : appends the browser to the launcher, plus a 32-byte trailer."""
import hashlib, struct, sys, os
launcher, browser, out = sys.argv[1:4]
payload = open(browser, 'rb').read()
build = hashlib.sha256(payload).hexdigest()[:16].encode()
with open(out, 'wb') as f:
    f.write(open(launcher, 'rb').read())
    f.write(payload)
    f.write(build + struct.pack('<Q', len(payload)) + b'WISDOMPK')
os.chmod(out, 0o755)
