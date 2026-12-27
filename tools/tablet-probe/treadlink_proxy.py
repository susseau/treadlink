"""Passes the requests of the trial page on to the TreadLink API, which has no CORS headers."""
import http.client
import re
from collections import namedtuple

ALLOWED_REQUEST = re.compile(r"GET /api/(status|log(\?after=[0-9]{1,10})?)|POST /api/control")
# The buffer of handler_control in the firmware
MAX_CONTROL_BYTES = 127
TIMEOUT_S = 3

ProxyRequest = namedtuple("ProxyRequest", "method path body")
ProxyReply = namedtuple("ProxyReply", "status body")


class TreadLinkUnreachable(Exception):
    pass


def is_allowed(method, path):
    return ALLOWED_REQUEST.fullmatch(f"{method} {path}") is not None


# Never repeats a request: a repeated command could undo a later one
def forward(treadlink, request):
    try:
        conn = http.client.HTTPConnection(treadlink, timeout=TIMEOUT_S)
        try:
            conn.request(request.method, request.path, request.body or None)
            response = conn.getresponse()
            return ProxyReply(response.status, response.read())
        finally:
            conn.close()
    except (OSError, http.client.HTTPException) as error:
        raise TreadLinkUnreachable(
            f"TreadLink ({treadlink}) nie odpowiada na {request.method} {request.path}: {error}"
        ) from error
