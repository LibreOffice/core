#!/usr/bin/env python3
# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

"""Upload Breakpad symbols to the crash report server.

  CRASHREPORT_TOKEN=... upload-symbols.py --product coda --platform Windows \\
      --version 2604.7.123.0 symbols.zip

The token (an API token with the symbols scope) comes from the environment,
so that it does not show in command lines and logs. The archive is the
symbols.zip of make-symbols-windows.py: <pdb>/<id>/<name>.sym. Standard
library only, and the archive is streamed, not read into memory.
"""

import argparse
import http.client
import os
import sys
import uuid
from urllib.parse import urlsplit

DEFAULT_URL = 'https://support.collaboraoffice.com/crashreport/'


def upload(url, token, archive, fields):
    boundary = uuid.uuid4().hex
    head = b''.join(
        b'--%s\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n'
        % (boundary.encode(), name.encode(), str(value).encode())
        for name, value in fields.items())
    head += (b'--%s\r\nContent-Disposition: form-data; name="symbols"; filename="symbols.zip"\r\n'
             b'Content-Type: application/zip\r\n\r\n' % boundary.encode())
    tail = b'\r\n--%s--\r\n' % boundary.encode()

    parts = urlsplit(url)
    connection_class = http.client.HTTPSConnection if parts.scheme == 'https' else http.client.HTTPConnection
    connection = connection_class(parts.netloc, timeout=3600)
    connection.putrequest('POST', parts.path or '/')
    connection.putheader('Authorization', 'Bearer ' + token)
    connection.putheader('Content-Type', 'multipart/form-data; boundary=' + boundary)
    connection.putheader('Content-Length', str(len(head) + os.path.getsize(archive) + len(tail)))
    connection.endheaders()
    connection.send(head)
    with open(archive, 'rb') as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            connection.send(chunk)
    connection.send(tail)
    response = connection.getresponse()
    text = response.read().decode('utf-8', 'replace')
    connection.close()
    return response.status, text


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('archive', help='symbols.zip')
    parser.add_argument('--product', required=True, choices=('coda', 'classic', 'online', 'cib'))
    parser.add_argument('--platform', required=True, help='e.g. Windows')
    parser.add_argument('--version', required=True, help='the version crashes report, e.g. the package version')
    parser.add_argument('--url', default=os.environ.get('CRASHREPORT_URL', DEFAULT_URL),
                        help='crash report server, default ' + DEFAULT_URL)
    args = parser.parse_args()

    token = os.environ.get('CRASHREPORT_TOKEN')
    if not token:
        sys.exit('CRASHREPORT_TOKEN is not set')

    url = args.url.rstrip('/') + '/upload/'
    status, text = upload(url, token, args.archive,
                          {'product': args.product, 'platform': args.platform, 'version': args.version})
    if 200 <= status < 300:
        print('Symbols uploaded to %s' % url)
    else:
        print(text[:2000])
        sys.exit('symbol upload to %s failed: HTTP %d' % (url, status))


if __name__ == '__main__':
    main()

# vim: set shiftwidth=4 softtabstop=4 expandtab:
