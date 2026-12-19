#!/usr/bin/env python3
"""Phase 0: EcoFlow Stream am PC auslesen, dekodieren und mit Shelly/App vergleichen.

Nur LESEN: Das Skript sendet an EcoFlow ausschließlich die Datenanforderung
(latestQuotas), nie Stellbefehle.

Beispiele
  # offizielle Open API (empfohlen)
  python ecoflow_probe.py openapi --sn BK11Z... --access-key AK --secret-key SK
  # App-Zugang (E-Mail/Passwort, MQTT + Protobuf)
  python ecoflow_probe.py app --sn BK11Z... --email ich@example.org
  # zusätzlich Shelly vergleichen und anonymisierte Mitschnitte speichern
  python ecoflow_probe.py app --sn ... --email ... --shelly 192.168.178.50 --capture captures/

Zugangsdaten können auch per Umgebung kommen: EF_EMAIL, EF_PASSWORD, EF_ACCESS_KEY,
EF_SECRET_KEY, SHELLY_PASSWORD. Passwörter werden nie ausgegeben oder gespeichert.
"""
import argparse
import base64
import getpass
import hashlib
import hmac
import json
import os
import random
import re
import struct
import sys
import threading
import time
import uuid

import requests

# --------------------------------------------------------------------------- Feldtabelle
# Gleich wie lib/pvcore/src/ecoflow_proto.cpp (Quellen: HA-Integration Apache-2.0, ioBroker MIT)
DISPLAY_FIELDS = {
    242: ("bmsBattSoc", "f"), 262: ("cmsBattSoc", "f"), 282: ("cmsChgDsgState", "v"),
    361: ("powGetPv", "f"), 70: ("powGetPv2", "f"), 996: ("powGetPv3", "f"), 997: ("powGetPv4", "f"),
    515: ("powGetSysGrid", "f"), 516: ("powGetSysLoad", "f"), 517: ("powGetPvSum", "f"),
    518: ("powGetBpCms", "f"), 602: ("moduleWifiRssi", "f"), 616: ("gridConnectionPower", "f"),
    758: ("gridSysDeviceCnt", "v"), 990: ("distributedDeviceStatus", "v"),
    992: ("sysGridConnectionPower", "f"), 1210: ("powGetSchuko1", "f"), 1211: ("powGetSchuko2", "f"),
    1002: ("powGetSysLoadFromPv", "f"), 1003: ("powGetSysLoadFromBp", "f"), 1004: ("powGetSysLoadFromGrid", "f"),
}
SHOW = ["powGetPvSum", "powGetPv", "powGetPv2", "powGetPv3", "powGetPv4", "cmsBattSoc", "bmsBattSoc",
        "powGetBpCms", "cmsChgDsgState", "gridConnectionPower", "powGetSysGrid", "powGetSysLoad",
        "powGetSchuko1", "powGetSchuko2", "distributedDeviceStatus"]


# --------------------------------------------------------------------------- Protobuf
def read_varint(b, i):
    r = s = 0
    while True:
        if i >= len(b):
            raise ValueError("varint abgeschnitten")
        c = b[i]
        i += 1
        r |= (c & 0x7F) << s
        if not c & 0x80:
            return r, i
        s += 7
        if s > 63:
            raise ValueError("varint zu lang")


def fields(b):
    """Liefert (nummer, wiretyp, wert) - wert: int, bytes oder 4/8-Byte-roh."""
    i = 0
    while i < len(b):
        key, i = read_varint(b, i)
        num, wt = key >> 3, key & 7
        if wt == 0:
            v, i = read_varint(b, i)
        elif wt == 1:
            v, i = b[i:i + 8], i + 8
        elif wt == 2:
            n, i = read_varint(b, i)
            if i + n > len(b):
                raise ValueError("Länge über Ende")
            v, i = b[i:i + n], i + n
        elif wt == 5:
            if i + 4 > len(b):
                raise ValueError("fixed32 abgeschnitten")
            v, i = b[i:i + 4], i + 4
        else:
            raise ValueError(f"Wiretyp {wt} nicht unterstützt")
        yield num, wt, v


