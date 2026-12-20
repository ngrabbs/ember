"""Read-only host bindings for Engineering A health reports."""
import ctypes as ct
from functools import lru_cache
from pathlib import Path
import subprocess
import tempfile


@lru_cache(maxsize=1)
def validators():
    here = Path(__file__).resolve().parent
    ea = here.parents[1] / 'engineering_a'
    with tempfile.TemporaryDirectory() as tmp:
        library = Path(tmp) / 'health.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-DIHU_ENGINEERING_A', '-I', ea, '-I', here.parents[2]/'comms_transport',
                        here/'health.c', ea/'eps_health.c', '-o', library], check=True)
        c = ct.CDLL(str(library))
    c.check_radio.argtypes = [ct.c_char_p, ct.c_size_t]
    c.check_payload.argtypes = [ct.c_char_p, ct.c_size_t, ct.c_uint32]
    c.eps_bytes.restype = ct.c_size_t
    c.check_eps.argtypes = [ct.c_void_p, ct.c_char_p, ct.c_size_t, ct.c_int,
                            ct.c_uint32, ct.c_uint32, ct.POINTER(ct.c_uint32)]
    return c


class EPSReports:
    """Keep the D08 source counters across same-boot reconnections."""
    def __init__(self):
        self.state = ct.create_string_buffer(validators().eps_bytes())
        self.last = {}

    def observe(self, data, new_identity, start, end, flag):
        values = (ct.c_uint32 * 7)()
        result = validators().check_eps(self.state, data, len(data), new_identity,
                                        start // 1000, end // 1000, values)
        if data[3] & 8 or data[2] != 4:
            flag('eps_status_or_command_high')
            return False
        if result < 0:
            flag('bad_eps_status' if result == -1 else 'eps_controller_sequence')
            return False
        labels = ('unavailable', 'valid', 'unqualified', 'stale', 'read_error')
        self.last = dict(baseline=not result, pack_age_ms=values[5], charger_age_ms=values[6])
        for i, name in enumerate(('controller', 'pack', 'charger')):
            quality = self.last[name] = labels[values[i]]
            if result and quality != 'valid':
                flag(f'eps_{name}_{quality}')
        if values[3]:
            flag('eps_pack_conflict')
        if values[4]:
            flag('eps_charger_conflict')
        return True
