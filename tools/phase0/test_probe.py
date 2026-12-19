"""Prüft den Python-Decoder gegen die gleiche Test-Nachricht wie die C++-Tests."""
import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
import ecoflow_probe as ep

def load_fixture(name):
    h = open(os.path.join(os.path.dirname(__file__), "..", "..", "test", "native", "fixtures", "stream_fixture.h")).read()
    body = re.search(name + r"\[\] = \{([^}]*)\}", h).group(1)
    return bytes(int(x, 16) for x in body.split(","))

def test_decode_matches_cpp():
    vals, frames = ep.decode_payload(load_fixture("kStreamDisplayXor"))
    assert abs(vals["powGetPvSum"] - 142.0) < 0.01
    assert vals["cmsChgDsgState"] == 2
    assert abs(vals["gridConnectionPower"] - 108.275) < 0.01
    assert frames[0]["cmd_func"] == 254 and frames[0]["cmd_id"] == 21

def test_anonymize_keeps_values_and_removes_sn():
    raw = load_fixture("kStreamDisplayXor")
    anon = ep.anonymize(raw)
    assert b"ANONYMOUS" not in anon and len(anon) == len(raw)
    v1, _ = ep.decode_payload(raw)
    v2, _ = ep.decode_payload(anon)
    assert v1 == v2

def test_request_is_header_only():
    req = ep.latest_quotas_request(4242)
    (num, wt, hdr), = list(ep.fields(req))
    h = {n: v for n, w, v in ep.fields(hdr)}
    assert h[2] == 32 and h[3] == 32 and h[14] == 4242 and 1 not in h and 8 not in h

if __name__ == "__main__":
    for n, f in list(globals().items()):
        if n.startswith("test_"):
            f(); print("OK", n)
