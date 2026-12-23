#include "http_body.h"

// httpd_req_recv waits recv_wait_timeout (5 s) per try; a longer stall gives the body up
#define MAX_RECV_TIMEOUTS 3

bool http_body_receive(httpd_req_t *req, char *buf, size_t buf_size)
{
    if (req->content_len == 0 || req->content_len >= buf_size) return false;

    size_t received = 0;
    int timeouts = 0;
    while (received < req->content_len) {
        int length = httpd_req_recv(req, buf + received, req->content_len - received);
        if (length == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= MAX_RECV_TIMEOUTS) continue;
        if (length <= 0) return false;

        received += (size_t)length;
        timeouts = 0;
    }
    buf[received] = '\0';
    return true;
}
