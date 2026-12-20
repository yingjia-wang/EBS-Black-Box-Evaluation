import hashlib
import json
import math
import os
import shutil
import signal
import subprocess
import sys
import threading
import time
from contextlib import contextmanager
from datetime import datetime, timezone
from pathlib import Path

ARTIFACT = Path(__file__).resolve().parents[2]
RAW = ARTIFACT / "results/raw"
DATA = ARTIFACT / "results/processed"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(path):
    value = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(block)
    return value.hexdigest()


def write(path, value):
    path = Path(path)
    temporary = path.with_name("." + path.name + ".tmp")
    with temporary.open("w") as stream:
        json.dump(value, stream, indent=2, allow_nan=False)
        stream.write("\n")
        stream.flush()
        os.fsync(stream.fileno())
    temporary.replace(path)


def reset_directory(path, key):
    path = Path(path).absolute()
    require(not path.is_symlink() and path.resolve() == path, "Use a canonical, nonsymlink output path")
    marker = path / ".uc-owned.json"
    if path.exists():
        require(
            path.is_dir() and marker.is_file() and json.loads(marker.read_text()).get("key") == key,
            f"Refusing to overwrite an unrelated directory: {path}",
        )
        for receipt in path.rglob("process.json"):
            process = json.loads(receipt.read_text())
            if process.get("reaped") is False:
                pid = process.get("pid")
                try:
                    os.kill(pid, 0)
                except ProcessLookupError:
                    pass
                else:
                    raise ValueError(
                        f"Previous child {pid} has not exited; stop it before overwriting results"
                    )
        shutil.rmtree(path)
    path.mkdir(parents=True)
    write(marker, dict(key=key))
    return path


def start_output(path, plan, binary):
    key = (
        "test:"
        + plan.get("family", plan.get("dataset", ""))
        + ":"
        + plan.get("device", plan.get("provider", ""))
        + ":"
        + str(plan.get("segment", plan.get("scope", "all")))
    )
    path = Path(path)
    require(
        not path.exists(), f"Output already exists: {path}. Archive it or pass a new --output directory."
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.mkdir()
    write(path / ".uc-owned.json", dict(key=key))
    write(path / "plan.json", plan)
    environment = dict(
        at_utc=datetime.now(timezone.utc).isoformat(),
        platform=sys.platform,
        uname=list(os.uname()),
        binary=str(binary),
        binary_sha256=sha(binary),
    )
    write(path / "environment.json", environment)
    return path


@contextmanager
def file_lock(path):
    import fcntl

    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a") as stream:
        fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


@contextmanager
def target_lock(path):
    import fcntl

    with Path(path).open("rb") as stream:
        fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def run_process(argv, output, timeout, cwd=None, env=None):
    require(timeout > 0, "Execution deadline exhausted")
    argv = list(map(str, argv))
    output = Path(output)
    write(output / "command.json", argv)
    started = time.monotonic()
    process = None
    previous = {}
    pending_signal = None

    def stop(signum, frame):
        nonlocal pending_signal
        pending_signal = signum
        if process is not None:
            raise SystemExit(128 + signum)

    if threading.current_thread() is threading.main_thread():
        for signum in (signal.SIGINT, signal.SIGTERM):
            previous[signum] = signal.signal(signum, stop)
    try:
        with (output / "stdout.log").open("wb") as stdout, (output / "stderr.log").open("wb") as stderr:
            process = subprocess.Popen(
                argv,
                stdin=subprocess.DEVNULL,
                stdout=stdout,
                stderr=stderr,
                start_new_session=True,
                cwd=cwd,
                env=env,
            )
            if pending_signal is not None:
                raise SystemExit(128 + pending_signal)
            write(output / "process.json", dict(status="running", pid=process.pid, reaped=False))
            code = process.wait(timeout=timeout)
        write(
            output / "process.json",
            dict(
                status="exited",
                pid=process.pid,
                exit_code=code,
                reaped=True,
                seconds=time.monotonic() - started,
            ),
        )
        require(code == 0, f"Benchmark exited {code}; see {output / 'stderr.log'}")
    except BaseException:
        for signum in previous:
            signal.signal(signum, signal.SIG_IGN)
        if process is not None:
            if process.poll() is None:
                for signum in (signal.SIGTERM, signal.SIGKILL):
                    try:
                        os.killpg(process.pid, signum)
                    except ProcessLookupError:
                        pass
                    try:
                        process.wait(timeout=5)
                        break
                    except subprocess.TimeoutExpired:
                        continue
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
            write(
                output / "process.json",
                dict(
                    status="interrupted",
                    pid=process.pid,
                    exit_code=process.returncode,
                    reaped=process.poll() is not None,
                    seconds=time.monotonic() - started,
                ),
            )
        raise
    finally:
        for signum, handler in previous.items():
            signal.signal(signum, handler)


def finite(value):
    return (
        isinstance(value, (int, float))
        and not isinstance(value, bool)
        and math.isfinite(value)
        and value >= 0
    )