def decode_payload(payload):
    """Gibt (werte, info) zurück. info enthält je Rahmen cmd_func/cmd_id/Länge."""
    values, frames = {}, []
    for num, wt, hb in fields(payload):
        if num != 1 or wt != 2:
            continue
        h = {}
        for n, w, v in fields(hb):
            h[n] = v
        pdata = h.get(1, b"")
        src, enc, seq = h.get(2, -1), h.get(6, 0), h.get(14, 0)
        cf, ci = h.get(8, -1), h.get(9, -1)
        if enc == 1 and src != 32:
            k = seq & 0xFF
            pdata = bytes(x ^ k for x in pdata)
        frames.append({"cmd_func": cf, "cmd_id": ci, "len": len(pdata), "src": src, "enc": enc,
                       "code": h.get(22, b"").decode(errors="replace") if isinstance(h.get(22), bytes) else None})
        if cf == 254 and ci == 21:
            for n, w, v in fields(pdata):
                if n in DISPLAY_FIELDS:
                    name, t = DISPLAY_FIELDS[n]
                    if t == "f" and w == 5:
                        f = struct.unpack("<f", v)[0]
                        values[name] = 0.0 if abs(f) < 0.01 else f  # "-0" mit Rauschbit (0x80000001) wie Firmware
                    elif t == "v" and w == 0:
                        values[name] = v
        elif cf == 32 and ci == 50:
            for n, w, v in fields(pdata):
                if n == 6 and w == 0:
                    values["bmsHeartbeatSoc"] = v
    return values, frames


def latest_quotas_request(seq):
    def vf(n, v):
        return enc_varint((n << 3) | 0) + enc_varint(v)
    hdr = vf(2, 32) + vf(3, 32) + vf(14, seq) + enc_varint((23 << 3) | 2) + enc_varint(3) + b"ios"
    return enc_varint((1 << 3) | 2) + enc_varint(len(hdr)) + hdr


