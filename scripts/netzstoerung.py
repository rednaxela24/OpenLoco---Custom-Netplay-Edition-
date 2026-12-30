"""Bad network line between client and host on one computer, for selbsttest.ps1 -Stoerung.

    python netzstoerung.py LISTEN HOST_PORT LOSS% DELAY_ms JITTER_ms DOUBLED% SECONDS STATS_FILE

Passes UDP packets on and loses, delays and doubles some of them. Because of the jitter they
overtake each other, as on the internet. The seed is fixed; timing still differs per run.
"""
import heapq
import random
import select
import socket
import sys
import time

listen, host_port = int(sys.argv[1]), int(sys.argv[2])
loss, delay, jitter, doubled, seconds = (float(x) for x in sys.argv[3:8])
stats_file = sys.argv[8]
random.seed(7)

to_client = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
to_client.bind(("127.0.0.1", listen))
to_host = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
to_host.bind(("127.0.0.1", 0))
for s in (to_client, to_host):
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)

client, queue, number = None, [], 0
stats = dict(client_to_host=0, host_to_client=0, lost=0, doubled=0)
end, next_stats = time.time() + seconds, 0
while time.time() < end:
    now = time.time()
    wait = max(0, min(0.5, queue[0][0] - now)) if queue else 0.5
    for s in select.select([to_client, to_host], [], [], wait)[0]:
        try:
            data, sender = s.recvfrom(65535)
        except OSError:  # Windows reports a closed peer here
            continue
        up = s is to_client
        if up:
            client = sender
        stats["client_to_host" if up else "host_to_client"] += 1
        if random.random() * 100 < loss:
            stats["lost"] += 1
            continue
        for copy in range(2 if random.random() * 100 < doubled else 1):
            stats["doubled"] += copy
            number += 1
            extra = random.random() * jitter * (4 if random.random() < 0.02 else 1)  # a rare spike
            heapq.heappush(queue, (time.time() + (delay + extra) / 1000, number, up, data))
    now = time.time()
    while queue and queue[0][0] <= now:
        _, _, up, data = heapq.heappop(queue)
        try:
            if up:
                to_host.sendto(data, ("127.0.0.1", host_port))
            elif client:
                to_client.sendto(data, client)
        except OSError:
            pass
    if now >= next_stats:
        next_stats = now + 5
        with open(stats_file, "w") as f:
            f.write(str(stats))
