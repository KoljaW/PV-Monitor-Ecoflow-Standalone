#!/usr/bin/env python3
"""Erzeugt eine Test-Nachricht im Format der EcoFlow-App-MQTT-Nutzlast (Stream).

WICHTIG: Das ist KEINE echte Mitschnitt-Nachricht. Die Zahlenwerte stammen aus
den dekodierten Stream-Ultra-Beispieldaten des ioBroker-Adapters
(foxthefox/ioBroker.ecoflow-mqtt, test/data2/stream_ultra.json, MIT-Lizenz) und
werden hier mit den bekannten Feldnummern wieder in Protobuf verpackt und wie
vom Gerät XOR-verschleiert. Echte, anonymisierte Mitschnitte erzeugt
tools/phase0/ecoflow_probe.py (--capture); sie ersetzen diese Datei.

Ausgabe: test/native/fixtures/stream_fixture.h
"""
import struct, sys, os

def varint(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)

def key(num, wt):
    return varint((num << 3) | wt)

def f_float(num, v):
    return key(num, 5) + struct.pack('<f', v)

def f_varint(num, v):
    return key(num, 0) + varint(v)

def f_bytes(num, b):
    return key(num, 2) + varint(len(b)) + b

def f_str(num, s):
    return f_bytes(num, s.encode())

# Werte aus ioBroker test/data2/stream_ultra.json (DisplayPropertyUpload)
display = b''.join([
    f_float(70, 72.06526184082031),   # powGetPv2
    f_float(242, 8.0),                # bmsBattSoc
    f_float(262, 8.0),                # cmsBattSoc
    f_varint(282, 2),                 # cmsChgDsgState (2 = lädt)
    f_float(361, 0.0),                # powGetPv
    f_float(515, 0.0),                # powGetSysGrid
    f_float(516, 111.275390625),      # powGetSysLoad
    f_float(517, 142.0),              # powGetPvSum
    f_float(518, 30.724609375),       # powGetBpCms
    f_float(616, 108.275390625),      # gridConnectionPower
    f_varint(758, 1),                 # gridSysDeviceCnt
    f_bytes(785, f_varint(1, 1) + f_varint(2, 1) + f_str(3, 'BK21ZANONYMOUS1')),  # cloudMeter (verschachtelt, wird übersprungen)
    f_varint(990, 1),                 # distributedDeviceStatus MASTER
    f_float(992, 108.275390625),      # sysGridConnectionPower
    f_float(996, 71.3411865234375),   # powGetPv3
    f_float(997, 0.0),                # powGetPv4
    f_float(1210, 0.0),               # powGetSchuko1
    f_float(1211, 0.0),               # powGetSchuko2
    f_varint(9999, 7),                # unbekanntes Feld -> muss ignoriert werden
])

def frame(pdata, cmd_func, cmd_id, seq, enc=1, src=2):
    k = seq & 0xFF
    enc_pdata = bytes(b ^ k for b in pdata) if (enc == 1 and src != 32) else pdata
    h = b''.join([
        f_bytes(1, enc_pdata), f_varint(2, src), f_varint(3, 32), f_varint(4, 1), f_varint(5, 1),
        f_varint(6, enc), f_varint(7, 3), f_varint(8, cmd_func), f_varint(9, cmd_id),
        f_varint(10, len(pdata)), f_varint(14, seq), f_varint(15, 58), f_varint(16, 3), f_varint(17, 1),
        f_str(25, 'BK11ZANONYMOUS1'),
    ])
    return f_bytes(1, h)

seq = 1234567893  # & 0xFF = 0x95
msg_display = frame(display, 254, 21, seq)
bms = f_varint(1, 0) + f_varint(6, 9) + f_varint(7, 18859)
msg_two = frame(display, 254, 21, seq) + frame(bms, 32, 50, 77, enc=0)
msg_unknown = frame(b'\x08\x01', 12, 99, 5)

def c_array(name, b):
    body = ', '.join(f'0x{x:02x}' for x in b)
    return f'static const uint8_t {name}[] = {{{body}}};\n'

out = os.path.join(os.path.dirname(__file__), '..', '..', 'test', 'native', 'fixtures', 'stream_fixture.h')
with open(out, 'w') as f:
    f.write('// Automatisch erzeugt von tools/fixtures/make_stream_fixture.py - nicht von Hand ändern.\n')
    f.write('// Re-enkodierte Referenzwerte (ioBroker, MIT), KEIN echter Mitschnitt.\n#pragma once\n#include <cstdint>\n')
    f.write(c_array('kStreamDisplayXor', msg_display))
    f.write(c_array('kStreamTwoFrames', msg_two))
    f.write(c_array('kStreamUnknownCmd', msg_unknown))
print('geschrieben:', os.path.normpath(out), len(msg_display), 'Bytes')