def enc_varint(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        out.append(b | (0x80 if v else 0))
        if not v:
            return bytes(out)


SN_RE = re.compile(rb"[A-Z]{2}[0-9A-Z]{10,18}")


def anonymize(payload):
    """Ersetzt Seriennummern (auch in XOR-verschleierten Nutzdaten) längengleich durch 'X'."""
    out = bytearray()
    for num, wt, hb in fields(payload):
        if num != 1 or wt != 2:
            continue
        h = list(fields(hb))
        d = {n: v for n, w, v in h}
        src, enc, seq = d.get(2, -1), d.get(6, 0), d.get(14, 0)
        new = bytearray()
        for n, w, v in h:
            if w == 2:
                if n == 1:
                    k = seq & 0xFF if (enc == 1 and src != 32) else 0
                    plain = bytes(x ^ k for x in v)
                    plain = SN_RE.sub(lambda m: b"X" * len(m.group(0)), plain)
                    v = bytes(x ^ k for x in plain)
                else:
                    v = SN_RE.sub(lambda m: b"X" * len(m.group(0)), v)
                new += enc_varint((n << 3) | 2) + enc_varint(len(v)) + v
            elif w == 0:
                new += enc_varint((n << 3) | 0) + enc_varint(v)
            else:
                new += enc_varint((n << 3) | w) + v
        out += enc_varint((1 << 3) | 2) + enc_varint(len(new)) + new
    return bytes(out)


# --------------------------------------------------------------------------- Shelly
def shelly_power(host, password=None):
    info = requests.get(f"http://{host}/shelly", timeout=3).json()
    if "gen" in info:
        auth = requests.auth.HTTPDigestAuth("admin", password) if password else None
        r = requests.get(f"http://{host}/rpc/EM.GetStatus?id=0", timeout=3, auth=auth)
        r.raise_for_status()
        return r.json()["total_act_power"], f"Gen{info['gen']} {info.get('model', '')}"
    auth = ("admin", password) if password else None
    r = requests.get(f"http://{host}/status", timeout=3, auth=auth)
    r.raise_for_status()
    return r.json()["total_power"], "Gen1 " + info.get("type", "")


# --------------------------------------------------------------------------- Ausgabe
STATE = {"values": {}, "stamp": {}, "lock": threading.Lock()}


def merge(vals):
    now = time.time()
    with STATE["lock"]:
        for k, v in vals.items():
            STATE["values"][k] = v
            STATE["stamp"][k] = now


def print_table(shelly=None):
    now = time.time()
    with STATE["lock"]:
        vals, st = dict(STATE["values"]), dict(STATE["stamp"])
    print("\n" + time.strftime("%H:%M:%S") + "  " + "-" * 52)
    for k in SHOW:
        if k in vals:
            v = vals[k]
            age = now - st[k]
            print(f"  {k:26s} {v:10.1f}   (vor {age:4.0f} s)" if isinstance(v, float) else f"  {k:26s} {v:10d}   (vor {age:4.0f} s)")
    if shelly is not None:
        sw, model = shelly
        print(f"  {'Shelly gesamt (' + model.strip() + ')':26s} {sw:10.1f}   (+ = Bezug)")
        if "gridConnectionPower" in vals:
            print(f"  {'Haus berechnet':26s} {sw + vals['gridConnectionPower']:10.1f}   (Shelly + gridConnectionPower)")
    if vals.get("distributedDeviceStatus") == 2:
        print("  !! Diese Seriennummer ist ein NEBENGERÄT (distributedDeviceStatus = 2). Systemwerte (Sonne, Haus,"
              " Netz, cmsBattSoc) sendet nur das Hauptgerät -> bitte die Seriennummer des anderen Geräts verwenden.")
    if "powGetBpCms" in vals and "cmsChgDsgState" in vals:
        print(f"  -> Akku: Status {vals['cmsChgDsgState']} (2=lädt, 1=entlädt), powGetBpCms {vals['powGetBpCms']:+.0f} W."
              " Bitte mit der App vergleichen: Ist + = laden?")


# --------------------------------------------------------------------------- Open API
def openapi_get(host, ak, sk, path, params):
    nonce = str(random.randint(100000, 999999))
    ts = str(int(time.time() * 1000))
    q = "&".join(f"{k}={params[k]}" for k in sorted(params))
    msg = (q + "&" if q else "") + f"accessKey={ak}&nonce={nonce}&timestamp={ts}"
    sign = hmac.new(sk.encode(), msg.encode(), hashlib.sha256).hexdigest()
    r = requests.get(f"https://{host}/iot-open/sign{path}" + (f"?{q}" if q else ""),
                     headers={"accessKey": ak, "nonce": nonce, "timestamp": ts, "sign": sign}, timeout=10)
    r.raise_for_status()
    return r.json()


def run_openapi(a):
    ak = a.access_key or os.environ.get("EF_ACCESS_KEY") or input("Access Key: ")
    sk = a.secret_key or os.environ.get("EF_SECRET_KEY") or getpass.getpass("Secret Key: ")
    lst = openapi_get(a.host, ak, sk, "/device/list", {})
    if str(lst.get("code")) != "0":
        sys.exit(f"Open API abgelehnt: {lst.get('code')} {lst.get('message')}")
    for d in lst.get("data", []):
        print(f"Gerät {d.get('sn')[:6]}…  online={d.get('online')}  {d.get('productName', '')}")
    while True:
        q = openapi_get(a.host, ak, sk, "/device/quota/all", {"sn": a.sn})
        if str(q.get("code")) != "0":
            print("Fehler:", q.get("code"), q.get("message"))
        else:
            data = q.get("data", {})
            merge({k: (float(v) if isinstance(v, (int, float)) and not isinstance(v, bool) else v)
                   for k, v in data.items() if k in SHOW})
            if a.capture:
                os.makedirs(a.capture, exist_ok=True)
                red = {k: v for k, v in data.items() if not (isinstance(v, str) and SN_RE.fullmatch(v.encode()))}
                with open(os.path.join(a.capture, f"openapi_{int(time.time())}.json"), "w") as f:
                    json.dump(red, f, indent=1)
        print_table(shelly_maybe(a))
        time.sleep(a.interval)


# --------------------------------------------------------------------------- App-Zugang
def run_app(a):
    import paho.mqtt.client as mqtt

    email = a.email or os.environ.get("EF_EMAIL") or input("E-Mail: ")
    pw = os.environ.get("EF_PASSWORD") or getpass.getpass("EcoFlow-Passwort: ")
    r = requests.post(f"https://{a.host}/auth/login", timeout=10, headers={"lang": "en_US"},
                      json={"email": email, "password": base64.b64encode(pw.encode()).decode(),
                            "scene": "IOT_APP", "userType": "ECOFLOW"})
    j = r.json()
    if str(j.get("message", "")).lower() != "success":
        sys.exit(f"Login abgelehnt: Code {j.get('code')} {j.get('message')}")
    token, uid = j["data"]["token"], str(j["data"]["user"]["userId"])
    c = requests.get(f"https://{a.host}/iot-auth/app/certification", params={"userId": uid}, timeout=10,
                     headers={"authorization": f"Bearer {token}", "lang": "en_US"}).json()["data"]
    print(f"MQTT-Server {c['url']}:{c['port']}")
    cid_file = os.path.join(os.path.dirname(__file__), ".client_id")
    cid = open(cid_file).read().strip() if os.path.exists(cid_file) else ""
    if not cid.endswith("_" + uid):  # Client-ID wiederverwenden (EcoFlow begrenzt neue IDs pro Tag)
        cid = f"ANDROID_{str(uuid.uuid4()).upper()}_{uid}"
        with open(cid_file, "w") as f:
            f.write(cid)
    topics = {"data": f"/app/device/property/{a.sn}", "get": f"/app/{uid}/{a.sn}/thing/property/get",
              "reply": f"/app/{uid}/{a.sn}/thing/property/get_reply"}
    cnt = {"n": 0}

    def on_connect(cl, ud, flags, rc, props=None):
        print("MQTT verbunden, rc =", rc)
        cl.subscribe(topics["data"])
        cl.subscribe(topics["reply"])
        cl.publish(topics["get"], latest_quotas_request(random.randint(1, 2**31 - 1)))

    def on_message(cl, ud, msg):
        try:
            vals, frames = decode_payload(msg.payload)
        except ValueError as e:
            print("Unlesbare Nachricht:", e)
            return
        merge(vals)
        if a.verbose:
            print("Rahmen:", frames)
        if a.capture:
            os.makedirs(a.capture, exist_ok=True)
            cnt["n"] += 1
            with open(os.path.join(a.capture, f"app_{int(time.time())}_{cnt['n']}.hex"), "w") as f:
                f.write(anonymize(msg.payload).hex())

    cl = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=cid)
    cl.username_pw_set(c["certificateAccount"], c["certificatePassword"])
    cl.tls_set()  # Zertifikatsprüfung bleibt an
    cl.on_connect, cl.on_message = on_connect, on_message
    cl.connect(c["url"], int(c["port"]), keepalive=60)
    cl.loop_start()
    last_get = time.time()
    while True:
        time.sleep(a.interval)
        print_table(shelly_maybe(a))
        if time.time() - last_get > 60:
            cl.publish(topics["get"], latest_quotas_request(random.randint(1, 2**31 - 1)))
            last_get = time.time()


