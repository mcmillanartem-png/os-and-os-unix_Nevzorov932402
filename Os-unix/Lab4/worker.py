import socket
import time

import redis

r = redis.Redis(host="broker", decode_responses=True)
me = socket.gethostname()
inflight = f"processing:{me}"      # личный список «задача взята, но не завершена»

# Если воркер убили посреди работы, после перезапуска (имя контейнера то же)
# возвращаем его недоделанную задачу обратно в очередь.
while r.lmove(inflight, "tasks", "RIGHT", "RIGHT"):
    pass

while True:
    # Атомарно: задача уходит из tasks в inflight, не пропадая из Redis.
    n = r.blmove("tasks", inflight, 0, "RIGHT", "LEFT")
    time.sleep(1)                  # имитация работы
    # Атомарно (MULTI/EXEC): отдаём результат и снимаем задачу с учёта.
    pipe = r.pipeline(transaction=True)
    pipe.lpush("results", f"{n}^2 = {int(n) ** 2}  (выполнил {me})")
    pipe.lrem(inflight, 1, n)
    pipe.execute()
