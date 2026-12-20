"""Exercise the compiled Qt application through a POSIX virtual COM pair."""
import csv
from pathlib import Path
import json
import os
import select
import subprocess
import sys
import tempfile
import time

if os.name != 'posix':
    print('SKIP: virtual COM test uses a POSIX pseudo-terminal')
    sys.exit(0)
import pty
import termios

with tempfile.TemporaryDirectory() as folder:
    master, slave = pty.openpty()
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen', XDG_DATA_HOME=folder)
    process = subprocess.Popen([sys.argv[1], '--port', os.ttyname(slave)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    buffer = bytearray()
    def receive(predicate, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if b'\n' in buffer:
                line, _, rest = buffer.partition(b'\n')
                buffer[:] = rest
                message = json.loads(line)
                if predicate(message):
                    return message
            elif select.select([master], [], [], .05)[0]:
                buffer.extend(os.read(master, 4096))
        raise AssertionError('Expected UART response not received')
    def state(status):
        return receive(lambda m:m['type']=='state' and m['data']['status']==status)['data']
    def command(payload):
        os.write(master, json.dumps(payload).encode()+b'\n')
    try:
        state('idle')
        assert termios.tcgetattr(slave)[4:6] == [termios.B57600,termios.B57600]
        os.write(master,b'{"event":"set_')
        time.sleep(.1)
        os.write(master,b'duration","seconds":900}\r\n')
        assert state('ready')['remaining_ms']==900000
        command({'event':'start_pause'}); state('running')
        command({'event':'pause'}); paused=state('paused')['remaining_ms']
        command({'event':'extend','seconds':60})
        assert state('paused')['remaining_ms']==paused+60000
        command({'event':'subtract'})
        assert state('paused')['remaining_ms']==paused
        command({'event':'subtract','seconds':30})
        assert state('paused')['remaining_ms']==paused-30000
        command({'event':'subtract','seconds':-60})
        receive(lambda m:m.get('code')=='invalid_seconds')
        command({'event':'resume'}); state('running')
        command({'event':'reset'})
        assert state('ready')['remaining_ms']==900000
        os.write(master,b'x'*513+b'\n{bad}\n')
        receive(lambda m:m.get('code')=='frame_too_long')
        receive(lambda m:m.get('code')=='invalid_json')
        command({'event':'stop'})
        cleared=state('idle')
        assert cleared['phase']=='waiting' and cleared['duration_ms']==0 and cleared['remaining_ms']==0
        assert cleared['deadline_utc_ms'] is None and cleared['warnings_fired_seconds']==[]
        version=cleared['version']
        command({'event':'stop','seconds':1})
        receive(lambda m:m.get('code')=='invalid_command')
        command({'event':'start'});receive(lambda m:m.get('code')=='invalid_state')
        command({'event':'fullscreen'})
        assert state('idle')['version']==version
        command({'event':'fullscreen'})
        assert state('idle')['version']==version
        command({'event':'fullscreen','extra':True});receive(lambda m:m.get('code')=='invalid_command')
        command({'event':'stop'})
        assert state('idle')['version']==version+1
        command({'event':'set_duration','seconds':1}); state('ready')
        command({'event':'start'}); state('running')
        receive(lambda m:m['type']=='expired')
        assert state('expired')['remaining_ms']<=0
        command({'event':'pause'}); overtime=state('paused')['remaining_ms']
        assert overtime<=0
        command({'event':'get_state'}); assert state('paused')['remaining_ms']==overtime
        command({'event':'start_pause'}); assert state('expired')['remaining_ms']<=overtime
        time.sleep(30.2) # Qualify one real speech and verify stop logs the pre-clear time.
        command({'event':'stop'}); state('idle')
        files=list(Path(folder).rglob('speeches.csv'))
        assert len(files)==1
        with files[0].open(encoding='utf-8-sig',newline='') as stream:
            rows=list(csv.reader(stream,delimiter=';'))
        assert len(rows)==2 and rows[1][0]=='1'
        minutes, seconds = map(int, rows[1][2].split(':'))
        assert rows[1][1].startswith('−') and minutes*60+seconds>=31
        print('Qt application UART 57600 and CSV journal roundtrip: OK')
    finally:
        process.terminate()
        _, errors = process.communicate(timeout=5)
        os.close(master); os.close(slave)