def shelly_maybe(a):
    if not a.shelly:
        return None
    try:
        return shelly_power(a.shelly, os.environ.get("SHELLY_PASSWORD"))
    except Exception as e:  # noqa: BLE001
        print("Shelly:", e)
        return None


def run_decode(a):
    for fn in a.files:
        data = bytes.fromhex(open(fn).read().strip())
        vals, frames = decode_payload(data)
        print(fn, frames)
        for k, v in vals.items():
            print(f"  {k:26s} {v}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="mode", required=True)
    for name in ("app", "openapi"):
        s = sub.add_parser(name)
        s.add_argument("--sn", required=True, help="Seriennummer der Stream (Hauptgerät)")
        s.add_argument("--host", default="api-e.ecoflow.com")
        s.add_argument("--shelly", help="IP/Name des Shelly zum Vergleich")
        s.add_argument("--capture", help="Ordner für anonymisierte Mitschnitte")
        s.add_argument("--interval", type=float, default=5)
        s.add_argument("-v", "--verbose", action="store_true")
        if name == "app":
            s.add_argument("--email")
        else:
            s.add_argument("--access-key")
            s.add_argument("--secret-key")
    d = sub.add_parser("decode", help="gespeicherte .hex-Mitschnitte dekodieren")
    d.add_argument("files", nargs="+")
    a = p.parse_args()
    try:
        {"app": run_app, "openapi": run_openapi, "decode": run_decode}[a.mode](a)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
