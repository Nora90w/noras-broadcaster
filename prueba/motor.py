"""Cliente mínimo del motor, para las pruebas."""
import json, os, queue, subprocess, threading, time

class Motor:
    def __init__(self, exe, root, config, env=None):
        lib = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(exe))), "lib")  # las bibliotecas de FFmpeg, como las encuentra la app
        if os.path.isdir(lib): env = {**(env or os.environ), "LD_LIBRARY_PATH": lib}
        self.p = subprocess.Popen([exe, root, config], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env, encoding="utf-8",
            cwd=os.path.dirname(exe) if os.name == "nt" else None)  # en Windows, las bibliotecas van junto al motor
        self.events, self.replies, self.n = [], queue.Queue(), 0
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            d = json.loads(line)
            self.events.append(d) if "ev" in d else self.replies.put(d)

    def __call__(self, orden, **k):
        self.n += 1
        self.p.stdin.write(json.dumps({"id": self.n, "orden": orden, **k}) + "\n")
        self.p.stdin.flush()
        r = self._reply()
        assert r["id"] == self.n, r
        if "error" in r:
            raise RuntimeError(r["error"])
        return r

    def _reply(self):
        for _ in range(160):
            try: return self.replies.get(timeout=0.25)
            except queue.Empty:
                if self.p.poll() is not None: raise RuntimeError("el motor se cerró")
        raise TimeoutError()

    def wait(self, name, test=lambda e: True, limit=20):
        t = time.time()
        while time.time() - t < limit:
            for e in list(self.events):
                if e["ev"] == name and test(e):
                    return e
            time.sleep(0.05)
        raise TimeoutError(name + " " + str(self.events[-6:]))

    def close(self):
        self.p.stdin.close()
        return self.p.wait(30)
